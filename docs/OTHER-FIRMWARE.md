# Other firmware + T-Store

This build is for the **ESP32-S3 LilyGO T-Embed CC1101 Plus**, based on the existing custom RGB source of [Sor3nt/Flipper-Zero-ESP32-Port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port). It is not a firmware image or ARM application for a physical Flipper Zero.

Open **Apps → T-Store** after connecting through the existing Wi-Fi menu. **Search GitHub**, **Search by owner**, and **Open GitHub owner/repo** lead to repository folders. Owner search accepts a username or organization, optionally prefixed by `@`, and includes forks. Choose a file or folder, set the SD destination, and confirm the copy.

All file extensions can be copied as ordinary SD data, including source, scripts, archives, binaries and extensionless files. Nothing is executed, extracted, flashed or activated. Existing files are skipped. Path traversal, symlinks, submodules, hidden paths and the store's metadata directory remain excluded.

This preserves the catalog browser and its compatibility rules. A direct GitHub copy is not a catalog installation and does not enter the catalog's Installed/Updates/Uninstall database. The default destination is `/ext/downloads/tstore`; metadata is in `/ext/apps_data/tstore/`.

## Limits and checks

- Each nonempty file: at most **16 MiB**.
- Listing/recursive plan: **1,024 nodes**, **512 KiB JSON**. Truncated folder plans are rejected; select a smaller subtree.
- Direct GitHub browsing is online-only. The separate catalog browser retains its offline caches.
- HTTPS, a pinned revision, exact byte size and locally recorded SHA-256 receipts are used. Direct-copy hashes are local records, not publisher authentication.
- Cancellation retains completed files. A power cut during final publication can leave a partial destination; it is preserved rather than silently overwritten.

[Application-only BIN](../firmware/Flipper-RGB-TStore.bin): **3,503,440 bytes**, SHA-256 `671ee47859e245a0d06b3c0b440a18dac476eff016f41d69b1b7f485d72e4a21`. Configured slot: **6,225,920 bytes**; remaining **2,722,480 bytes**. This does not establish your actual multiboot layout. [Build verification](build-verification.json).

213 assertions exercise the actual backends with mocked SD/HTTP, including owner query construction, copying formerly blocked types, path/symlink rejection, file preservation, cancellation and failure handling. The board's boot, rotary input, RGB settings, Bluetooth/RPC, Wi-Fi/TLS, SD behavior and media playback still require physical testing. The existing Wi-Fi menu's “No networks found” issue has not been reproduced or fixed on hardware.

## Source and build

[Download source snapshot](../source/Other-Firmware-TStore-source.zip) · [Snapshot manifest](../source/manifest.json) · [T-Store patch](../patches/TStore.patch) · [Component guide](../components/tstore/README.md)

The snapshot contains the existing custom source plus the T-Store changes, with build outputs, IDE metadata, SD payloads and downloaded managed components excluded. Keep its existing authorship/license notices. ESP-IDF restores managed components using `dependencies.lock` and component manifests. The custom RGB baseline has no local Git metadata; it is not claimed to match an arbitrary upstream revision.

Use **ESP-IDF v5.4.1**, leaving any newer installation intact. From an activated 5.4.1 environment, set `FLIPPER_BOARD=lilygo_t_embed_cc1101` and build an isolated directory:

```text
idf.py -B build_tstore541 -DFLIPPER_BOARD=lilygo_t_embed_cc1101 -DIDF_TARGET=esp32s3 build
```

The application output is `build_tstore541/furi_esp32.bin`. Do not substitute the generated bootloader, partition table or OTA metadata for an existing multiboot setup. The patch also remains available for a matching copy of the preexisting custom RGB source; inspect/dry-run it before applying.
