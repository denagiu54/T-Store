"""Run the actual app in the pinned MicroQuickJS interpreter with a 512000-byte heap.
Host executable uses 64-bit pointers; networking and SD are mocked in JS.
"""
from pathlib import Path
import shutil
import subprocess
root = Path(__file__).resolve().parents[2]
source = root / 'l/lilygo-t-embed-cc1101/mquickjs'
dest = root / 'tools/tstore/runtime'
dest.mkdir(exist_ok=True)
zig = root.parent / '.rgb-build/Flipper/build_tstore_host/tools/zig-windows-x86_64-0.13.0/zig.exe'
for path in source.iterdir():
    if path.suffix in ('.h', '.c'):
        shutil.copy2(path, dest / path.name)
example = dest / 'example.c'
example.write_text(example.read_text().replace('mem_size = 65536;', 'mem_size = 512000;'))
def cc(*args):
    subprocess.run([str(zig), 'cc', '-O2', '-D_GNU_SOURCE', *args],cwd=dest,check=True)
cc('example_stdlib.c','mquickjs_build.c','-o','generator.exe')
for flag, name in (([], 'example_stdlib.h'), (['-a'], 'mquickjs_atom.h')):
    (dest/name).write_bytes(subprocess.check_output([str(dest/'generator.exe'),*flag],cwd=dest))
cc('example.c','mquickjs.c','dtoa.c','libm.c','cutils.c','-o','runtime.exe')
app = (root/'app/T-Store-Large.js').read_text()
test = 'var module = {exports:{}};\n' + app + '\n' + (root/'tools/tstore/runtime_smoke.js').read_text()
(dest/'smoke.js').write_text(test)
subprocess.run([str(dest/'runtime.exe'),str(dest/'smoke.js')],cwd=dest,check=True)
