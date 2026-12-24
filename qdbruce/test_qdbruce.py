import hashlib
import json
import os
import struct
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from protocol import StreamDecoder, decode_frame, parse_listing, remote_path
from webclient import WebClient, Cancelled

def packet(op, *words, tail=b''):
    raw=struct.pack('>'+'H'*len(words),*words)+tail
    return bytes([0xaa,3+len(raw),op])+raw

class ProtocolTests(unittest.TestCase):
    def test_fragmented_binary_and_console(self):
        raw=packet(2,0,0,320,170,0xf81f)
        parser=StreamDecoder(); frames=[]; logs=b''
        for byte in b'Bruce v1.17\r\n'+raw+b'# ':
            f,t=parser.feed(bytes([byte])); frames+=f; logs+=t
        self.assertEqual(frames[0].values['w'],320)
        self.assertEqual(logs,b'Bruce v1.17\r\n# ')

    def test_signed_coordinate_and_utf8(self):
        self.assertEqual(decode_frame(packet(19,65535,0,0)).values['x'],-1)
        self.assertEqual(decode_frame(packet(16,0,0,1,0xffff,0,tail='é'.encode())).values['txt'],'é')

    def test_bad_lengths_and_dimensions(self):
        for raw in [b'\xaa\x03\x02',packet(99,1000,170,tail=b'\0'),b'\xaa\x00\x00']:
            with self.assertRaises(ValueError): decode_frame(raw)
        parser=StreamDecoder(); frames,text=parser.feed(packet(2,1)+packet(0,0))
        self.assertEqual(len(frames),1); self.assertIn(b'Malformed',text)

    def test_size_cap(self):
        with self.assertRaises(ValueError): StreamDecoder().feed(b'x'*(1024*1024+1))

    def test_paths_and_listing(self):
        for path in ['/../test','/a/./b','/x\nnav select','/a\\b','/a:b','relative','/'+('é'*121)]:
            with self.assertRaises(ValueError): remote_path(path)
        self.assertEqual(remote_path('//a///b/'),'/a/b')
        self.assertEqual(parse_listing('pa:/:0\nFi:z.bin:1 MB\nFo:a:0\n')[0],('a',True,'0'))
        with self.assertRaises(ValueError): parse_listing('Fi:../file:1 B')

class DeviceMock(BaseHTTPRequestHandler):
    files={'/sample.bin':bytes(range(256))*300}
    uploads=0
    free='20.00 MB'
    corrupt=False
    def log_message(self,*args): pass
    def send(self,data,code=200,headers=None):
        if isinstance(data,str): data=data.encode()
        self.send_response(code)
        for k,v in (headers or {}).items(): self.send_header(k,v)
        self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)
    def authorized(self): return 'BRUCESESSION=test' in self.headers.get('Cookie','')
    def do_GET(self):
        from urllib.parse import urlsplit,parse_qs
        u=urlsplit(self.path); q={k:v[0] for k,v in parse_qs(u.query).items()}
        if u.path=='/': return self.send('WebUI')
        if not self.authorized(): return self.send('Unauthorized',401)
        if u.path=='/listfiles': return self.send('pa:/:0\n'+''.join('Fi:'+n[1:]+':1 B\n' for n in self.files))
        if u.path=='/systeminfo': return self.send(json.dumps({'SD':{'free':self.free}}))
        if u.path=='/file':
            name=q.get('name')
            if q.get('action')=='create': return self.send('Created new folder: '+name)
            if name not in self.files: return self.send('Not found',404)
            return self.send(self.files[name])
        if u.path=='/logout': return self.send('Bye')
        self.send('Not found',404)
    def do_POST(self):
        from urllib.parse import parse_qs
        data=self.rfile.read(int(self.headers['Content-Length']))
        if self.path=='/login':
            valid=parse_qs(data.decode()).get('password')==['test']
            return self.send('',302,{'Location':'/','Set-Cookie':'BRUCESESSION=test; Path=/'} if valid else {'Location':'/'})
        if not self.authorized(): return self.send('Unauthorized',401)
        if self.path=='/upload':
            import re
            boundary=self.headers['Content-Type'].split('boundary=')[1].encode()
            head,body=data.split(b'\r\n\r\n',1)
            name=re.search(b'filename="([^"]+)"',head)[1].decode()
            content=body[:-len(boundary)-8]
            if self.corrupt: content+=b'bad'
            self.files['/'+name]=content; type(self).uploads+=1
            return self.send('File upload completed')
        self.send('Not found',404)

class TransferTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server=ThreadingHTTPServer(('127.0.0.1',0),DeviceMock)
        cls.thread=threading.Thread(target=cls.server.serve_forever,daemon=True); cls.thread.start()
    @classmethod
    def tearDownClass(cls): cls.server.shutdown(); cls.server.server_close(); cls.thread.join()
    def setUp(self):
        self.client=WebClient('http://127.0.0.1:'+str(self.server.server_port))
        self.client.login('test','test'); self.stop=threading.Event()
    def test_auth_failure_and_bad_origin(self):
        with self.assertRaises(ValueError): WebClient('http://u:p@localhost')
        with self.assertRaises(ValueError): WebClient('http://localhost/evil')
        with self.assertRaises(ValueError): WebClient(self.client.base).login('test','wrong')
    def test_binary_download_and_no_clobber(self):
        with tempfile.TemporaryDirectory() as d:
            target=Path(d)/'data.bin'; self.client.download('/sample.bin',target,self.stop)
            self.assertEqual(target.read_bytes(),DeviceMock.files['/sample.bin'])
            with self.assertRaises(ValueError): self.client.download('/sample.bin',target,self.stop)
            self.assertEqual(len(list(Path(d).iterdir())),1)
    def test_cancel_removes_local_partial(self):
        with tempfile.TemporaryDirectory() as d:
            self.stop.set()
            with self.assertRaises(Cancelled): self.client.download('/sample.bin',Path(d)/'x',self.stop)
            self.assertEqual(list(Path(d).iterdir()),[])
    def test_upload_binary_readback_and_unique_names(self):
        with tempfile.TemporaryDirectory() as d:
            source=Path(d)/'test.bin'; source.write_bytes(bytes(range(256))*500)
            before=set(DeviceMock.files)
            result=self.client.upload(source,'/',self.stop)
            created=set(DeviceMock.files)-before
            self.assertEqual(len(created),1)
            self.assertEqual(DeviceMock.files[created.pop()],source.read_bytes())
            self.assertIn(hashlib.sha256(source.read_bytes()).hexdigest(),result)
    def test_corruption_detected(self):
        with tempfile.TemporaryDirectory() as d:
            source=Path(d)/'test'; source.write_bytes(b'123')
            DeviceMock.corrupt=True
            try:
                with self.assertRaises(ValueError): self.client.upload(source,'/',self.stop)
            finally: DeviceMock.corrupt=False
    def test_storage_check_prevents_post(self):
        with tempfile.TemporaryDirectory() as d:
            source=Path(d)/'test'; source.write_bytes(b'123'); DeviceMock.free='0 B'; before=DeviceMock.uploads
            try:
                with self.assertRaises(ValueError): self.client.upload(source,'/',self.stop)
                self.assertEqual(DeviceMock.uploads,before)
            finally: DeviceMock.free='20.00 MB'

    def test_internal_flash_remains_read_only(self):
        self.client.fs='LittleFS'
        before=DeviceMock.uploads
        with self.assertRaises(ValueError): self.client.upload('unused','/',self.stop)
        with self.assertRaises(ValueError): self.client.mkdir('/test')
        self.assertEqual(DeviceMock.uploads,before)

if __name__=='__main__': unittest.main()
