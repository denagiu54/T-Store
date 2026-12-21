T-Store adds a data-only catalog browser to the existing ESP32 port. Open **Apps > T-Store**. The original SD application browser remains under **Apps > Browse SD applications**. Existing main-menu customization is preserved.

T-Store now also has a **direct GitHub browser**, without requiring a catalog:

1. Connect using the existing firmware Wi-Fi menu, then open T-Store.
2. Select **Search GitHub** for a repository query, **Search by owner** for a username or organization (an optional leading `@` is accepted; forks are included), or **Open GitHub owner/repo** for a known repository.
3. Open a repository and navigate its directories. Directory listings load on demand, so browsing does not require the entire repository tree.
4. Choose **Choose SD destination** to set a directory such as `/ext/infrared` or `/ext/downloads/tstore` (default). This setting is session-only.
5. Select an individual file, or enter a folder and select **Copy this folder to SD**. A recursive metadata query counts the selected files before confirmation; only the chosen files are downloaded.
6. Confirm the displayed selection, revision, file count, byte count and destination. Downloads show byte progress; Back cancels. Existing destination files are skipped, never overwritten. Completed files remain if a later file fails or the transfer is cancelled.

Copying a folder preserves that folder's name and contents under the destination: selecting `assets/remotes` with destination `/ext/infrared` produces `/ext/infrared/remotes/...`. Selecting an individual file copies its basename into the destination.

Direct GitHub copies accept all file extensions, including source, scripts, `.fap` packages, firmware images, archives, unknown extensions and files without an extension. Files remain ordinary SD data: T-Store never executes, flashes, extracts or activates them. Copying does not establish compatibility or publisher approval. Catalog installation retains its supported-format rules. Symlinks and submodules are not followed. Each nonempty file is limited to 16 MiB. Names use bounded, portable ASCII segments. Listings/plans are limited to 1,024 nodes and 512 KiB JSON; truncated folder plans are rejected rather than silently copied in part. Choose a smaller folder if needed.

GitHub browsing searches **public repositories**, then browses their files; it does not provide global code/file-content search. It requires no token and is subject to public GitHub API rate limits. It is online-only; the separate catalog browser retains its offline caches. A branch is resolved to a commit before browsing/downloading. TLS and exact byte size protect the transfer; locally computed SHA-256 values, source repository, commit and destination are appended to `/ext/apps_data/tstore/github-downloads.jsonl`. Those locally computed hashes are **not** publisher-provided integrity verification. GitHub copies do not enter the catalog package Installed/Updates/Uninstall database. Review licensing and compatibility yourself before using copied data.

Publishing files uses exclusive `CREATE_NEW` opens because this port's `storage_common_rename()` can remove an existing destination before copying. Storage checks allow room for both the staged download and its final copy. A power cut during that final copy can leave a partial destination; it is preserved/skipped on subsequent attempts rather than overwritten automatically.

Implemented behavior:

- All requested sections are present: Featured, Search, Applications, Games, Themes, Animations, Music and Sounds, File Collections, Installed, Updates, Repository Manager and Settings.
- Uses native Submenu, TextInput, Widget, TextBox and Loading modules. The existing target input driver and dispatcher provide rotary navigation and Back. Catalog pages contain eight entries; search matches name, author and description without case sensitivity.
- Adds, edits and removes up to eight public HTTPS JSON catalog URLs. GitHub raw file URLs work without authentication. No GitHub token, repository cloning, source compilation or arbitrary code loading occurs on the device.
- Embedded starter metadata plus SD caches support offline browsing. Refresh is explicit. T-Store requires an already-connected Wi-Fi service and never changes Wi-Fi, Bluetooth or RPC settings. Offline mode is a session setting.
- Shows descriptions, author, opaque upstream version/revision, size, license, source, hash and support status. Catalog publisher claims are displayed as such; a hash does not authenticate a publisher.
- Explicit confirmation, streaming download progress, Back cancellation, available-space checks, exact size and SHA-256 checks, temporary downloads, data validation, update detection, receipts and confirmed uninstall.
- Separate FreeRTOS HTTP task avoids the port's Furi-thread TLS limitation. TLS uses the existing ESP-IDF certificate bundle, including hostname and time checks. Redirects are rejected. A valid device clock is required.

Supported content:

| Format | Category | Handling |
|---|---|---|
| `.mp3` | `music` | Existing compiled Streaming app; source supports MP3 files and file-path arguments. Hardware playback still needs testing. |
| `.txt`, `.md` | `collections` | T-Store plain-text reader, at most 64 KiB, rejecting binary controls. Markdown is displayed as plain text. |
| All other catalog formats | any | Browse metadata if schema-valid, but catalog installation is blocked. Includes ARM/ESP `.fap`, JS, ELF, source, archives, themes, animations and wallpapers. Direct GitHub data copying is described above. |

Games, downloadable utilities, educational executable applications, themes, animations and wallpapers do **not** have verified installable starter entries. Their menu sections are present but this is not a general application package ecosystem. Native applications require a separately reviewed firmware change. Theme and animation pack installation requires multi-file format and activation validation. This implementation deliberately makes no compatibility claim for those resources.

Catalog schema 1:

```json
{
  "schema": 1,
  "items": [
    {
      "id": "stable-identifier",
      "name": "Human-readable name",
      "category": "music",
      "author": "Publisher",
      "version": "actual-tag-or-commit",
      "description": "Plain text description",
      "license": "actual-SPDX-license",
      "filename": "safe-name.mp3",
      "sha256": "64 actual hexadecimal characters",
      "size": 123,
      "url": "https://public.example.org/pinned-file.mp3",
      "source": "https://public.example.org/license-and-provenance",
      "target": "esp32s3-lilygo_t_embed_cc1101",
      "featured": true
    }
  ]
}
```

The URLs and values in that schema illustration are placeholders, not real download resources. Use [starter_catalog.json](starter_catalog.json) for the actual verified starter entries. A repository file collection must provide this metadata; arbitrary GitHub directory listings are not treated as verified catalogs. No public remote T-Store catalog URL is invented or preconfigured. The built-in catalog is embedded in the binary; the JSON copy can be hosted at an HTTPS location controlled by its publisher.

Catalog limits: 64 KiB JSON, nesting depth eight, at most 96 entries per catalog and 96 visible entries across all catalogs (starter first, then repositories in saved order). Excess aggregate entries are not shown. IDs must be unique within a catalog. All required string fields are nonempty and bounded; control characters are rejected. Filenames use ASCII alphanumeric characters, hyphens, underscores and interior periods; traversal, percent encoding, separators and trailing dots are rejected. Only exact target matches and the data formats above are installable. Maximum MP3 size is 16 MiB. Metadata receipts are limited to 64 KiB; installations fail and roll back if that database is full.

T-Store-owned runtime layout:

```text
/ext/apps_data/tstore/
  repositories.json       # URL list, with .new/.bak transaction files
  installed.json          # receipts, with .new/.bak transaction files
  cache/<url-hash>.json    # validated catalogs, with recoverable backup
  downloads/content.part  # one active temporary download
  files/<origin-id-hash>-<content-sha256>.<extension>
```

Each repository URL namespaces its IDs. Editing a URL changes that namespace; existing receipts remain installed and can be uninstalled. Filename extensions never determine an executable launch. Existing final files are reused only if their full hash matches; differing files are preserved. Updates create new content-addressed files and retain earlier versions. A receipt-save failure rolls back the new installation. Uninstall refuses to delete modified files. Retained old versions and orphaned files after a power failure are not automatically deleted. Metadata uses flush plus rename/backup recovery; this is not a guarantee of transactional FAT behavior during power loss, which needs hardware testing. This version does not adopt/overwrite files outside its managed directory.

Updates means the same repository/ID now has a different hash **and** different version string. Versions are opaque: commit hashes and arbitrary tags cannot establish chronological ordering. A changed catalog may point to an older version; review the displayed revision before confirming.

The starter catalog pins `uncle-sheepsky/duru-ai-cc0-bgm` at commit `21f08fd3e3e63454e6993666ae48a45ab7db60cc`. The creator explicitly places the recordings and guide under CC0-1.0; the selected Arcade Vibe track is described as original and purely synthesized. The starter includes that MP3, its creator guide and the CC0 license, with exact upstream sizes and SHA-256 values. [STARTER-LICENSE.txt](STARTER-LICENSE.txt) retains the upstream license. Regeneration is explicit via `tools/tstore/make_starter.py` and uses network access; it does not execute upstream code.

Validation helpers:

- `tools/tstore/run_host_tests.py` compiles the **actual backend** with in-memory SD and deterministic HTTP mocks, using the optional portable Zig test compiler. It never uses the attached SD or the network. Crypto calls use Windows BCrypt SHA-256 in the host harness; the firmware uses ESP-IDF mbedTLS.
- `tools/tstore/setup_host_compiler.py` is an explicit, optional network/install operation. It verifies the official Zig release archive's SHA-256 and extracts only within `build_tstore_host/tools`. It does not update PATH or ESP-IDF.
- Build with `Build-Flipper-TStore.cmd` from the project root. It requires exactly ESP-IDF 5.4.1, uses isolated `build_tstore541`, and copies only the application image. It preserves any existing named release image. It performs no flash or SD operations.

Hardware acceptance still required: boot with this board revision, encoder/Back/keyboard behavior, Bluetooth pairing and RPC regression, RGB settings persistence, real Wi-Fi association, TLS clock synchronization, SD exhaustion/removal, cancellation during a stalled transfer, MP3 playback and power-loss recovery. Source support and successful compilation do not establish device compatibility.
