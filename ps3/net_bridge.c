/*
 * Mobile-to-PS3 network input bridge.
 *
 * Adapter for the GPL-2.0 DS45Pad LDD implementation. The vendor source is
 * checked out at a pinned revision by the build script; this file is compiled
 * beside its ds45pad.h, config.c, sticks.c, padldd.c, util.c and hook.c.
 *
 * The Android app sends normalized axis floats and the DS45_B_* button mask
 * over UDP/9021. Stale input is released after 250 ms.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/ppu_thread.h>
#include <sys/prx.h>
#include <sys/timer.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>

#include "ds45pad.h"

SYS_MODULE_INFO(mobile_to_ps3, 0, 1, 0);
SYS_MODULE_START(module_start);
SYS_MODULE_STOP(module_stop);

#define INPUT_PORT 9021
#define INPUT_TIMEOUT_US 250000
#define WORKER_STACK 0x8000
#define WORKER_PRIORITY 1500

extern ds45_config_t g_cfg;
extern ds45_pad_t g_pads[DS45_MAX_PADS];
extern int ldd_register(ds45_pad_t *pad);
extern void ldd_unregister(ds45_pad_t *pad);
extern void ldd_inject(ds45_pad_t *pad);
extern void ds45_config_defaults(ds45_config_t *cfg);
extern void sticks_cal_defaults(ds45_stickcal_t *cal);
extern void sticks_load(void);

static sys_ppu_thread_t worker_id;
static volatile int stopping;
static int input_socket = -1;
static uint64_t last_packet_us;

static float json_float(const char *json, const char *key, float fallback)
{
    char needle[12];
    const char *p;
    char *end;
    int n = snprintf(needle, sizeof(needle), "\"%s\"", key);
    if (n <= 0 || n >= (int)sizeof(needle)) return fallback;
    p = strstr(json, needle);
    if (!p) return fallback;
    p = strchr(p, ':');
    if (!p) return fallback;
    {
        float value = strtof(p + 1, &end);
        return end == p + 1 ? fallback : value;
    }
}

static uint32_t json_buttons(const char *json)
{
    const char *p = strstr(json, "\"buttons\"");
    if (!p || !(p = strchr(p, ':'))) return 0;
    return (uint32_t)strtoul(p + 1, NULL, 10);
}

static uint8_t axis_byte(float value)
{
    int v;
    if (value < -1.0f) value = -1.0f;
    if (value > 1.0f) value = 1.0f;
    v = 128 + (int)(value * 127.0f);
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (uint8_t)v;
}

static void release_input(ds45_state_t *state)
{
    state->buttons = 0;
    state->lx = state->ly = state->rx = state->ry = 0x80;
    state->l2 = state->r2 = 0;
    state->valid = 1;
    state->sticks_valid = 1;
}

static void apply_packet(const char *json)
{
    ds45_state_t *state = &g_pads[0].state;
    float lx = json_float(json, "lx", 0.0f);
    float ly = json_float(json, "ly", 0.0f);
    float rx = json_float(json, "rx", 0.0f);
    float ry = json_float(json, "ry", 0.0f);
    uint32_t buttons = json_buttons(json);

    state->lx = axis_byte(lx);
    state->ly = axis_byte(ly);
    state->rx = axis_byte(rx);
    state->ry = axis_byte(ry);
    state->buttons = buttons;
    state->l2 = (buttons & DS45_B_L2) ? 255 : 0;
    state->r2 = (buttons & DS45_B_R2) ? 255 : 0;
    state->valid = 1;
    state->sticks_valid = 1;
    last_packet_us = sys_time_get_system_time();
}

static void network_worker(uint64_t arg)
{
    struct sockaddr_in local;
    struct timeval timeout;
    char packet[256];
    (void)arg;

    input_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (input_socket < 0) {
        ds45_boot_mark("mobile_udp_socket_failed");
        sys_ppu_thread_exit(0);
        return;
    }

    memset(&local, 0, sizeof(local));
    local.sin_len = sizeof(local);
    local.sin_family = AF_INET;
    local.sin_port = htons(INPUT_PORT);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(input_socket, (struct sockaddr *)&local, sizeof(local)) < 0) {
        ds45_boot_mark("mobile_udp_bind_failed");
        socketclose(input_socket);
        input_socket = -1;
        sys_ppu_thread_exit(0);
        return;
    }

    timeout.tv_sec = 0;
    timeout.tv_usec = 10000;
    setsockopt(input_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    ds45_boot_mark("mobile_udp_ready");

    while (!stopping) {
        int received = (int)recvfrom(input_socket, packet, sizeof(packet)-1, 0, NULL, NULL);
        if (received > 0) {
            packet[received] = 0;
            if (strstr(packet, "\"v\":1") != NULL)
                apply_packet(packet);
        }

        if (last_packet_us == 0 ||
            sys_time_get_system_time() - last_packet_us > INPUT_TIMEOUT_US)
            release_input(&g_pads[0].state);

        ldd_inject(&g_pads[0]);
        sys_timer_usleep(10000);
    }

    release_input(&g_pads[0].state);
    ldd_inject(&g_pads[0]);
    if (input_socket >= 0) socketclose(input_socket);
    input_socket = -1;
    sys_ppu_thread_exit(0);
}

int module_start(size_t args, void *argp)
{
    ds45_pad_t *pad = &g_pads[0];
    int rc;
    (void)args; (void)argp;

    stopping = 0;
    ds45_config_defaults(&g_cfg);
    g_cfg.max_pads = 1;
    g_cfg.insert_into_game = 1;
    g_cfg.ps_only = 0;
    memset(g_pads, 0, sizeof(g_pads));
    pad->handle = -1;
    pad->port = -1;
    pad->src_port = -1;
    pad->dev_id = -1;
    pad->c_pipe = pad->i_pipe = pad->o_pipe = -1;
    pad->in_use = 1;
    pad->link = DS45_LINK_USB;
    sticks_cal_defaults(&pad->cal);
    release_input(&pad->state);
    sticks_load();

    if (ldd_register(pad) != 0) {
        ds45_boot_mark("mobile_ldd_register_failed");
        return SYS_PRX_NO_RESIDENT;
    }

    rc = sys_ppu_thread_create(&worker_id, network_worker, 0,
                               WORKER_PRIORITY, WORKER_STACK,
                               SYS_PPU_THREAD_CREATE_JOINABLE,
                               "mobile_ps3_udp");
    if (rc != 0) {
        ldd_unregister(pad);
        return SYS_PRX_NO_RESIDENT;
    }
    ds45_boot_mark("mobile_controller_loaded");
    return SYS_PRX_RESIDENT;
}

int module_stop(size_t args, void *argp)
{
    uint64_t exit_code = 0;
    (void)args; (void)argp;
    stopping = 1;
    sys_ppu_thread_join(worker_id, &exit_code);
    if (g_pads[0].handle >= 0)
        ldd_unregister(&g_pads[0]);
    ds45_boot_mark("mobile_controller_unloaded");
    return SYS_PRX_STOP_OK;
}
