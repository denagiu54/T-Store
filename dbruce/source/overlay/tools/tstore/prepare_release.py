"""Export only a successfully built application; never connect to a device."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
root=Path(__file__).resolve().parents[2]
binary=root/'b/lilygo-t-embed-cc1101/firmware.bin'
objcopy=root/'p/toolchain-xtensa-esp-elf/bin/xtensa-esp-elf-objcopy.exe'
for path in ('app/T-Store-Large.js',):
    original=root/path
    obj=binary.parent/(original.name+'.txt.o')
    extracted=binary.parent/(original.name+'.verify.raw')
    check=binary.parent/(original.name+'.verify.o')
    subprocess.run([str(objcopy),'--dump-section','.rodata.embedded='+str(extracted),str(obj),str(check)],check=True)
    if extracted.read_bytes()!=original.read_bytes():
        raise SystemExit('Embedded asset is stale; rebuild before exporting: '+path)
release=root.parent/'Bruce-TStore-Release'
release.mkdir(exist_ok=True)
capacity=0x470000
data=binary.read_bytes()
if len(data)>capacity: raise SystemExit('Application exceeds configured partition')
sha=hashlib.sha256(data).hexdigest()
name='Bruce-1.17-TStore-native-app.bin'
for destination in (release/name,root.parent/'RGB-Release/Firmware'/name):
    if destination.exists() and destination.read_bytes()!=data:
        raise SystemExit('Refusing to overwrite previous build: '+str(destination))
    destination.write_bytes(data)
shutil.copy2(root/'app/T-Store-Large.js',release/'T-Store-Large.js')
readme=(root/'TSTORE-NATIVE.md').read_text(encoding='utf-8')
first,rest=readme.split('\n',1)
(release/'README.md').write_text(first+'\n\n[Download application-only image]('+name+') · [Verification](verification.json) · [SHA-256 sums](SHA256SUMS.txt) · [Source changes](source/README.md)\n'+rest,encoding='utf-8')
shutil.copy2(root/'LICENSE',release/'LICENSE')
shutil.copy2(root/'github-probe.json',release/'github-probe.json')
manifest={
    'upstream':'https://github.com/BruceDevices/firmware',
    'upstreamTag':'1.17','upstreamCommit':'2b6ba4d490bfcf94ce2574c6154537dbd5838c3d',
    'target':'lilygo-t-embed-cc1101','applicationOnly':True,
    'optimization':'Original board -O2 and SDK -Os settings; no size-reduction override',
    'firmware':name,'bytes':len(data),'sha256':sha,'partitionBytes':capacity,
    'remainingPartitionBytes':capacity-len(data),'partitionTableChanged':False,
    'hardwareTested':False,'flashed':False,'connectedSdModified':False,
    'hostTests':[
        'Portable C++ policies, range validation, streaming tree parser and HTTP framing/I-O failure tests passed',
        'Actual JS with mocked SD/native bridge: 129 files, 1073741825 bytes, pause/restart/failure passed',
        'Pinned MicroQuickJS 0.0.6, 512000-byte heap, actual app, 128 mocked files and 1 GiB passed',
        'Desktop GitHub pinned LICENSE: Git blob integrity and HTTP 206 range checked'],
    'platform':'espressif32 55.3.39','arduino':'3.3.9','sdkLibraries':'5.5.4+sha.735507283d',
    'radioDriverValidation':'normal driver validation retained; upstream bypass excluded',
    'storageVerification':{
        'sdkVfsSource':'https://github.com/espressif/esp-idf/blob/v5.5.4/components/fatfs/vfs/vfs_fat.c',
        'fatFsSource':'https://github.com/espressif/esp-idf/blob/v5.5.4/components/fatfs/src/ff.c',
        'compiledSdkWrapper':'libfatfs.a vfs_fat_rename inspected: calls f_rename under its lock, without unlinking destination',
        'nameCollisionContract':'f_rename returns FR_EXIST for an existing different target in FAT and exFAT source branches',
        'physicalSdTest':False},
    'limitations':['ESP32 networking, SD and UI require physical tests','Upstream display/BLE LTO type warnings and audio codec bounds warnings remain unresolved','GitHub rate limits and normal file hosting limits apply',
                   'No external Git LFS objects or release-page downloads; all repository file extensions copy as data only, never executed, flashed or extracted',
                   'Existing multiboot slot capacity is not established by this build']}
(release/'verification.json').write_text(json.dumps(manifest,indent=2)+'\n')
# Record the actual installed package specifications, without machine-specific paths.
packages=[]
for folder in (root/'p',root/'l/lilygo-t-embed-cc1101'):
    for path in sorted(folder.glob('*/.piopm')):
        value=json.loads(path.read_text());value.pop('storage',None)
        spec=value.get('spec',{})
        if str(spec.get('uri','')).startswith('file://'):spec['uri']='isolated-local-tool-install'
        packages.append({'directory':path.parent.name,'metadata':value})
(release/'dependencies.json').write_text(json.dumps(packages,indent=2)+'\n')
# A source overlay plus a tracked-file patch reconstructs this custom build.
source=release/'source';source.mkdir(exist_ok=True)
patch=subprocess.check_output(['git','diff','--binary','HEAD'],cwd=root)
(source/'integration.patch').write_bytes(patch)
newfiles=['tstore_assets.py','tstore_tls_memory.py','TSTORE-NATIVE.md','github-probe.json','src/modules/bjs_interpreter/tstore_app.cpp',
          'src/modules/bjs_interpreter/tstore_tls_memory.h','src/modules/bjs_interpreter/tstore_tls_memory.cpp',
          'src/modules/bjs_interpreter/tstore_core.h','src/modules/bjs_interpreter/tstore_json.h','src/modules/bjs_interpreter/tstore_native.cpp',
          'app/T-Store-Large.js']
newfiles.extend(str(p.relative_to(root)) for p in (root/'tools/tstore').iterdir()
                if p.suffix in ('.py','.cmd','.cpp','.cjs','.js'))
for name in newfiles:
    target=source/'overlay'/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(root/name,target)
(source/'README.md').write_text('''# Corresponding source changes

Clone https://github.com/BruceDevices/firmware at commit
`2b6ba4d490bfcf94ce2574c6154537dbd5838c3d` (tag `1.17`) with its submodules.
Apply `integration.patch` from that checkout, then copy `overlay/` into it.
The upstream AGPL-3.0 license is included in the release root.
The full store UI source is `overlay/app/T-Store-Large.js`; no regeneration is needed.
See the release README for the isolated build setup, external tool locations,
normal driver validation, tests and hardware limitations.
Build dependencies and actual versions are recorded in `dependencies.json`.
''')
hashes=[]
for path in sorted(release.rglob('*')):
    if path.is_file() and path.name!='SHA256SUMS.txt':
        hashes.append(hashlib.sha256(path.read_bytes()).hexdigest()+'  '+path.relative_to(release).as_posix())
(release/'SHA256SUMS.txt').write_text('\n'.join(hashes)+'\n')
print(json.dumps(manifest,indent=2))
