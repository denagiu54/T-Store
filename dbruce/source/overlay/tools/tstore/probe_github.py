"""Read-only desktop interoperability probe, not an ESP32 hardware test."""
import hashlib
import json
import urllib.request
from pathlib import Path
repo='BruceDevices/firmware'
commit='2b6ba4d490bfcf94ce2574c6154537dbd5838c3d'
def get(url, headers=None):
    req=urllib.request.Request(url,headers={'User-Agent':'T-Store-Bruce/1','Accept':'application/vnd.github+json','Accept-Encoding':'identity',**(headers or {})})
    with urllib.request.urlopen(req,timeout=20) as response:
        value=response.read(1024*1024+1)
        if len(value)>1024*1024: raise RuntimeError('Probe response too large')
        return response.status,dict(response.headers),value
_,_,body=get('https://api.github.com/repos/'+repo+'/git/trees/'+commit)
listing=json.loads(body)
assert not listing.get('truncated')
node=next(n for n in listing['tree'] if n['path']=='LICENSE' and n['type']=='blob')
url='https://raw.githubusercontent.com/'+repo+'/'+commit+'/LICENSE'
status,_,payload=get(url)
assert status==200 and len(payload)==node['size']
assert hashlib.sha1(b'blob '+str(len(payload)).encode()+b'\0'+payload).hexdigest()==node['sha']
status,headers,part=get(url,{'Range':'bytes=10-'})
if status==206:
    assert part==payload[10:]
    assert headers.get('Content-Range')=='bytes 10-'+str(len(payload)-1)+'/'+str(len(payload))
else:
    assert status==200 and part==payload # Native code must restart, never append this response.
result={'test':'Desktop public GitHub interoperability; system CA verification enabled',
        'repo':repo,'commit':commit,'file':node['path'],'bytes':len(payload),'gitBlobSha':node['sha'],
        'sha256':hashlib.sha256(payload).hexdigest(),'rangeStatus':status,
        'requestHeaders':'Native User-Agent/Accept profile; identity encoding',
        'esp32HardwareTest':False}
out=Path(__file__).resolve().parents[2]/'github-probe.json'
out.write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result))
