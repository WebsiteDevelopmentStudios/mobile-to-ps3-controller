/*
 * Mobile-to-PS3 VSH plugin.
 * Receives controller packets on UDP/9021 and inserts a virtual DS3 through
 * the libpad LDD interface. The Android button mask uses DS45_B_* flags.
 *
 * LDD registration/insertion follows the GPL-2.0 PS3xPAD/DS45Pad research
 * model. This file is a clean network adapter, not a copy of that code.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/process.h>
#include <sys/lv2_syscall.h>
#include <sys/ppu_thread.h>
#include <sys/prx.h>
#include <sys/timer.h>
#include <cell/pad.h>

SYS_MODULE_INFO(mobile_to_ps3, 0, 1, 0);
SYS_MODULE_START(module_start);
SYS_MODULE_STOP(module_stop);

#define INPUT_PORT 9021
#define WORKER_STACK 0x8000
#define WORKER_PRIORITY 1500
#define INPUT_STALE_TICKS 13
#define PS3_PAD_CODES 24
#define AXIS_CENTER 128
#define SENSOR_CENTER 512
#define LDD_DEVICE_TYPE 5
#define LDD_CAPABILITIES 0x3e

/* Normalized DS45 button bits from docs/controller-protocol.md. */
#define B_CROSS     0x00000001u
#define B_CIRCLE    0x00000002u
#define B_SQUARE    0x00000004u
#define B_TRIANGLE  0x00000008u
#define B_L1        0x00000010u
#define B_R1        0x00000020u
#define B_L2        0x00000040u
#define B_R2        0x00000080u
#define B_SELECT    0x00000100u
#define B_START     0x00000200u
#define B_L3        0x00000400u
#define B_R3        0x00000800u
#define B_UP        0x00008000u
#define B_RIGHT     0x00010000u
#define B_DOWN      0x00020000u
#define B_LEFT      0x00040000u

static volatile uint32_t g_stopping;
static sys_ppu_thread_t g_worker;
static int g_socket = -1;
static int32_t g_pad_handle = -1;
static int32_t g_pad_port = -1;
static uint32_t g_stale_ticks = INPUT_STALE_TICKS + 1;

struct stop_option {
    uint64_t size, command, entry, result, entry2;
};

static uint32_t entry_is_bare(uint64_t ret)
{
    uint64_t tp;
    __asm__ volatile("mr %0,13" : "=r"(tp));
    return ret == 0 || (ret & 3) != 0 || (uint32_t)ret == 0xBADADD00u ||
           tp < 0x7000ull || tp > 0xffffffffull;
}

static void __attribute__((noreturn)) bare_exit(uint64_t code)
{
    lv2syscall1(41, code);
    __builtin_unreachable();
}

static void report_stopped(void)
{
    struct stop_option opt = { sizeof(opt), 2, 0, 0, 0 };
    int32_t id;
    lv2syscall1(461, (uint64_t)(uintptr_t)&g_stopping);
    id = (int32_t)p1;
    if (id >= 0)
        lv2syscall3(482, (uint64_t)(uint32_t)id, 0, (uint64_t)(uintptr_t)&opt);
}

static int32_t register_virtual_pad(void)
{
    uint8_t scratch[0x114];
    volatile int32_t handle_slot = -1;
    memset(scratch, 0, sizeof(scratch));
    lv2syscall4(574, (uint64_t)(uintptr_t)scratch,
                (uint64_t)(uintptr_t)&handle_slot,
                LDD_DEVICE_TYPE, LDD_CAPABILITIES);
    (void)(int32_t)p1;
    sys_timer_usleep(10000);
    if (handle_slot < 0)
        handle_slot = cellPadLddRegisterController();
    if (handle_slot < 0)
        return (int32_t)handle_slot;

    g_pad_handle = handle_slot;
    g_pad_port = cellPadLddGetPortNo(g_pad_handle);
    if (g_pad_port < 0 || g_pad_port >= 7) {
        cellPadLddUnregisterController(g_pad_handle);
        g_pad_handle = -1;
        g_pad_port = -1;
        return -1;
    }

    cellPadSetPortSetting((uint32_t)g_pad_port,
                          CELL_PAD_SETTING_PRESS_ON | CELL_PAD_SETTING_SENSOR_ON);
    {
        uint32_t mode = 1;
        lv2syscall4(573, (uint64_t)g_pad_handle, 0x100,
                    (uint64_t)(uintptr_t)&mode, 4);
        (void)return_to_user_prog(int32_t);
    }
    return 0;
}

static float packet_float(const char *json, const char *key, float fallback)
{
    char token[12];
    const char *p;
    char *end;
    int n = snprintf(token, sizeof(token), "\"%s\"", key);
    float value;
    if (n <= 0 || n >= (int)sizeof(token)) return fallback;
    p = strstr(json, token);
    if (!p || !(p = strchr(p, ':'))) return fallback;
    value = strtof(p + 1, &end);
    return end == p + 1 ? fallback : value;
}

static uint32_t packet_buttons(const char *json)
{
    const char *p = strstr(json, "\"buttons\"");
    if (!p || !(p = strchr(p, ':'))) return 0;
    return (uint32_t)strtoul(p + 1, NULL, 10);
}

static uint8_t axis_byte(float value)
{
    int n;
    if (value < -1.0f) value = -1.0f;
    if (value > 1.0f) value = 1.0f;
    n = AXIS_CENTER + (int)(value * 127.0f);
    if (n < 0) n = 0;
    if (n > 255) n = 255;
    return (uint8_t)n;
}

static void build_pad_data(CellPadData *data, const char *json)
{
    uint32_t b = packet_buttons(json);
    uint16_t d1 = 0, d2 = 0;
    memset(data, 0, sizeof(*data));
    data->len = PS3_PAD_CODES;

    if (b & B_SELECT) d1 |= 0x0001;
    if (b & B_L3) d1 |= 0x0002;
    if (b & B_R3) d1 |= 0x0004;
    if (b & B_START) d1 |= 0x0008;
    if (b & B_UP) d1 |= 0x0010;
    if (b & B_RIGHT) d1 |= 0x0020;
    if (b & B_DOWN) d1 |= 0x0040;
    if (b & B_LEFT) d1 |= 0x0080;

    if (b & B_L2) d2 |= 0x0001;
    if (b & B_R2) d2 |= 0x0002;
    if (b & B_L1) d2 |= 0x0004;
    if (b & B_R1) d2 |= 0x0008;
    if (b & B_TRIANGLE) d2 |= 0x0010;
    if (b & B_CIRCLE) d2 |= 0x0020;
    if (b & B_CROSS) d2 |= 0x0040;
    if (b & B_SQUARE) d2 |= 0x0080;

    data->button[2] = d1;
    data->button[3] = d2;
    data->button[4] = axis_byte(packet_float(json, "rx", 0.0f));
    data->button[5] = axis_byte(packet_float(json, "ry", 0.0f));
    data->button[6] = axis_byte(packet_float(json, "lx", 0.0f));
    data->button[7] = axis_byte(packet_float(json, "ly", 0.0f));
    data->button[8] = (b & B_RIGHT) ? 255 : 0;
    data->button[9] = (b & B_LEFT) ? 255 : 0;
    data->button[10] = (b & B_UP) ? 255 : 0;
    data->button[11] = (b & B_DOWN) ? 255 : 0;
    data->button[12] = (b & B_TRIANGLE) ? 255 : 0;
    data->button[13] = (b & B_CIRCLE) ? 255 : 0;
    data->button[14] = (b & B_CROSS) ? 255 : 0;
    data->button[15] = (b & B_SQUARE) ? 255 : 0;
    data->button[16] = (b & B_L1) ? 255 : 0;
    data->button[17] = (b & B_R1) ? 255 : 0;
    data->button[18] = (b & B_L2) ? 255 : 0;
    data->button[19] = (b & B_R2) ? 255 : 0;
    data->button[20] = SENSOR_CENTER;
    data->button[21] = SENSOR_CENTER;
    data->button[22] = SENSOR_CENTER;
    data->button[23] = SENSOR_CENTER;
}

static void inject_released_state(void)
{
    CellPadData data;
    memset(&data, 0, sizeof(data));
    data.len = PS3_PAD_CODES;
    data.button[4] = data.button[5] = AXIS_CENTER;
    data.button[6] = data.button[7] = AXIS_CENTER;
    data.button[20] = data.button[21] = SENSOR_CENTER;
    data.button[22] = data.button[23] = SENSOR_CENTER;
    if (g_pad_handle >= 0)
        cellPadLddDataInsert(g_pad_handle, &data);
}

static void network_worker(uint64_t arg)
{
    struct sockaddr_in local;
    struct timeval timeout;
    char packet[256];
    (void)arg;

    if (register_virtual_pad() != 0) {
        sys_ppu_thread_exit(1);
        return;
    }

    g_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_socket < 0) {
        inject_released_state();
        cellPadLddUnregisterController(g_pad_handle);
        g_pad_handle = -1;
        sys_ppu_thread_exit(2);
        return;
    }

    memset(&local, 0, sizeof(local));
    local.sin_len = sizeof(local);
    local.sin_family = AF_INET;
    local.sin_port = htons(INPUT_PORT);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(g_socket, (struct sockaddr *)&local, sizeof(local)) < 0) {
        socketclose(g_socket);
        g_socket = -1;
        cellPadLddUnregisterController(g_pad_handle);
        g_pad_handle = -1;
        sys_ppu_thread_exit(3);
        return;
    }

    timeout.tv_sec = 0;
    timeout.tv_usec = 10000;
    setsockopt(g_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    while (!__atomic_load_n(&g_stopping, __ATOMIC_ACQUIRE)) {
        int received = (int)recvfrom(g_socket, packet, sizeof(packet)-1, 0, NULL, NULL);
        if (received > 0) {
            CellPadData data;
            packet[received] = 0;
            if (strstr(packet, "\"v\":1") != NULL) {
                build_pad_data(&data, packet);
                cellPadLddDataInsert(g_pad_handle, &data);
                g_stale_ticks = 0;
            }
        } else if (g_stale_ticks < INPUT_STALE_TICKS + 1) {
            g_stale_ticks++;
        }

        if (g_stale_ticks > INPUT_STALE_TICKS)
            inject_released_state();
        sys_timer_usleep(10000);
    }

    inject_released_state();
    if (g_socket >= 0) socketclose(g_socket);
    g_socket = -1;
    if (g_pad_handle >= 0) cellPadLddUnregisterController(g_pad_handle);
    g_pad_handle = -1;
    sys_ppu_thread_exit(0);
}

int module_start(size_t args, void *argp)
{
    int bare = entry_is_bare((uint64_t)(uintptr_t)__builtin_return_address(0));
    int rc;
    (void)args; (void)argp;
    __atomic_store_n(&g_stopping, 0, __ATOMIC_RELEASE);
    rc = sys_ppu_thread_create(&g_worker, network_worker, 0, WORKER_PRIORITY,
                               WORKER_STACK, SYS_PPU_THREAD_CREATE_JOINABLE,
                               "mobile_ps3_input");
    if (bare) bare_exit(rc == 0 ? SYS_PRX_RESIDENT : SYS_PRX_NO_RESIDENT);
    return rc == 0 ? SYS_PRX_RESIDENT : SYS_PRX_NO_RESIDENT;
}

int module_stop(size_t args, void *argp)
{
    int bare = entry_is_bare((uint64_t)(uintptr_t)__builtin_return_address(0));
    uint64_t result = 0;
    (void)args; (void)argp;
    __atomic_store_n(&g_stopping, 1, __ATOMIC_RELEASE);
    sys_ppu_thread_join(g_worker, &result);
    if (bare) {
        report_stopped();
        bare_exit(SYS_PRX_STOP_OK);
    }
    return SYS_PRX_STOP_OK;
}
