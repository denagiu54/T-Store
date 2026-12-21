# Bruce 1.17 + T-Store

Connect Wi-Fi, then open **JS Interpreter → T-Store**. Search GitHub, search by owner, or enter `owner/repo`; browse folders and copy a selected file or folder to your microSD. All repository file types can be copied as data. Existing files are preserved. Nothing downloaded is automatically executed or flashed.

The interface is bundled JavaScript. A native bridge streams HTTP data to SD, handles saved copy jobs, range resumes, cancellation, storage checks, Git blob integrity and SHA-256 receipts. The PSRAM TLS fix retains certificate validation and the full CA bundle. Stock Bruce's JS HTTP API buffers responses, so the complete downloader needs firmware changes; it cannot be enabled by dropping this script onto stock firmware.

## Current image

[Download application-only BIN](firmware/Bruce-1.17-TStore-Owner-AllFiles-3a6e9e10ec8a-app.bin) · [Verification](verification.json) · [Corresponding source](source/README.md) · [Build guide](BUILD.md)

**4,710,160 bytes; 57,104 bytes over the configured stock app partition. Do not flash into a stock-size slot.** A verified larger existing multiboot/OTA slot is required. This repository does not provide a changed partition table or factory image. The web flasher refuses a slot that cannot contain the image, including its sector alignment.

The user reported GitHub operation working on their T-Embed after the PSRAM fix. The newest owner/all-file changes still need device checks. Host tests cover a 137-file selection, pause/failure/restart, individual formerly blocked file types, owner pagination, the actual MicroQuickJS parser/runtime, HTTP framing, metadata projection and the scoped TLS allocator. A 1 GiB transfer is simulated, not hardware-verified.

Per-file limit: 2,147,483,647 bytes. Folder depth: 32. Public GitHub API and normal hosting limits apply; external Git LFS objects and release-page downloads are not supported. Conservative ASCII paths, metadata-directory protection and existing-file checks remain enabled.

The existing [JS-only stock Bruce app](../README.md) remains available for small files, with its original limits.

Based on BruceDevices/firmware tag `1.17`, commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`. [AGPL-3.0 license](LICENSE). This is a community custom build, not an official release.
