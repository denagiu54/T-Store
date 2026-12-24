"""Authenticated Bruce WebUI file access; credentials and cookies stay in memory."""
import hashlib
import json
import http.client
import http.cookiejar
import os
import secrets
import ssl
import tempfile
from decimal import Decimal
from pathlib import Path
from urllib.parse import urlencode, urlsplit
from urllib.request import build_opener, HTTPCookieProcessor, HTTPRedirectHandler, Request
from protocol import remote_path, parse_listing

class SameHostRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if urlsplit(req.full_url).netloc != urlsplit(newurl).netloc:
            raise ValueError('Device redirected to a different host')
        return super().redirect_request(req, fp, code, msg, headers, newurl)

class Cancelled(Exception):
    pass

class WebClient:
    def __init__(self, base):
        u = urlsplit(base)
        if u.scheme not in ('http', 'https') or not u.hostname or u.username or u.password or u.query or u.fragment or u.path not in ('', '/'):
            raise ValueError('Enter a device origin such as http://192.168.1.50')
        self.base = base.rstrip('/')
        self.fs = 'SD'
        self.cookies = http.cookiejar.CookieJar()
        self.opener = build_opener(HTTPCookieProcessor(self.cookies), SameHostRedirect())

    def open(self, path, params=None, post=None):
        if params:
            path += '?' + urlencode(params)
        data = urlencode(post).encode() if post is not None else None
        return self.opener.open(Request(self.base + path, data=data), timeout=12)

    def small(self, path, params=None, post=None):
        with self.open(path, params, post) as response:
            data = response.read(2 * 1024 * 1024 + 1)
            if len(data) > 2 * 1024 * 1024:
                raise ValueError('Device response exceeded 2 MiB')
            return data.decode('utf-8')

    def login(self, username, password):
        self.small('/login', post=dict(username=username, password=password))
        if not any(c.name == 'BRUCESESSION' and c.value != '0' for c in self.cookies):
            raise ValueError('WebUI sign-in failed')
        return self.list('/')

    def list(self, folder):
        if self.fs not in ('SD','LittleFS'):
            raise ValueError('Unsupported filesystem')
        return parse_listing(self.small('/listfiles', dict(fs=self.fs, folder=remote_path(folder))))

    def download(self, source, destination, stop, progress=lambda *_: None):
        source = remote_path(source)
        destination = Path(destination)
        if destination.exists():
            raise ValueError('Choose a new local filename; existing files are preserved')
        temp = None
        try:
            with self.open('/file', dict(fs=self.fs, name=source, action='download')) as response:
                total = int(response.headers.get('Content-Length', '0'))
                digest, count = hashlib.sha256(), 0
                with tempfile.NamedTemporaryFile(dir=destination.parent, prefix='.qdbruce-', delete=False) as out:
                    temp = Path(out.name)
                    while True:
                        if stop.is_set():
                            raise Cancelled('Download cancelled')
                        data = response.read(65536)
                        if not data:
                            break
                        out.write(data); digest.update(data); count += len(data)
                        progress(count, total)
                    out.flush(); os.fsync(out.fileno())
                if total and count != total:
                    raise ValueError('Incomplete device download')
                # Atomic no-clobber publication; never replace an existing user file.
                os.link(temp, destination)
                return f'Saved {count:,} bytes to {destination}\nSHA-256 {digest.hexdigest()}'
        finally:
            if temp is not None:
                temp.unlink(missing_ok=True)

    def upload(self, source, folder, stop, progress=lambda *_: None):
        if self.fs != 'SD':
            raise ValueError('Internal Flash is read-only in qDbruce')
        source, folder = Path(source), remote_path(folder)
        info = json.loads(self.small('/systeminfo'))
        free = info.get('SD', {}).get('free', '0 B').split()
        if len(free) != 2 or free[1] not in ('B', 'kB', 'MB', 'GB'):
            raise ValueError('Cannot verify available SD storage')
        unit = {'B':1, 'kB':1024, 'MB':1024**2, 'GB':1024**3}[free[1]]
        # WebUI rounds its figures to two decimals. Reserve that uncertainty.
        available = max(0, int((Decimal(free[0]) - (Decimal('.01') if unit > 1 else 0)) * unit) - 65536)
        if source.stat().st_size > available:
            raise ValueError('Not enough verified free SD space for this upload')
        # Bruce's WebUI has a shared upload-directory setting. A unique name avoids
        # clobbering user data; verify the selected path afterwards, fail on races.
        name = f'qd-{secrets.token_hex(6)}-{source.name}'
        target = remote_path(folder.rstrip('/') + '/' + name)
        rows = self.list(folder)
        if any(x[0].casefold() == name.casefold() for x in rows):
            raise ValueError('Upload name collision; retry')
        boundary = 'qdbruce' + secrets.token_hex(12)
        head = (f'--{boundary}\r\nContent-Disposition: form-data; name="file"; filename="{name}"\r\nContent-Type: application/octet-stream\r\n\r\n').encode()
        tail = f'\r\n--{boundary}--\r\n'.encode()
        u = urlsplit(self.base)
        cls = http.client.HTTPSConnection if u.scheme == 'https' else http.client.HTTPConnection
        conn = cls(u.hostname, u.port, timeout=12)
        size = source.stat().st_size
        req = Request(self.base + '/upload'); self.cookies.add_cookie_header(req)
        digest, sent = hashlib.sha256(), 0
        try:
            conn.putrequest('POST', '/upload')
            conn.putheader('Content-Type', 'multipart/form-data; boundary=' + boundary)
            conn.putheader('Content-Length', str(len(head) + size + len(tail)))
            conn.putheader('Cookie', req.get_header('Cookie', ''))
            conn.endheaders(); conn.send(head)
            with source.open('rb') as f:
                while True:
                    if stop.is_set():
                        raise Cancelled('Upload cancelled; a partial uniquely named file may remain')
                    chunk = f.read(65536)
                    if not chunk:
                        break
                    conn.send(chunk); digest.update(chunk); sent += len(chunk); progress(sent, size * 2)
            if sent != size:
                raise ValueError('Local file changed during upload')
            conn.send(tail)
            response = conn.getresponse()
            if response.status != 200:
                raise ValueError(f'Upload HTTP {response.status}')
            response.read(4096)
        finally:
            conn.close()
        check, count = hashlib.sha256(), 0
        with self.open('/file', dict(fs='SD', name=target, action='download')) as response:
            while True:
                if stop.is_set():
                    raise Cancelled('Verification cancelled; uploaded file remains')
                data = response.read(65536)
                if not data:
                    break
                count += len(data)
                if count > size:
                    raise ValueError('Uploaded file has unexpected size')
                check.update(data); progress(size + count, size * 2)
        if count != size or check.digest() != digest.digest():
            raise ValueError('Upload read-back verification failed; uniquely named file remains')
        return f'Uploaded and SHA-256 verified: {target}\n{count:,} bytes · {digest.hexdigest()}'

    def mkdir(self, folder):
        if self.fs != 'SD':
            raise ValueError('Internal Flash is read-only in qDbruce')
        text = self.small('/file', dict(fs='SD', name=remote_path(folder), action='create'))
        if not text.startswith('Created new folder:'):
            raise ValueError(text)
        return text

    def logout(self):
        try:
            self.small('/logout')
        finally:
            self.cookies.clear()
