# Mobile controller input protocol

The Android client sends UTF-8 JSON over UDP to the PS3 receiver at port 9021,
approximately every 33 ms.

Example:

```json
{"v":1,"lx":0.000,"ly":-0.750,"rx":0.120,"ry":0.000,"buttons":32768}
```

## Axes
- `lx`, `ly`: left analog X/Y.
- `rx`, `ry`: right analog X/Y.
- Each axis is normalized from -1.0 to 1.0. The PS3 bridge converts this to
  the 0..255 DualShock 3 axis range, centered at 128.
- Both sticks are continuous axes, never digital buttons.

## Button mask
Bits match the DS45Pad normalized input flags:
- Cross `0x00000001`, Circle `0x00000002`, Square `0x00000004`, Triangle `0x00000008`
- L1 `0x00000010`, R1 `0x00000020`, L2 `0x00000040`, R2 `0x00000080`
- Select `0x00000100`, Start `0x00000200`, L3 `0x00000400`, R3 `0x00000800`
- D-pad Up `0x00008000`, Right `0x00010000`, Down `0x00020000`, Left `0x00040000`

The PS3 receiver must reject unsupported protocol versions and release all
inputs when no valid packet arrives for 250 ms.
