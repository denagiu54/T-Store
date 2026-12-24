# qDbruce runtime notices

qDbruce 0.3.0 is GPL-3.0-or-later. App source and build instructions:
https://github.com/denagiu54/T-Store/tree/main/qdbruce

The original desktop-companion idea is inspired by qFlipper by Flipper Devices
and its contributors: https://github.com/flipperdevices/qFlipper

The UI layout takes inspiration from Sor3nt/qT-Embed (GPL-3.0), which derives
from qFlipper. The bundled fonts, symbolic icons, USB cable graphic and device artwork are
from Sor3nt/qT-Embed, commit fcb9e73efa7fe7bbab5583ff82a66fbfe94abeac,
under the retained GPL-3.0 licence. See assets/reference/SOURCE.json for the
original paths. qT-Embed derives from qFlipper by Flipper Devices and its
contributors, with T-Embed changes by its credited upstream authors. No
Flipper RPC backend is bundled. The original assets remain unmodified; their
colour is adjusted at runtime to follow the selected theme.

Bundled runtime libraries keep their own copyright and licences:

| Component | Version | Licence / source |
|---|---|---|
| Python | 3.11 | PSF licence, https://www.python.org/downloads/source/ |
| Qt for Python / PySide6 / Shiboken6 | 6.8.3 | LGPL-3.0 / GPL-3.0, https://download.qt.io/official_releases/QtForPython/pyside6/PySide6-6.8.3-src/ |
| Qt Base / SVG used by the app | 6.8.3 | LGPL-3.0 / GPL-3.0 and third-party notices, https://download.qt.io/archive/qt/6.8/6.8.3/submodules/ |
| pyserial | 3.5 | BSD-3-Clause, https://github.com/pyserial/pyserial/tree/v3.5 |
| PyInstaller bootloader | 6.19.0 | GPL-2.0-or-later with bootloader exception, https://github.com/pyinstaller/pyinstaller/tree/v6.19.0 |

Qt libraries are dynamically linked and remain replaceable in `_internal`.
You may replace/relink the LGPL libraries and modify/debug those replacements
under their licence terms. No term in this application restricts that right.
The build is a folder distribution, not a single-file embedded Qt executable.

Licence texts are included in `licenses/` in the portable distribution. Python's
runtime licence and the Qt/PySide distribution notices are retained where supplied
by the packager. Obtain corresponding library source from the versioned links
above; app rebuild instructions and pinned dependencies are in README.md.
