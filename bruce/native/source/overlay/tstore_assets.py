"""Generate web assets locally, without modifying radio libraries or posting source online."""
Import("env")
import gzip
from pathlib import Path

root = Path(env.subst("$PROJECT_DIR"))
output = root / "include/webFiles.h"
chunks = ["#pragma once\n#include <Arduino.h>\n"]
for path in sorted((root / "embedded_resources/web_interface").iterdir()):
    if path.suffix not in (".html", ".css", ".js"):
        continue
    data = gzip.compress(path.read_bytes(), mtime=0)
    name = path.name.replace(".", "_")
    chunks.append("const uint8_t " + name + "[] PROGMEM = {\n")
    for offset in range(0, len(data), 24):
        chunks.append(",".join("0x%02x" % byte for byte in data[offset:offset+24]) + ",\n")
    chunks.append("};\nconst uint32_t " + name + "_size = " + str(len(data)) + ";\n")
text = "".join(chunks)
if not output.exists() or output.read_text() != text:
    output.write_text(text)
