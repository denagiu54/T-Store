# T-Store for Bruce 1.17

A single-file JavaScript app for **Bruce 1.17**: connect Wi-Fi, search a public GitHub repository, browse its folders and copy only the file or folder you choose onto the microSD. No catalog and no whole-repository download are required.

**Experimental; host-tested, not tested on a physical T-Embed.** No firmware was flashed or replaced, and no connected SD card was modified while developing this app.

## Install

1. Download [T-Store.js](T-Store.js).
2. Copy it into the **SD script folder Bruce currently uses**. If setting up a new script folder, use `/scripts/T-Store.js`.
3. Open **JS Interpreter → T-Store.js** in Bruce.

Bruce 1.17's source checks `/scripts`, `/BruceScripts`, then `/BruceJS`, checking SD and LittleFS in that order for each name. If an earlier directory already exists, simply creating a later `/BruceJS` directory may not make the app visible. Use your existing SD script directory. A full build with the JS Interpreter enabled is required; Lite/disabled-interpreter builds cannot run this app. If you already have a different `T-Store.js`, back it up or choose a different filename before copying.

This is a Bruce JavaScript app, not an ESP32 firmware `.bin`, Flipper `.fap`, flash image or replacement launcher. Keep your existing multiboot setup and the Flipper version unchanged.

## Use

- **Connect Wi-Fi** opens Bruce's existing connection menu. Search/copy also offers connection if needed.
- **Search GitHub** searches public repositories. **Open owner/repo** opens an exact repository without searching.
- Turn the encoder and select using Bruce's native menus and keyboard. Enter folders normally; Back returns to the parent.
- **Choose SD destination** changes where copies go. The default is `/Downloads/T-Store` on SD. The path is relative to the SD root: use `/scripts` or `/BruceJS` for your existing script folder, not the Flipper `/ext` prefix.
- Select one file, or enter a folder and select **Copy this folder**. Review the pinned commit, count, byte size and destination, then confirm.
- A selected folder keeps its own name and descendants under the destination. Selecting `apps/games` with destination `/scripts` creates `/scripts/games/...`. A single selected file copies its basename.
- Existing files, including names differing only in ASCII case, are skipped. There is no overwrite or uninstall operation in this version.
- Downloaded `.js` files are copied as data. T-Store never calls `load`, `eval`, `runtime.runFile`, an imported remote module or any other loader on them. Review scripts yourself and launch them separately through Bruce if you choose.

## Supported transfers

`.js`, `.json`, `.txt`, `.md`, `.csv`, `.ir`, `.sub`, `.nfc`, `.rfid`, `.rtttl`, `.mp3`, `.wav`, `.png`, `.jpg`, `.jpeg`, `.bmp` and `.gif`, plus named `LICENSE`, `COPYING`, `NOTICE` and `README` files. Native binaries, firmware images, ARM `.fap` files, archives and other source/script languages are blocked. Symlinks and submodules are not followed. Recognizing an extension does not prove a specific file is compatible with Bruce or licensed for your use.

GitHub browsing permits you to select unreviewed content; this is not a curated or publisher-authenticated application catalog. The app does not download the rest of the repository, install dependencies, extract archives, change startup scripts or activate themes automatically. Include the repository's license/notice when copying an app that requires it.

## Limits

Bruce 1.17 has a bounded MicroQuickJS heap and a blocking HTTP API. This implementation deliberately fits that interface:

| Limit | Behavior |
|---|---|
| Per file | **96 KiB** maximum, including assets; larger files are shown as blocked |
| JSON response/cache | **64 KiB** at the script layer |
| Directory or recursive plan | **256 nodes** maximum; truncated/oversized results are rejected |
| Copied files per folder plan | **64** maximum |
| Search | 5 repositories per page; public repository search, not global file/code search |
| Folder depth | 20 navigation levels |
| Names | Bounded portable ASCII path segments; unsafe/hidden paths omitted |
| Offline | Recent repository revisions and visited folder listings; only the last search page is cached |
| Cancellation | Between file requests and before publishing a completed request; **cannot interrupt an active HTTP request** |

The display shows file-level progress, not streamed byte progress inside the native HTTP call. Large media files and large repository folders are outside this script's current limits. Select a smaller folder or file. The underlying HTTP wrapper allocates its response before returning control to JavaScript; the script cannot impose a native pre-allocation response limit or control a stalled request's timeout.

## Storage and integrity

Every file-system operation explicitly uses `{ fs: "sd", path: ... }`, preventing Bruce's default fallback to LittleFS. Free space is checked using `storage.spaceSDCard()` (Bruce 1.17 reports **KiB**), allowing staging space. T-Store metadata is kept separately from the Flipper store:

```text
/apps_data/tstore-bruce/
  settings.json           # Destination and recent pinned repositories
  settings.json.bak       # Previous metadata when updated
  cache/                  # Search and immutable tree listings
  downloads/file.part     # Temporary selected-file download
  downloads.jsonl         # Source, destination, size and local SHA-256 records
```

The repository's branch is resolved to a commit before browsing/downloading. Download size must match that pinned GitHub tree. SHA-256 is calculated over the downloaded bytes, then checked against an SD read-back of the temporary file before publication. This detects a mismatching SD write, **not an untrusted publisher**: GitHub does not provide a publisher SHA-256 for arbitrary files. Records explicitly mark `publisherVerified: false`.

On the inspected ESP-IDF FAT implementation, native `SD.rename` uses `f_rename`, which refuses an existing destination. The app also checks for existing destination files immediately before publication and never deletes them to make space. A failed/cancelled current transfer removes its app-owned temporary file; earlier completed copies stay on SD. Metadata uses temporary writes, read-back and backup rotation. Physical power-loss/concurrent-access behavior still needs hardware validation.

HTTPS goes through Bruce's existing `wifi.httpFetch`. **The 1.17 script API does not expose a CA/certificate configuration or certificate-verification status**, so this app cannot independently enforce or attest the firmware's TLS verification policy. It never calls an insecure-mode API, downgrades to HTTP or changes security settings. A firmware that rejects a TLS connection must be fixed through a verified firmware networking implementation; T-Store does not bypass that failure.

## Verification

Target APIs were inspected in the actual **Bruce 1.17** release, commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`:

- [Wi-Fi and HTTP](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/wifi_js.cpp)
- [SD storage and units](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/storage_js.cpp)
- [Dialogs](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/dialog_js.cpp)
- [Keyboard](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/keyboard_js.cpp)
- [Module exports](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/mqjs_stdlib.c)
- [Interpreter and script-folder selection](https://github.com/BruceDevices/firmware/blob/1.17/src/modules/bjs_interpreter/interpreter.cpp)

`node tests/test.cjs` runs the **actual app source** with in-memory SD and deterministic HTTP mocks. It checks paths, SD-only access, binary preservation, standard SHA-256 vectors, selected file/folder copying, source/symlink rejection, cache reuse, offline browsing, rate-limit errors, write/read-back failure, existing-file races, cancellation and the complete native-menu workflow. These host checks do not run the MicroQuickJS engine or establish physical-device compatibility. `node --check T-Store.js` checks syntax; the app uses conservative `var`/function syntax and no external npm libraries.

Hardware acceptance still required on the user's actual 1.17 build: script parsing/heap use, encoder and keyboard, Wi-Fi/TLS connection, a small `.js` copy plus a binary asset, SD-full/removal, interruption during a request, cache recovery and preservation of existing scripts. No connected SD files were accessed by these tests.
