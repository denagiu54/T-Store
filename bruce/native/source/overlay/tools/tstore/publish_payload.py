"""Read release data for an authorized GitHub upload; never stores credentials."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
root=Path(__file__).resolve().parents[2]
release=root.parent/'Bruce-TStore-Release'
image=release/'Bruce-1.17-TStore-native-app.bin'
parser=argparse.ArgumentParser()
parser.add_argument('--chunk',type=int)
parser.add_argument('--tree',action='store_true')
args=parser.parse_args()
CHUNK=49152 # A multiple of three, so base64 chunks concatenate without internal padding.
def gitsha(data):
    return hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
if args.chunk is not None:
    if args.chunk<0:raise SystemExit('Invalid chunk')
    with image.open('rb') as file:
        file.seek(args.chunk*CHUNK)
        print(base64.b64encode(file.read(CHUNK)).decode('ascii'))
elif args.tree:
    files=[]
    for path in sorted(release.rglob('*')):
        if path.is_file() and path.suffix!='.bin':
            data=path.read_bytes()
            files.append({'path':'bruce/native/'+path.relative_to(release).as_posix(),
                          'content':data.decode('utf-8'),'sha':gitsha(data)})
    path=root.parent/'Bruce-TStore/README.md';data=path.read_bytes()
    files.append({'path':'bruce/README.md','content':data.decode('utf-8'),'sha':gitsha(data)})
    print(json.dumps(files))
else:
    data=image.read_bytes()
    print(json.dumps({'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),
                      'gitBlobSha':gitsha(data),'chunks':(len(data)+CHUNK-1)//CHUNK}))
