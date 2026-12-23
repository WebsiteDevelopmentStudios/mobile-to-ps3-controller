# Mobile to PS3 Controller

Turn an Android phone into a Wi-Fi controller for a PlayStation 3.

## Planned components

- **Android APK:** landscape controller with two independent multi-touch analog sticks, D-pad, face buttons, shoulder buttons, Start and Select.
- **PS3 PKG:** console-side pairing and connection screen.
- **PS3 background plugin:** receives phone input and exposes it to games through a supported PS3 controller input path.

## Input requirements

The left and right sticks are continuous two-axis controls, not buttons. Each axis is normalized from -1.0 to 1.0, both sticks can be moved simultaneously, and released sticks return to center.

## Compatibility target

PS3 Slim running HEN 4.93. Real hardware testing is required before recommending plugin installation or automatic startup.

## Development status

This repository is the clean project home. The end-to-end PS3 receiver and virtual controller bridge are not implemented yet. An Android UI or a successful APK build by itself does not mean the phone can control a PS3 game.

## Safety

Do not install an untested SPRX as a persistent HEN startup plugin. Test manual load/unload and recovery first.
