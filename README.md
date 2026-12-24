# Dbruce + T-Shop

![Dbruce for LilyGO T-Embed CC1101 Plus](assets/dbruce-banner.svg)

[Download firmware & open the web flasher](https://denagiu54.github.io/T-Store/) · [Dbruce source, checks and installation](dbruce/README.md)

The newest Bruce-based build adds a 3x3 paged Cards UI, matching menus and T-Shop lists, and a neon-magenta palette. T-Shop retains pinned repositories, saved copy status and SD capacity views. Based on official Bruce 1.17. Previous T-Store builds and their documentation remain below.

## Desktop companion

**Original idea inspired by [qFlipper](https://github.com/flipperdevices/qFlipper)** by Flipper Devices and its contributors, with the T-Embed interface reference and licensed assets from [qT-Embed](https://github.com/Sor3nt/qT-Embed). qDbruce is an independent adaptation for Dbruce.

[qDbruce for Windows](qdbruce/README.md) provides a qT-Embed-style desktop interface for Dbruce, with USB display/navigation, an authenticated WebUI SD file manager, local BIN verification, logs and themes. Hardware testing remains; its drawing-stream preview is not a pixel-perfect mirror. [Download a Windows build](https://github.com/denagiu54/T-Store/actions/workflows/qdbruce-windows.yml).

---

<p align="center"><strong>Find a repo. Pick a file or folder. Copy it straight to your microSD.</strong></p>
<p align="center"><a href="https://denagiu54.github.io/T-Store/">Downloads &amp; web flasher</a> · <a href="bruce/native/README.md">Bruce build</a> · <a href="components/tstore/README.md">Flipper port by Sor3nt</a> · <a href="https://github.com/denagiu54/T-Store/issues">Issues &amp; ideas</a></p>

I wanted a way to grab files from GitHub on my T-Embed without going back to a PC, downloading a whole repository, and sorting out what belongs on the SD card. T-Store lets you browse a repo on the device and take just what you need.

Built for **LilyGO T-Embed CC1101 Plus · ESP32-S3 · 16 MB flash · 8 MB PSRAM**, with rotary encoder navigation. These are custom firmware builds, not official Bruce releases or firmware for a physical Flipper Zero.

## What you can do

- Search public GitHub repositories, search by a username or organization, or open `owner/repo` directly.
- Browse folders and choose a file or folder to copy to an SD destination.
- Copy any file type, including scripts, source, archives, binaries and files without an extension. Copying is data transfer; T-Store never automatically runs, extracts or flashes downloaded files.
- Keep existing destination files. Downloads use HTTPS, temporary files and integrity records.
- Use public repositories without a GitHub access token. Normal GitHub hosting and API limits still apply.

Connect through your firmware's Wi-Fi menu first. In **Dbruce**, open **T-Shop** directly from the home screen. In the earlier native Bruce build, open **JS Interpreter → T-Store**. In the Flipper port build, open **Apps → T-Store**.

## Choose the right version

| Version | What it is | File / folder limits | Status |
|---|---|---|---|
| [Dbruce](dbruce/README.md) | Bruce 1.17 fork with a 3×3 Cards UI and T-Shop on the home screen | Native streaming; up to 2 GiB minus 1 byte per file; folder depth 32 | Latest build `130fc0860743`. **Requires a verified existing slot larger than stock. Hardware testing remains.** |
| [Bruce native](bruce/native/README.md) | Custom Bruce 1.17 with a bundled JS interface and native streaming APIs | Up to 2 GiB minus 1 byte per file; no 64-file folder-plan cap; depth limited to 32 | User reported GitHub operation working after the PSRAM TLS fix. Wider hardware testing remains. **Too large for the stock app slot.** |
| [Stock Bruce JS app](bruce/README.md) | Lightweight script for stock Bruce 1.17 | 96 KiB per file, 64 files per copy plan, 256 listing nodes | Kept as the small-file alternative. It does not have the native build's latest owner/all-file UI. |
| [Flipper port by Sor3nt](components/tstore/README.md) | Existing custom ESP32 RGB firmware with native Apps-menu integration | Nonempty files up to 16 MiB; 1,024 listing/plan nodes; 512 KiB listing JSON | Owner search and all-file copying built; 213 backend assertions pass. Physical hardware tests remain. |

The native Bruce build streams data outside the JS heap, keeps a saved copy job and can resume partial downloads. Its 1 GiB folder handling has been exercised with simulated transfers, **not a physical 1 GiB download**. The Flipper port keeps its existing catalog browser, repository manager, installed list and updates alongside direct GitHub browsing. Its catalog installer still enforces the formats that firmware understands.

## Why a firmware fork instead of just a JS app?

The interface **is** JavaScript. The part that needed firmware changes is the download engine.

Stock Bruce 1.17's JavaScript HTTP API buffers responses in memory. It doesn't expose the controls T-Store needs to stream large files straight to SD, keep resumable partial downloads, cancel a transfer while waiting for data, or do the native integrity and storage checks used here. Raising a JS limit would not add those capabilities.

The fork adds a small native bridge for those operations and a task-scoped PSRAM allocator for T-Store's TLS connections. Certificate verification and the full CA bundle stay enabled. The trusted interface script is bundled into the firmware; downloaded scripts are never loaded by T-Store. The separate JS-only version above remains available if you only need small files on stock firmware.

## Downloads and flashing

Use the [download page](https://denagiu54.github.io/T-Store/) or browse [Dbruce images](dbruce/firmware/), [Bruce images](bruce/native/firmware/) and [Flipper port images](firmware/). Exact sizes, hashes, tests and limitations are in [Bruce verification](bruce/native/verification.json), [Flipper port verification](firmware/flipper-verification.json), and [SHA256SUMS.txt](SHA256SUMS.txt).

**Current Dbruce Cards UI:** 4,718,224 bytes, which is **65,168 bytes larger** than the configured 4,653,056-byte stock slot. Use only a verified existing OTA slot large enough for the image. [Exact image and source](dbruce/README.md).

**The earlier Bruce native image is 4,710,160 bytes. Its configured stock application slot is 4,653,056 bytes: it exceeds that slot by 57,104 bytes.** Booting it on one multiboot device does not establish that it fits every device. Do not write it into a stock-size slot.

The Flipper port image is 3,503,440 bytes against its configured 6,225,920-byte slot, leaving 2,722,480 bytes. Your actual device layout still needs checking.

The [experimental web flasher](https://denagiu54.github.io/T-Store/#flash) updates a fitting existing OTA app slot only. It does not repartition the device or support protected devices. **USB flashing is not hardware-tested.**

All images are application-only. There is no merged factory image in the downloads. The current Cards UI build has not been flashed or hardware-tested. No multiboot partitions were changed.

## Download troubleshooting

Use **Verify & download app BIN** on the website. It checks the complete image size and SHA-256 before saving. A later copy to microSD can still be interrupted: check the file on the card too. For the current Dbruce build, it must be exactly **4,718,224 bytes**.

If Launcher reports **APP: Flash Read Failed**, check for a truncated BIN before retrying. An earlier failure on the development device was traced to an incomplete SD copy; this message alone does not identify every possible cause. Keep Launcher and your existing partition layout intact.

## Build, source and checks

- **Dbruce:** [current source overlay](dbruce/source/README.md) and [verification](dbruce/verification.json).
- **Bruce:** based on [BruceDevices/firmware](https://github.com/BruceDevices/firmware) tag `1.17`, commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`. [Source overlay and integration patch](bruce/native/source/README.md), [build notes](bruce/native/BUILD.md), [dependency versions](bruce/native/dependencies.json). The original optimization settings and firmware features were retained; normal radio driver validation is retained.
- **Flipper port by Sor3nt:** based on an existing custom RGB source from [Sor3nt/Flipper-Zero-ESP32-Port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port). [Source archive](source/Flipper-Port-TStore-source.zip), [archive manifest](source/manifest.json), [integration patch](patches/TStore.patch), [component documentation](components/tstore/README.md). Requires ESP-IDF **5.4.1** and target `lilygo_t_embed_cc1101`. Existing RGB, Bluetooth and RPC source modules were preserved; this is not a hardware regression guarantee.
- **Tests:** native Bruce copy/resume/failure and owner-search UI tests; an actual MicroQuickJS runtime smoke test with a 512,000-byte heap; native path, range, framing, projection and TLS allocator tests. Flipper port: 213 actual-backend assertions against mocked SD/HTTP. Web flasher: partition, protected-device, consent, single-slot write and read-back policy tests. No test opens a physical serial port.


## Questions, ideas and firmware changes

Post questions and suggestions in the project comments or [open a GitHub issue](https://github.com/denagiu54/T-Store/issues). For a problem, include your board, build, what you selected, and the exact error text. Please leave Wi-Fi passwords and other credentials out of reports.

If there's something you'd like changed in Bruce—or something in a Flipper port that gets in your way—tell me the board, firmware version and how you'd like it to work. I'm happy to look at custom changes and feature ideas. I can't promise every request, but clear examples help.

You can find my other projects, and the ones I work on next, at **[github.com/denagiu54](https://github.com/denagiu54)**.

## Credits and licensing

Bruce is by the [Bruce Devices contributors](https://github.com/BruceDevices/firmware); its AGPL-3.0 license is retained in [bruce/native/LICENSE](bruce/native/LICENSE). The Flipper port's upstream authors and notices remain in its source archive. The web-flasher code is AGPL-3.0-or-later; its pinned Espressif `esptool-js` dependency is Apache-2.0, with bundled dependency notices retained under [vendor](vendor/).

The Flipper port's starter catalog pins three CC0 resources from [DURU-AI CC0 BGM](https://github.com/uncle-sheepsky/duru-ai-cc0-bgm/tree/21f08fd3e3e63454e6993666ae48a45ab7db60cc); [the license notice](components/tstore/STARTER-LICENSE.txt) is retained. Downloaded GitHub content keeps its own license. A file being downloadable does not establish that it will work on your firmware.
