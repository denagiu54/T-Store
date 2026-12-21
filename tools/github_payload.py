"""Read reviewed release files for the GitHub connector, without credentials."""
from pathlib import Path
import argparse,base64,hashlib,json,subprocess
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser();parser.add_argument('--index',action='store_true');parser.add_argument('--text',action='store_true');parser.add_argument('--file');parser.add_argument('--part',type=int,default=0)
args=parser.parse_args();CHUNK=196608
def blob(data):return hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
paths=subprocess.check_output(['git','ls-files','-m','-o','--exclude-standard','-z'],cwd=root).decode().split('\0')
paths=sorted(set(path for path in paths if path))
if args.file:
    p=(root/args.file).resolve()
    if not p.is_relative_to(root) or args.file not in paths or args.part<0:raise SystemExit('Invalid payload path')
    with p.open('rb') as file:file.seek(args.part*CHUNK);data=file.read(CHUNK)
    print(base64.b64encode(data).decode())
elif args.index:
    print(json.dumps([{'path':name,'bytes':(p:=root/name).stat().st_size,'sha':blob(p.read_bytes()),'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'parts':(p.stat().st_size+CHUNK-1)//CHUNK}
        for name in paths if (root/name).suffix in ('.bin','.zip')]))
elif args.text:
    print(json.dumps([{'path':name,'mode':'100644','type':'blob','content':(root/name).read_bytes().decode('utf-8')} for name in paths if (root/name).suffix not in ('.bin','.zip')]))
