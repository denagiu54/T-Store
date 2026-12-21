# Reconstruct the native Bruce source

1. Clone [BruceDevices/firmware](https://github.com/BruceDevices/firmware) with its submodules and check out commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d` (tag `1.17`).
2. From that checkout, inspect and apply `integration.patch` using `git apply --check` followed by `git apply`.
3. Copy the contents of `overlay/` into the checkout. The bundled UI is already generated as `app/T-Store-Large.js`; regeneration is not needed to build it.
4. Follow [BUILD.md](../BUILD.md) for the isolated PlatformIO setup and required compiler/package patches. Actual installed package specs are in [dependencies.json](../dependencies.json). Do not run upstream radio validation bypass scripts; this build retains normal driver validation.

The original repository-relative layout is retained in the overlay. To regenerate the app from `tools/tstore/large-ui.js`, `make_app.py` also needs the stock `bruce/T-Store.js` helpers: copy that existing script to a sibling `Bruce-TStore/T-Store.js` directory as described by its path, or adapt that one source path for your checkout. The generated full app is included so it is not a build-time dependency.

Build target: `lilygo-t-embed-cc1101`. The normal build wrapper deliberately returns an error when the compiled application exceeds `custom_16Mb.csv`; the current published binary is diagnostic and oversized for that stock slot. The installable-release exporter retains its size guard.

The source includes the menu integration, native bridge, TLS memory wrapper, asset helpers, host tests and trusted UI. Dependencies remain under their upstream licenses. The upstream [AGPL-3.0 license](../LICENSE) is retained. No credentials, portable compiler binaries, PlatformIO caches or connected-SD data are included.
