# PS3 receiver, PKG and background plugin

The phone sends UDP state packets to port **9021**. The VSH plugin source in
`net_bridge.c` adapts those packets to a virtual DualShock 3 through the
libpad LDD (Logical Device Driver) interface.

## Controller backend

The LDD implementation is based on the GPL-2.0 DS45Pad project:
https://github.com/domyno6773/DualSense-PS3

Pinned upstream revision: `33ba29ef02cd8fa8d19c4343a1840e3bb73e8d5e`.

The upstream project demonstrates virtual-pad registration with syscall 574,
game insertion mode with syscall 573, and data injection through
`cellPadLddDataInsert`. The new adapter supplies network input in the same
normalized state format. The upstream license and notices must accompany any
redistributed derivative.

## Current status

- Android sender: implemented in `app/`.
- UDP protocol adapter: initial source added in `net_bridge.c`.
- LDD backend: upstream GPL source identified and pinned for integration.
- Signed HEN-compatible SPRX: not built or verified.
- Pairing/launcher PKG: not built.
- Hardware test on PS3 Slim / HEN 4.93: not performed.

## Build requirements

The upstream VSH plugin requires the Sony Cell SDK PPU PRX toolchain and
`scetool` with the required retail signing keys. PSL1GHT alone creates normal
homebrew SELF applications, not the same VSH PRX artifact. Do not substitute
an unsigned ELF or an unverified PRX.

The build must verify the output begins with SCE magic bytes `53 43 45 00`.
Test manual plugin load/unload first. Do not append it to HEN startup plugin
lists until tested on the target console with a recovery path.
