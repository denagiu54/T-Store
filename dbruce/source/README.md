# Dbruce corresponding source

Clone https://github.com/BruceDevices/firmware with its submodules at commit
`2b6ba4d490bfcf94ce2574c6154537dbd5838c3d` (Bruce `1.17`). Apply
`integration.patch` from that checkout, then copy `overlay/` into it.
The upstream AGPL-3.0 license is retained at `../LICENSE`.

The complete trusted T-Shop script is in `overlay/app/T-Store-Large.js`;
regeneration is unnecessary. `TShopMenu.h` supplies the direct native menu entry.
Use the isolated setup documented in `overlay/TSTORE-NATIVE.md` and versions
in `../dependencies.json`. Build target: `lilygo-t-embed-cc1101`.
The build wrapper's partition-size guard must remain enabled.

`python tools/tstore/pio.py run -e lilygo-t-embed-cc1101`

No device is flashed by that command. An oversized application is diagnostic,
even when PlatformIO links it; the final size guard returns failure.
