# qDbruce

A Windows desktop companion for Dbruce on the LilyGO T-Embed CC1101 Plus.

**The idea is inspired by [qFlipper](https://github.com/flipperdevices/qFlipper),
by Flipper Devices and its contributors. The T-Embed layout and licensed assets
come from [qT-Embed](https://github.com/Sor3nt/qT-Embed).** qDbruce adapts that
desktop-companion idea to Dbruce; it is an independent project.

Version 0.3.0 adds a subtle optional scanline, consistent accent-derived control
colours, clearer keyboard focus, styled theme sliders and tidier information
rows. The theme dialog can be moved by its header. Turn off **Animate scanline**
in Theme for a static background. Connection and transfer behaviour is unchanged.
Version **0.3.1** rebuilds the interface around the supplied qT-Embed reference:
an 830×500 frameless window, the same bundled pixel fonts and device line art,
green grid, icon tabs, information panel, advanced controls, root-drive file
browser, Logs footer and theme controls. Dbruce's name and actual data replace
Flipper-specific labels. The original qT-Embed assets are retained under GPL-3.0
with their source pinned in `assets/reference/SOURCE.json`.

This remains a Dbruce companion with its own backend. It does not implement
Flipper RPC. Unknown device fields show a dash or “not reported”; controls for
unsupported backup, restore, erase and reinstall operations stay disabled.
The Update button opens the existing verified-slot web flasher.

![qDbruce 0.3.0 disconnected window](assets/preview.png)

## Run on Windows

Extract the complete portable ZIP and open **qDbruce.exe**. Keep the `_internal`
folder beside the EXE. The app is unsigned; there is no installer or background
service. Do not copy just the EXE out of its folder.

Packaged builds are available as artifacts from the
[qDbruce Windows build workflow](https://github.com/denagiu54/T-Store/actions/workflows/qdbruce-windows.yml).
GitHub may require sign-in to download workflow artifacts.

## USB display and controls

1. Boot Dbruce normally. Close any other program using its serial port.
2. Leave **AUTO (DETECT)** selected to connect when one matching USB port is found. You can also choose a COM port, then click
   **CONNECT YOUR T-EMBED**. The app verifies the actual firmware reply before reporting a connection.
3. Double-click the device image or press **Ctrl+D** for display/navigation
   controls, then **Start display**. Navigate once to repaint the menu.
4. Use Previous, Next, Select and Back; screenshots save locally as PNG.

The COM menu also offers **Wi-Fi file manager**. Right-click the main window
for refresh, USB disconnect, display controls and **Verify local BIN**. **Logs**
expands the window; **Theme** offers presets and hue/saturation/brightness.

Auto mode now checks for exactly one native Espressif USB port (303A:1001), then opens it and sends the read-only info command. Connected is shown only after a Bruce/Dbruce identity reply. Multiple matching ports require manual selection. Right-click and uncheck Auto connect USB to disable discovery. Busy or unsupported ports produce an error and a bounded retry delay.

DTR/RTS are set false before opening the
115200-baud connection. Display streaming starts after a successful identity handshake. It can also be started and stopped from the controls dialog. The first screen may require an encoder turn to repaint.
On disconnect the app attempts to stop its stream and closes the serial port.

The display is reconstructed from Bruce's existing TFT drawing-command stream.
Basic geometry, text, dimensions and RGB565 colours are supported. Fonts are
approximated; image-path packets do not contain pixels and are not rendered.
Missing assets, dropped packets or custom drawing routines can cause differences.
This is **not a pixel-perfect screen mirror**. No preview is presented as live
until a drawing packet arrives.

## SD file manager

1. Start **WebUI** on Dbruce and note the device IP address.
2. Open the file-icon tab (or **Ctrl+F** without USB), select **SD Card**,
   then enter `http://device-ip` and your WebUI credentials.
3. Browse folders, download files, upload a file or create a folder. **Internal
   Flash** supports browsing/download only; writes are disabled there.

Authentication uses the existing `BRUCESESSION` cookie; credentials and cookies
are kept in memory, never saved to a configuration file. The firmware's HTTP
WebUI sends credentials and files without transport encryption on that local
connection. HTTPS certificate verification stays enabled for HTTPS endpoints.

Transfers run in a worker thread with progress and cancellation. Downloads use
a local temporary file, check Content-Length when supplied, then publish to a
new local filename without replacing existing files. The reported download
SHA-256 is calculated locally; the firmware does not supply an expected SHA-256.

Uploads check reported free SD space conservatively and receive a unique
`qd-<random>-` prefix, preserving original destination files. They are read back
and compared by SHA-256 before success is reported. Cancellation or an error can
leave a uniquely named partial file on the device; it is not silently deleted.

**Close other WebUI sessions during uploads.** Bruce's existing WebUI stores
the upload filesystem and folder globally. qDbruce selects SD and the folder
immediately before uploading and verifies the intended path afterwards, but
cannot make those server-side operations atomic against another client. No
firmware source or API was changed to add this companion.

USB-only binary file transfer, folder-recursive transfer, deletion and renaming
are not implemented in this first desktop release. Use the existing WebUI for
those operations. Files copied by qDbruce are never executed or flashed.

## Firmware

**Verify local BIN** checks the ESP32-S3 header, full SHA-256 and exact byte count
against the published release manifest over HTTPS. This does not establish that
the image fits the device. Installation opens the existing
[web flasher](https://denagiu54.github.io/T-Store/#flash), with its real partition
inspection, backup, size and security gates. qDbruce has no automatic updater,
full-flash operation, partition writer or boot-selection command.

## Build and tests

Python 3.11 x64 was used for the Windows build. Qt/PySide6 6.8.3, pyserial 3.5,
and PyInstaller 6.19.0 are pinned. From this directory:

```powershell
.\build-windows.ps1
```

The script creates a project-local `.venv`; output is `dist/qDbruce/qDbruce.exe`.
To run from source after installing `requirements.txt`: `python main.py`.

```powershell
python -m unittest -v
python main.py --smoke-test
```

The tests exercise the actual parser and HTTP client against a loopback mock:
fragmentation, malformed dimensions/lengths, path validation, authentication,
binary transfer, corruption, insufficient space, cancellation and no-clobber
downloads. The GUI smoke test opens a disconnected window and exits. It lists
available ports but never opens one. These checks do not replace USB, Wi-Fi,
encoder, real SD storage or long-transfer tests on the board.

## Credits and licence

By [denagiu54](https://github.com/denagiu54). Layout reference:
[Sor3nt/qT-Embed](https://github.com/Sor3nt/qT-Embed), a qFlipper-derived project
under GPL-3.0. The reference fonts, icons and device image come from that GPL-licensed
repository at commit `fcb9e73efa7fe7bbab5583ff82a66fbfe94abeac`.
The Dbruce connection backend remains independent; this app does not claim
affiliation with qT-Embed,
Flipper Devices, Bruce Devices or LILYGO.

qDbruce source is GPL-3.0-or-later; see [LICENSE](LICENSE).
Qt/PySide, Python and other bundled runtime components retain their own licences;
see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). Shared Qt DLLs remain separate
in the portable package. The corresponding app source is in this directory.

[Report a bug or suggest a change](https://github.com/denagiu54/T-Store/issues).
Include app version, firmware build, board, connection type and exact error.
Remove credentials and private information from logs before posting them.

## USB recognition fix in 0.3.1

Earlier desktop builds waited for a click on the large connect heading. This build adds automatic single-port discovery, a real identity handshake, clear failure messages and an automatic display-stream request. On the development T-Embed, COM4 returned Bruce vDbruce-1.17; the actual worker recognized it and received the display dimensions packet. Initial pixel content still needs a device repaint. File transfers, long-running USB sessions and reconnect behaviour need further physical testing. No firmware, SD files or partitions were changed during that check.
