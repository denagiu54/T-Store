# Dbruce · Winter edition

Bruce 1.17 with T-Shop directly in the main menu, by denagiu54.

[Downloads and web flasher](https://denagiu54.github.io/T-Store/)
· [Application-only image](firmware/Dbruce-1.17-e23eecfed800-app.bin)
· [Verification](verification.json) · [Corresponding source](source/README.md)

Connect Wi-Fi, open **T-Shop**, search GitHub or an owner, and pick a file or
folder for microSD. The native download engine streams outside the JS heap,
saves copy jobs and supports resuming. **Copy status** shows the last job;
**SD storage** shows capacity and the selected destination. Pin repositories
to reopen saved commit snapshots without searching; unpin from the repo browser.
Existing files are
preserved. Downloads are never automatically executed, extracted or flashed.

The main menu retains Bruce's carousel and grid layouts and saved colours.
The storefront icon is original. Vandeta's main menu shares this Bruce
foundation; no Vandeta branding, crown artwork or additional modules are copied.
This release changes storefront usability and branding; it does not claim a
complete replacement interface or new radio/network attack capabilities.

## Image size and installation

Application: **4,713,824 bytes**. Configured stock slot: **4,653,056 bytes**.
Remaining: **-60,768 bytes**. A negative value means it does not fit.
Do not install into a smaller slot. The web flasher accepts only a verified,
fitting existing OTA slot after a backup and explicit confirmation. No partition
changes, full erase, factory/launcher writes or boot-selection changes.

The image is application-only, not a merged image. Hardware operation and USB
flashing are untested for this build. No device or attached microSD was modified.
Previous builds remain available in the repository.

## Checks and limitations

The actual JS passed copy/resume/failure, owner search and dashboard tests with
mocked storage/networking. A simulated 1 GiB copy passed in the pinned
MicroQuickJS interpreter with a 512000-byte heap. These are not physical SD or
Wi-Fi measurements. GitHub hosting/rate limits still apply. External Git LFS
objects and GitHub release downloads are unsupported. Folder depth is limited
to 32 and per-file size to 2 GiB minus 1 byte.

## Credits and feedback

Based on [Bruce](https://github.com/BruceDevices/firmware) 1.17 by its contributors,
under AGPL-3.0. All upstream credits and notices remain. Dbruce is an independent
custom build, not an official Bruce release.

Questions, bugs and suggestions: [GitHub Issues](https://github.com/denagiu54/T-Store/issues).
Include board, build, selection and exact error text, without credentials.
Other projects: [denagiu54](https://github.com/denagiu54).
