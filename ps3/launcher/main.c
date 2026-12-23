#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <cell/libnetctl.h>
#include <sysutil/msg.h>
#include <sysutil/sysutil.h>
#include <sysutil/sysmodule.h>

static volatile int dialog_done;

static void dialog_handler(msgButton button, void *userdata)
{
    (void)userdata;
    if (button == MSG_DIALOG_BTN_OK || button == MSG_DIALOG_BTN_ESCAPE ||
        button == MSG_DIALOG_BTN_NO || button == MSG_DIALOG_BTN_NONE)
        dialog_done = 1;
}

static void show_message(const char *message)
{
    msgDialogOpen2((msgType)(MSG_DIALOG_NORMAL | MSG_DIALOG_BTN_OK),
                   message, dialog_handler, NULL, NULL);
    dialog_done = 0;
    while (!dialog_done) {
        sysUtilCheckCallback();
        usleep(10000);
    }
    msgDialogAbort();
}

int main(int argc, char **argv)
{
    union CellNetCtlInfo info;
    char message[768];
    const char *ip = "IP unavailable";
    int loaded = 0;
    int rc;
    (void)argc; (void)argv;

    rc = cellSysmoduleLoadModule(CELL_SYSMODULE_NETCTL);
    if (rc == 0) {
        loaded = 1;
        if (cellNetCtlInit() == 0) {
            memset(&info, 0, sizeof(info));
            if (cellNetCtlGetInfo(CELL_NET_CTL_INFO_IP_ADDRESS, &info) == 0 &&
                info.ip_address[0] != 0)
                ip = info.ip_address;
        }
    }

    snprintf(message, sizeof(message),
        "MOBILE TO PS3 CONTROLLER\n\n"
        "PS3 address: %s\n"
        "Input port: UDP 9021\n\n"
        "1. Connect your phone to the same Wi-Fi network.\n"
        "2. Open the Android app and enter the PS3 address above.\n"
        "3. Load the background plugin using webMAN MOD:\n"
        "http://%s/loadprx.ps3?path=/dev_hdd0/game/MPS300001/USRDIR/mobile_controller.sprx\n\n"
        "Plugin file is included in this package. The plugin must be loaded in VSH for game input.",
        ip, ip);

    show_message(message);

    if (loaded) {
        cellNetCtlTerm();
        cellSysmoduleUnloadModule(CELL_SYSMODULE_NETCTL);
    }
    return 0;
}
