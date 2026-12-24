# Dbruce + T-Shop

Bruce 1.17 with T-Shop directly in the main menu, by denagiu54.

[Downloads and web flasher](https://denagiu54.github.io/T-Store/)
· [Application-only image](firmware/Dbruce-1.17-130fc0860743-app.bin)
· [Verification](verification.json) · [Corresponding source](source/README.md)

Connect Wi-Fi, open **T-Shop**, search GitHub or an owner, and pick a file or
folder for microSD. The native download engine streams outside the JS heap,
saves copy jobs and supports resuming. **Copy status** shows the last job;
**SD storage** shows capacity and the selected destination. Pin repositories
to reopen saved commit snapshots without searching; unpin from the repo browser.
Existing files are
preserved. Downloads are never automatically executed, extracted or flashed.

## Desktop companion

[qDbruce](../qdbruce/README.md) is a Windows companion with a qT-Embed-style
interface. It uses Dbruce's existing USB drawing/navigation commands and WebUI
file APIs; no extra firmware update is needed to expose those APIs. Actual
hardware compatibility remains untested. File transfers currently need WebUI
over Wi-Fi; the display reconstructs drawing commands with some visual limits.

## Cards interface

The default home screen now uses a **3x3 paged card grid** on the 320x170 display,
with icons beside labels, outlined cards, a solid selected card, a page counter
and a full selected-item label in the footer. Only changed cards repaint while
turning the encoder. Native submenus and T-Shop choices use matching outlined
lists with a breadcrumb and position indicator. Long labels are bounded to the
screen; existing navigation and menu callbacks are retained.

The layout takes inspiration from the device screen pictured by
[Vandeta](https://axagt40.github.io/Vandeta/). This is an original renderer using
Bruce's existing icons, without Vandeta branding or crown artwork.

Cards become the default when the new `dbruceCards` preference is absent.
The **Main Menu** setting offers Dbruce cards, Carousel and Grid.
The legacy `mainMenuStyle` value is retained. The first Cards UI launch applies
the requested neon-magenta-on-black display palette, then preserves subsequent
colour changes through the normal settings. Other settings are retained. Custom GIF
home-screen artwork remains available through the legacy carousel layout.

This changes home and menu presentation. Existing tool-specific screens remain.

## Image size and installation

Application: **4,718,224 bytes**. Configured stock slot: **4,653,056 bytes**.
Remaining: **-65,168 bytes**. A negative value means it does not fit.
Do not install into a smaller slot. The web flasher accepts only a verified,
fitting existing OTA slot after a backup and explicit confirmation. No partition
changes, full erase, factory/launcher writes or boot-selection changes.

The image is application-only, not a merged image. Hardware operation and USB
flashing are untested for this build. No device or attached microSD was modified.
Previous builds remain available in the repository.

## Checking your download

The current image is `Dbruce-1.17-130fc0860743-app.bin`.

```text
Bytes:   4718224
SHA-256: 130fc0860743d1e5cbd5f8c1ca28d74156e2b7fc6711620ac573824bbfbec005
```

The website verifies both before saving the BIN. If you then copy it to microSD,
verify the copied file too. In Windows PowerShell, replace the path below:

```powershell
(Get-Item -LiteralPath "X:\Dbruce-1.17-130fc0860743-app.bin").Length
Get-FileHash -Algorithm SHA256 -LiteralPath "X:\Dbruce-1.17-130fc0860743-app.bin"
```

An incomplete SD copy caused an earlier Launcher `APP: Flash Read Failed` report.
Check size and hash first; other causes still require investigation. Do not
repartition or overwrite Launcher to work around an installation error.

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

## Previous build

The earlier `e23eecfed800` BIN remains in `firmware/`. Its matching source and
verification are retained at [commit 053ef12](https://github.com/denagiu54/T-Store/tree/053ef12c9b87bc10d899b2b13717e84187412b8f/dbruce).
That first build added T-Shop but kept the old interface. The current build
adds the Cards UI described above.
