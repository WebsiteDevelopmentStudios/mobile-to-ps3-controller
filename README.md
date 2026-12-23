# Mobile to PS3 Controller

Turn an Android phone into a Wi-Fi controller for a PS3 Slim running HEN 4.93.

## Components

- **Android APK:** landscape touchscreen with two independent, multi-touch analog sticks, D-pad, face buttons, shoulder buttons, Start and Select.
- **PS3 launcher PKG:** reads the console IP address and shows the phone pairing details plus the webMAN MOD plugin-load URL.
- **Background SPRX:** listens on UDP port 9021 and inserts virtual DualShock 3 input through the PS3 libpad LDD interface.

## Quick connection flow

1. Install the Android APK and the PS3 launcher PKG.
2. Connect both devices to the same local Wi-Fi network.
3. Launch the PS3 app and note the IP address shown.
4. In the Android app, enter that PS3 IP address and connect.
5. If webMAN MOD is installed, open the plugin-load URL shown by the PS3 app to load the SPRX into VSH.
6. Return to a game. The phone sends controller state at approximately 30 updates per second.

The plugin is included in the PKG at:
`/dev_hdd0/game/MPS300001/USRDIR/mobile_controller.sprx`

## Controls

- Left analog: movement.
- Right analog: camera/look.
- D-pad and PlayStation face buttons.
- L1/L2 and R1/R2 shoulder controls.
- Start and Select.

Both sticks send continuous normalized axes from -1.0 to 1.0. They are not digital buttons and can be moved simultaneously. If input packets stop, the receiver releases the virtual pad state.

## Builds

- Android APK workflow: [GitHub Actions](https://github.com/WebsiteDevelopmentStudios/mobile-to-ps3-controller/actions/workflows/android-apk.yml)
- PS3 SPRX and PKG workflow: [GitHub Actions](https://github.com/WebsiteDevelopmentStudios/mobile-to-ps3-controller/actions/workflows/ps3-build.yml)

## Compatibility and testing

Target: PS3 Slim, HEN 4.93. The PS3 build is still being validated. A successful compile or package does not prove the plugin is safe or compatible on every console. Test manual load/unload first; do not add it to HEN startup automatically until it has passed real-hardware testing.

The PS3 receiver uses the libpad LDD virtual-controller API and explicit sys_net imports. See [the protocol](docs/controller-protocol.md) and [PS3 implementation notes](ps3/README.md).
