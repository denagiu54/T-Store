# T-Store

**Bruce 1.17 version:** [T-Store for Bruce](bruce/README.md) · [Download T-Store.js](bruce/T-Store.js). This is a separate SD JavaScript app; the Flipper firmware below is unchanged.

A native GitHub file/folder browser and data store for a custom Flipper Zero ESP32 RGB firmware build, targeting the LilyGO T-Embed CC1101 / ESP32-S3.

**Experimental: compiled and host-tested, but not tested on the physical device.** This repository contains the T-Store add-on source, an integration patch and an application-only firmware image. It is not a standalone copy of the complete parent firmware source tree.

## What it does

Connect through the firmware's existing Wi-Fi menu, then open **Apps → T-Store**:

1. Choose **Search GitHub**, or enter a public repository as `owner/repo`.
2. Browse the repository's folders.
3. Choose an SD destination, such as `/ext/infrared` or `/ext/downloads/tstore`.
4. Select a file, or enter a folder and choose **Copy this folder to SD**.
5. Review the selection, destination, pinned revision and byte count, then confirm.

You can copy a single selected file or folder; the whole repository is not required. Folder copies include supported data files in that folder and its subfolders. Files are staged temporarily, progress is displayed and Back cancels the download. Existing destination files are skipped, never overwritten. Completed copies remain if a later copy fails or is cancelled.

Turn the rotary encoder to navigate, click to select and use Back to return. Native firmware menus, text entry, scrolling text and loading views are reused.

The separate catalog store supports featured items, search, eight-entry pages, public HTTPS JSON repositories, offline catalog caches, verified installations, installed items, update detection and uninstall.

## Formats and limits

Direct GitHub copies permit `.txt`, `.md`, `.mp3`, `.mp4`, `.ir`, `.nfc`, `.rfid`, `.sub`, `.ibtn`, `.fmf` and `.bm` data. A copied file is **not** automatically executed or activated. Source code, scripts, `.fap` packages, native binaries and unknown extensions are blocked. Symlinks and submodules are not followed. Copying is not a claim that a particular file is compatible with this firmware or licensed for your intended use.

- Public repository search and browsing require no GitHub token. Public API limits apply.
- Search covers repository names/descriptions, not global code/file-content search.
- Directory listings load on demand. A folder plan is limited to 1,024 nodes and 512 KiB of JSON; oversized or truncated plans are rejected. Select a smaller folder if needed.
- Individual files are limited to 16 MiB. Names use bounded portable ASCII segments.
- Default destination: `/ext/downloads/tstore`. Destination changes are session-only.
- GitHub copies use HTTPS, a pinned commit and exact-size checks, with local SHA-256 transfer records. These local hashes are not publisher-provided integrity verification.
- GitHub browsing is online-only. The separate catalog mode has offline caches and requires publisher SHA-256 values for installation.
- Direct file copies are not catalog packages and do not enter the catalog Installed/Updates/Uninstall database.

Catalog installation currently supports MP3 files and plain-text TXT/MD collections. Executable applications, game packages and automatic theme/animation/wallpaper activation are not implemented. See [component documentation](components/tstore/README.md) for the catalog schema, supported behavior and limits.

## Firmware download

[Download application image: Flipper-RGB-TStore.bin](firmware/Flipper-RGB-TStore.bin)

| Build | Value |
|---|---|
| Board target | `lilygo_t_embed_cc1101` |
| Chip | ESP32-S3 |
| ESP-IDF | Exactly v5.4.1 |
| Flash configuration | 16 MiB |
| Application image | 3,503,232 bytes |
| Configured application slot | 6,225,920 bytes |
| Remaining configured slot space | 2,722,688 bytes |
| Host validation | 193 assertions passed |
| SHA-256 | `8e22a15813faeb70998b02837a0c4eb87693ffa3df906c7533acce739ca42eeb` |

[Checksums](firmware/SHA256SUMS.txt) · [Build verification](docs/build-verification.json)

This is an **application-only** image. It does not contain a merged bootloader/partition-table image. The size of an existing device's multiboot slot has not been verified. This project did not flash the device, modify its SD card or change its multiboot partitions. Do not treat the configured build layout as proof of the layout on your device.

## Source integration

The parent project is [Sor3nt/Flipper-Zero-ESP32-Port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port). This build was made from an existing custom RGB source tree; it is not guaranteed to apply to an arbitrary upstream revision.

- [T-Store component](components/tstore/): application, GitHub browser, catalog backend and native UI.
- [Integration patch](patches/TStore.patch): component, helper tools, FAM registration, CMake dependency and Apps-menu integration.
- [Host tests](tools/tstore/host_test.c): compile the actual backends with in-memory SD and deterministic HTTP mocks.

Use a copy or branch of your matching custom RGB source. Review and dry-run the integration patch before applying it:

```sh
git apply --check --ignore-space-change /path/to/T-Store/patches/TStore.patch
git apply --ignore-space-change /path/to/T-Store/patches/TStore.patch
```

The patch already includes the new component and tools; do not apply it and then overwrite those files with a different version. Build the resulting parent firmware with **ESP-IDF v5.4.1**, `IDF_TARGET=esp32s3` and `FLIPPER_BOARD=lilygo_t_embed_cc1101`, using a separate build directory. Retain any existing ESP-IDF installation and existing firmware backups. The code targets this ESP32 port's APIs, not stock ARM Flipper firmware.

The existing RGB settings, Bluetooth, RPC and Wi-Fi source modules were preserved. Of 5,181 preexisting source files, only FAM configuration, main CMake registration and the Apps-menu entry point changed. Source preservation does not establish hardware regression compatibility.

## Validation and known issues

193 host assertions cover catalog and GitHub parsing, download failure handling, path validation, source/symlink rejection, selected folder copying, exclusive new-file publication, existing-file skips, cancellation, receipts and rollback. Read-only live GitHub checks verified public search, branch/ref resolution, directory listing and recursive folder listing. Host tests do not test the physical radio, UI, FAT storage driver or ESP32 TLS connection.

The existing Wi-Fi menu can report **No networks found** for initialization/scan errors as well as an empty result. Its root cause has not been reproduced or fixed on hardware. T-Store requires an already-connected Wi-Fi service and does not change Bluetooth/RPC settings. The parent Wi-Fi service's existing Bluetooth shutdown/restore policy remains unchanged; simultaneous BLE/Wi-Fi operation is not claimed.

Hardware testing is still required for boot, encoder input, RGB settings persistence, Bluetooth/RPC regression, real HTTPS transfers, SD removal/full conditions, media playback, cancellation during stalls and power-loss recovery. A power cut during final file publication can leave a partial destination; subsequent attempts preserve/skip that file instead of overwriting it automatically.

## Starter content and licensing

The catalog includes three pinned CC0 resources from [DURU-AI CC0 BGM](https://github.com/uncle-sheepsky/duru-ai-cc0-bgm/tree/21f08fd3e3e63454e6993666ae48a45ab7db60cc): an original MP3 track, its creator guide and the CC0 license. [The upstream license notice](components/tstore/STARTER-LICENSE.txt) is retained. The MP3 is fetched only when explicitly selected; its recording is not bundled into this repository.

No blanket license for the parent firmware or unrelated upstream content is granted by this repository. Preserve the applicable upstream notices and review the licensing of any files you choose to copy from GitHub.
