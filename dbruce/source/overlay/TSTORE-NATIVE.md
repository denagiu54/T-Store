# T-Store native downloader for Bruce 1.17

This separate build adds **JS Interpreter → T-Store** (the Scripts menu) to Bruce. Connect Wi-Fi, search
public GitHub repositories or enter `owner/repo`, browse folders, select a file
or folder, choose an SD destination, and confirm the copy. The store UI is bundled
in the application image; an additional SD script installation is unnecessary.
Downloaded scripts are never executed by the store.

**Search by owner** accepts a GitHub username or organization (an optional leading
`@` is accepted) and lists its public repositories with next/previous pages. It
includes forks and uses the owner-qualified GitHub repository search API; it requires no token and
shares the normal search rate limit. **Search GitHub** still accepts ordinary
repository queries, and **Open owner/repo** opens a known repository directly.

Based on BruceDevices/firmware tag `1.17`, commit
`2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`, under AGPL-3.0. This is a custom build,
not an official Bruce release. Source changes and the bundled script must accompany
redistributions under the applicable license.

## Large folders

The old 96 KiB file and 64-file plan limits are replaced by native streaming and
a depth-first folder walker. Only one directory entry per copy step and up to 32
directory cursors are retained in JS. File data stays outside the JS heap. Native
body streaming and SD read-back share a 16 KiB buffer. Fixed, chunked and
close-delimited bodies are decoded with a 10-second network-idle deadline and
cancellation checks, including while waiting for body bytes.
A 1 GiB folder can be copied file by file when GitHub serves the files and the SD
has sufficient free space. This has been tested with simulated byte totals, not
with a physical 1 GiB download on the board.

Files are limited to 2,147,483,647 bytes by the native API and HTTPClient's signed
lengths. GitHub's regular file hosting limits still apply. Files of any extension,
including archives, source files, firmware images and ARM `.fap` binaries, may be
copied as ordinary SD data. T-Store never executes, flashes or extracts them, and
copying a file does not establish Bruce compatibility. External Git LFS objects
and release-page downloads are unsupported. JS apps must use compatible APIs;
radio files must fit the hardware and firmware's supported formats. Review
repository licensing yourself.

Public GitHub API calls need no token and remain subject to GitHub rate limits.
Nonrecursive directory JSON is streamed to SD and indexed one node at a time;
each raw directory response is capped at 16 MiB and individual entries at 8 KiB.
Truncated listings are rejected. Search and repository metadata responses stream
to a private SD temporary file (16 MiB limit) and are parsed with endpoint-specific
field filters. The projected JSON returned to JavaScript is limited to 64 KiB.
Generic native fetch calls without a projection retain the 64 KiB buffered limit.
Errors distinguish HTTP status, TLS failures and body transfer failures; the UI
mentions a resumable copy only when an unfinished copy checkpoint exists.
File paths are conservative ASCII; symlinks, submodules, dotfiles and path
traversal are excluded. Existing destination files are skipped, including FAT
case-insensitive name collisions.

## Failure handling

This SDK normally forces mbedTLS allocations into internal RAM. T-Store's
synchronous native calls opt their current task into PSRAM allocations, falling
back to the original SDK allocator if PSRAM is absent or exhausted. A linker
wrapper leaves other tasks on the original allocator. The SDK's existing
`heap_caps_free` handles both heaps. Certificate, hostname and date validation
and the full CA bundle remain enabled. Host allocator tests cover task isolation,
fallback, integer overflow and restoring the original scope. ESP32 TLS operation
still requires hardware testing.

Metadata, cached indexes, partial files, copy checkpoints and per-download JSON
receipts stay under `/apps_data/tstore-bruce/`, with native data in `native/`.
The selected commit is pinned. Each download is checked against its Git blob
identity, hashed with SHA-256, then read back from SD and checked again before
the final rename. These are integrity checks, not publisher approval or a license
verification. An optional expected SHA-256 can be supplied to the native API.

Back pauses an active body write or verification loop. Connection, TLS handshake
and header waits have bounded configured timeouts and can delay cancellation.
Temporary files are retained for retry. Resume rehashes existing partial bytes,
requests a byte range, and validates status, offset, total and length before
appending. A server ignoring Range causes a checked restart. A GitHub rate limit
or disconnected network stops the job; choose Resume copy after recovery.
Existing partial files are not proof of validity; they are verified before
publication. Completed files remain when a folder copy stops. After power loss
between publish and checkpoint, the repeated step skips the existing file.

HTTPS uses the SDK's built-in full CA bundle with certificate and hostname
verification enabled. A duplicate project CA bundle was removed to save flash;
the SDK trust store stays enabled. An unset clock is synchronized by SNTP before connection;
failure to obtain a usable clock stops the request. Redirects are rejected.
Cached browsing works offline only for previously indexed folders. There is no
automatic background retry, arbitrary source compilation or native-code loader.

## Building

Run `python tools/tstore/pio.py run -e lilygo-t-embed-cc1101` with the existing
local PlatformIO Python installation. The helper maps this directory to a
temporary `B:` drive if free, to work around Windows path-length limits. It uses
isolated `p/`, `l/`, `c/`, `b/` and `.pio-tstore/` directories and the previously
installed portable Zig compiler for MicroQuickJS header generation. It does not
modify existing Arduino or ESP-IDF installations. If `B:` is already mapped to
another directory, stop and choose a free drive rather than changing that mapping.
For another checkout location, set `TSTORE_PIO_PYTHON` to its PlatformIO Python
executable and `TSTORE_ZIG` to the portable Zig executable before invoking the helper.
For a fresh setup, run the helper with `pkg install -e lilygo-t-embed-cc1101` first,
then run the build; the preparation step fixes isolated package-path bookkeeping.

The upstream radio-library bypass pre-script is excluded and its corresponding
override removed, retaining normal driver validation. The original board `-O2`
and framework `-Os` compiler settings are retained. The full SDK CA bundle is
retained; no feature cuts or size-reduction overrides are applied.
The current image exceeds the original application slot, so it has not been
exported as an installable release. Restored compiler settings have not been
rebuilt or hardware tested. Web assets are compressed
locally without an online minification service. Automatic merged firmware output
from the upstream custom post-build script is disabled. PlatformIO still creates
a factory-image intermediate; the release exporter copies only `firmware.bin`,
never that combined image. Partition definitions are unchanged; `custom_16Mb.csv` assigns
`0x470000` (4,653,056 bytes) to the application. This does not establish that a
connected multiboot device has a slot of that size. No flashing is performed.
The helper and release exporter independently reject an oversized application,
because PlatformIO's generic board maximum is larger than this configured slot.

## Validation and hardware work

Host tests cover path and range policies, streaming JSON parsing, simulated 1 GiB
accounting, and the actual app's folder walker with mocked SD/native transfers:

```text
node tools/tstore/test_large.cjs
python tools/tstore/test_runtime.py
```

The latter runs the actual app with pinned MicroQuickJS 0.0.6 and a 512000-byte
heap on a 64-bit Windows host. It does not emulate ESP32 networking, SD or TFT.
The upstream full build emits LTO type/ODR warnings in display and BLE libraries,
and bounds warnings in audio codec code. These are not resolved by the store
changes; successful linking does not establish display, Bluetooth or media-decoder
runtime compatibility. The store does not preview or play downloaded media.
Compile/run `tools/tstore/test_core.cpp` with a C++17 host compiler for portable
policy checks. Hardware validation must cover boot, encoder/back, Wi-Fi scanning
and connection, certificate failures, real download speed and memory stability,
range resume, cancellation during a stall, low space, SD removal/power loss,
and coexistence with existing RGB/Bluetooth settings. No connected SD card or
device partitions are changed during development.
