"""Prepare the dedicated T-Store build; never touch shared SDK installations."""
from pathlib import Path
root = Path(__file__).resolve().parents[2]
path = root / "src/modules/wifi/wifi_atks.cpp"
text = path.read_text()
marker = 'extern "C" int ieee80211_raw_frame_sanity_check'
if marker in text:
    start = text.index(marker)
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    path.write_text(text[:start] + "// T-Store retains normal driver frame validation.\n" + text[end:])
print("Dedicated build retains the normal radio-library validation.")
platform = root / ".pio-tstore/platforms/espressif32/platform.py"
if platform.exists():
    text = platform.read_text()
    before = "        pm.install(tl_path)\n\n        logger.info"
    after = "        pm.install(tl_path)\n        self.packages[tool_name][\"version\"] = paths['tool_path']\n\n        logger.info"
    if before in text:
        platform.write_text(text.replace(before, after))
        print("Fixed isolated platform tool-package bookkeeping after installation.")
