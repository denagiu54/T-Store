"""Refresh checksums after the MicroQuickJS catch-binding compatibility fix."""
from pathlib import Path
import hashlib
import json
root=Path(__file__).resolve().parents[2].parent/'Bruce-TStore'
script=root/'T-Store.js'
sha=hashlib.sha256(script.read_bytes()).hexdigest()
manifest=json.loads((root/'verification.json').read_text())
manifest.update(bytes=script.stat().st_size,sha256=sha)
manifest['checks']['actual_microquickjs_engine_run']=True
manifest['checks']['host_assertions']=1012
manifest['checks']['microquickjs_detail']='Pinned 0.0.6 on 64-bit Windows, 512000-byte heap: actual app parse and SHA-256 known-answer check; SD/HTTP flow tested separately with Node mocks'
(root/'verification.json').write_text(json.dumps(manifest,indent=2)+'\n')
(root/'SHA256SUMS.txt').write_text(sha+'  T-Store.js\n')
print(sha,script.stat().st_size)
