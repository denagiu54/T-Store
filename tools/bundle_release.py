"""Collect authorized T-Store release files. Never touches a device or mounted SD."""
from pathlib import Path
import hashlib,json,shutil,subprocess,zipfile
repo=Path(__file__).resolve().parents[1]
base=repo.parent
flipper=base/'.rgb-build/Flipper'
bruce=base/'Bruce-TStore-Firmware'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def copy(source,target):
    target=repo/target;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,target)
def write(path,value):
    p=repo/path;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(value,encoding='utf-8',newline='\n')
# Keep the public add-on tree and integration patch up to date.
for folder in ('components/tstore','tools/tstore'):
    for source in (flipper/folder).rglob('*'):
        if source.is_file() and '__pycache__' not in source.parts:copy(source,source.relative_to(flipper))
copy(base/'RGB-Release/Firmware/Flipper-RGB-TStore.bin','firmware/Flipper-RGB-TStore.bin')
copy(base/'RGB-Release/Patches/TStore.patch','patches/TStore.patch')
fv=json.loads((base/'RGB-Release/TStore-build-verification.json').read_text())
fv['application']['path']='firmware/Flipper-RGB-TStore.bin';fv['source_patch']['path']='patches/TStore.patch'
write('docs/build-verification.json',json.dumps(fv,indent=2)+'\n')
copy(base/'RGB-Release/TStore/host-test-result.txt','docs/host-test-result.txt')
# Native Bruce remains explicitly diagnostic: do not bypass the installable-release size guard.
native=repo/'bruce/native';native.mkdir(parents=True,exist_ok=True)
image=next((bruce/'diagnostics').glob('Bruce-1.17-TStore-Owner-AllFiles-3a6e9e10ec8a-app.bin'))
assert sha(image)=='3a6e9e10ec8a5add4b47736eb7d654a37182bc9dbec752c9d1315db36d7d253a'
assert image.read_bytes().count((bruce/'app/T-Store-Large.js').read_bytes())==1
copy(image,'bruce/native/firmware/'+image.name)
bv=json.loads(image.with_suffix('.json').read_text());bv.update(upstream='https://github.com/BruceDevices/firmware',upstreamTag='1.17',upstreamCommit='2b6ba4d490bfcf94ce2574c6154537dbd5838c3d',radioDriverValidation='Normal radio driver validation retained; upstream bypass excluded',optimization='Original board -O2 and SDK -Os settings; no size-reduction override',deviceReport='User reported Wi-Fi/GitHub operation working on their device after PSRAM TLS fix; broader acceptance testing not performed')
write('bruce/native/verification.json',json.dumps(bv,indent=2)+'\n')
copy(bruce/'LICENSE','bruce/native/LICENSE')
copy(bruce/'TSTORE-NATIVE.md','bruce/native/BUILD.md')
copy(bruce/'app/T-Store-Large.js','bruce/native/T-Store-Large.js')
patch=subprocess.check_output(['git','diff','--binary','HEAD'],cwd=bruce)
(native/'source').mkdir(exist_ok=True);(native/'source/integration.patch').write_bytes(patch)
overlay=['tstore_assets.py','tstore_tls_memory.py','TSTORE-NATIVE.md','github-probe.json',
 'src/modules/bjs_interpreter/tstore_app.cpp','src/modules/bjs_interpreter/tstore_core.h',
 'src/modules/bjs_interpreter/tstore_json.h','src/modules/bjs_interpreter/tstore_native.cpp',
 'src/modules/bjs_interpreter/tstore_tls_memory.h','src/modules/bjs_interpreter/tstore_tls_memory.cpp','app/T-Store-Large.js']
overlay.extend(p.relative_to(bruce).as_posix() for p in (bruce/'tools/tstore').iterdir() if p.suffix in ('.py','.cmd','.cpp','.cjs','.js'))
for name in overlay:copy(bruce/name,'bruce/native/source/overlay/'+name)
packages=[]
for folder in (bruce/'p',bruce/'l/lilygo-t-embed-cc1101'):
    for path in sorted(folder.glob('*/.piopm')):
        value=json.loads(path.read_text());value.pop('storage',None)
        if str(value.get('spec',{}).get('uri','')).startswith('file://'):value['spec']['uri']='isolated-local-tool-install'
        packages.append({'directory':path.parent.name,'metadata':value})
write('bruce/native/dependencies.json',json.dumps(packages,indent=2)+'\n')
# Package the exact existing custom source, excluding build outputs, IDE metadata,
# and SD payloads. Runtime credentials are not included. Managed components are
# restored by ESP-IDF from dependencies.lock and idf_component.yml.
source=repo/'source';source.mkdir(exist_ok=True)
archive=source/'Other-Firmware-TStore-source.zip'
skip={'managed_components','__pycache__','.git','.idea','sdcard'}
members=[]
for p in sorted(flipper.rglob('*')):
    parts=p.relative_to(flipper).parts
    if p.is_file() and not skip.intersection(parts) and not any(part.startswith('build') for part in parts):members.append(p)
assert not any(p.suffix.lower() in ('.pem','.key','.pfx','.env') for p in members)
with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as output:
    for p in members:output.write(p,'Other-Firmware-TStore/'+p.relative_to(flipper).as_posix())
write('source/manifest.json',json.dumps({'archive':archive.name,'sha256':sha(archive),'bytes':archive.stat().st_size,'files':len(members),'excluded':['build outputs','IDE metadata','SD payloads','managed components (restore using the dependency lockfile)'],'idf':'5.4.1','target':'lilygo_t_embed_cc1101'},indent=2)+'\n')
releases=[{
 'id':'bruce','name':'Bruce 1.17 + T-Store','badge':'CUSTOM BRUCE / DIAGNOSTIC',
 'summary':'Native SD streaming, resumable copies, owner search and all repository file types. Includes the PSRAM TLS fix.',
 'url':'https://raw.githubusercontent.com/denagiu54/T-Store/main/bruce/native/firmware/'+image.name,
 'bytes':image.stat().st_size,'sha256':sha(image),'partitionBytes':0x470000,'remainingBytes':0x470000-image.stat().st_size,
 'note':'Does not fit the stock Bruce app partition. The web flasher allows only a verified existing OTA slot large enough for it. Never flash this into the stock slot.'},
 {'id':'other','name':'Other firmware + T-Store','badge':'CUSTOM RGB BUILD / ESP-IDF 5.4.1',
 'summary':'Native Apps-menu integration, GitHub owner search and all file types copied to SD. Catalogs remain available.',
 'url':'https://raw.githubusercontent.com/denagiu54/T-Store/main/firmware/Flipper-RGB-TStore.bin',
 'bytes':fv['application']['bytes'],'sha256':fv['application']['sha256'],'partitionBytes':fv['smallest_app_partition_bytes'],'remainingBytes':fv['remaining_partition_bytes'],
 'note':'Fits its configured dual-OTA build partition. This build has not been tested on the physical board; the web flasher checks the actual slot before allowing a write.'}]
write('docs/releases.json',json.dumps({'schema':1,'target':'LilyGO T-Embed CC1101 Plus / ESP32-S3 / 16 MB flash / 8 MB PSRAM','releases':releases},indent=2)+'\n')
hashes=[]
for folder in ('firmware','bruce/native','source'):
    for path in sorted((repo/folder).rglob('*')):
        if path.is_file() and path.name!='SHA256SUMS.txt':hashes.append(sha(path)+'  '+path.relative_to(repo).as_posix())
write('SHA256SUMS.txt','\n'.join(hashes)+'\n')
print(json.dumps({'otherFirmwareBytes':fv['application']['bytes'],'otherFirmwareRemaining':fv['remaining_partition_bytes'],'bruceBytes':image.stat().st_size,'sourceArchiveBytes':archive.stat().st_size,'sourceFiles':len(members)},indent=2))
