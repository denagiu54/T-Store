# Web flasher

The GitHub Pages site serves `docs/`. Enable Pages with source **Deploy from a branch → main → /docs**. The expected address is `https://denagiu54.github.io/T-Store/`.

Use desktop Chrome or Edge with Web Serial over HTTPS (or localhost during development). The page uses a vendored, pinned [Espressif esptool-js 0.7.1](https://github.com/espressif/esptool-js/tree/v0.7.1) bundle; its URL, SHA-256 and license are retained under `vendor/`. Firmware downloads come from this public repository and are checked against the manifest's exact size and SHA-256 before writing.

## What the page does

1. Requires confirmation of the target board, then asks the user to select a serial port. Connecting resets the board into the ROM loader.
2. Checks ESP32-S3, 16 MB flash and security state. Secure Boot, flash encryption or Secure Download Mode cause refusal. No eFuse or security-setting writes exist in this tool.
3. Reads the standard partition table at `0x8000`, validates records/bounds/overlaps and its MD5 record against the chip's checksum command, then checks that repeat reads match. Nonstandard table locations are unsupported.
4. Lists existing OTA app slots. Factory and named launcher/bootloader slots are excluded; partition flags and insufficient capacity also block a write. It never assumes the build's table is the device's table.
5. Saves a selected-slot backup locally, then requires explicit confirmation. No serial data or backup is uploaded.
6. Rechecks the table and constraints, writes exactly one app at that slot's offset with full-chip erase disabled, then reads the image back and checks SHA-256. It verifies that the partition table remains unchanged.

It does not rewrite bootloaders, partitions, NVS, OTA-selection data or the SD card. It does not automatically reboot or switch the active slot. Choose the updated slot with your existing launcher if necessary. A compatible application layout remains the user's responsibility; size and chip checks alone do not prove every board peripheral is supported.

## Verification and limits

Run `node tools/test-webflasher.mjs` from the repository root. Tests use the exact production policy and mocked serial operations. They verify protected-device refusal, malformed/overlapping partitions, slot size/alignment, factory protection, backup/confirmation gates, a single app-only write and failed SHA-256 read-back handling. No connected hardware is accessed.

**USB flashing is not hardware-tested.** This is an experimental installer, not a factory recovery tool. Its current Bruce image exceeds the stock application slot; the page must refuse that layout. There is no feature-cut or partition-resize workaround hidden in the installer.

For deployment, keep Pages on `/docs`; firmware URLs refer to public raw repository files outside that folder. There are no analytics, accounts, API tokens or third-party tracking scripts. Downloaded firmware and the selected-slot backup stay in the browser/computer.
