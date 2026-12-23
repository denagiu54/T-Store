"""Check the smaller stock-firmware app with the same pinned host interpreter."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
runtime=root/'tools/tstore/runtime'
source=root.parent/'Bruce-TStore/T-Store.js'
text='var module={exports:{}};\n'+source.read_text()+'''
var app=module.exports({});
if(app.sha256([97,98,99])!=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")throw new Error("Checksum interoperability failure");
print("Stock app parsed and SHA-256 known-answer check passed in pinned MicroQuickJS.");
'''
path=runtime/'stock-smoke.js';path.write_text(text)
subprocess.run([str(runtime/'runtime.exe'),str(path)],check=True)
