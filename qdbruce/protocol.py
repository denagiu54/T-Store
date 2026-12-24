"""Dbruce's existing TFT drawing stream. No device I/O in this module."""
import struct
from dataclasses import dataclass

FIELDS = {
    0: 'fg', 1: 'x y w h fg', 2: 'x y w h fg',
    3: 'x y w h r fg', 4: 'x y w h r fg', 5: 'x y r fg', 6: 'x y r fg',
    7: 'x y x2 y2 x3 y3 fg', 8: 'x y x2 y2 x3 y3 fg',
    9: 'x y rx ry fg', 10: 'x y rx ry fg', 11: 'x y x1 y1 fg',
    12: 'x y r ir startAngle endAngle fg bg', 13: 'x y bx by wd fg bg',
    14: 'x y size fg bg', 15: 'x y size fg bg', 16: 'x y size fg bg',
    17: 'x y size fg bg', 19: 'x y fg', 20: 'x y h fg', 21: 'x y w fg',
}

@dataclass(frozen=True)
class Drawing:
    op: int
    values: dict

def decode_frame(frame):
    if len(frame) < 3 or frame[0] != 0xAA or frame[1] != len(frame):
        raise ValueError('Invalid drawing packet')
    op = frame[2]
    if op == 99:
        if len(frame) != 8:
            raise ValueError('Invalid display dimensions')
        w, h = struct.unpack('>HH', frame[3:7])
        if not (1 <= w <= 640 and 1 <= h <= 640):
            raise ValueError('Display dimensions outside supported bounds')
        return Drawing(op, dict(w=w, h=h, rotation=frame[7]))
    if op == 18:
        return Drawing(op, {})  # A path is not a pixel payload; never invent image pixels.
    names = FIELDS.get(op)
    if names is None:
        return Drawing(op, {})
    names = names.split()
    n = 3 + 2 * len(names)
    if len(frame) < n or (op not in (14, 15, 16, 17) and len(frame) != n):
        raise ValueError('Truncated drawing fields')
    values = dict(zip(names, struct.unpack('>' + 'H' * len(names), frame[3:n])))
    for key in ('x', 'y', 'x1', 'y1', 'x2', 'y2', 'x3', 'y3', 'bx', 'by'):
        if values.get(key, 0) >= 32768:
            values[key] -= 65536
    if op in (14, 15, 16, 17):
        values['txt'] = frame[n:].decode('utf-8', errors='replace').rstrip('\0')
    return Drawing(op, values)

class StreamDecoder:
    def __init__(self):
        self.pending = bytearray()

    def feed(self, chunk):
        self.pending.extend(chunk)
        if len(self.pending) > 1024 * 1024:
            self.pending.clear()
            raise ValueError('Serial receive buffer exceeded 1 MiB')
        frames, text = [], bytearray()
        while self.pending:
            if self.pending[0] != 0xAA:
                next_header = self.pending.find(0xAA)
                end = len(self.pending) if next_header == -1 else next_header
                text.extend(self.pending[:end])
                del self.pending[:end]
                continue
            if len(self.pending) < 2:
                break
            size = self.pending[1]
            if size < 3:
                del self.pending[0]
                continue
            if len(self.pending) < size:
                break
            raw = bytes(self.pending[:size])
            del self.pending[:size]
            try:
                frames.append(decode_frame(raw))
            except ValueError:
                text.extend(b'\n[Malformed display packet skipped]\n')
        return frames, bytes(text)

def remote_path(value):
    if not isinstance(value, str) or not value.startswith('/') or len(value.encode('utf-8')) > 240:
        raise ValueError('Use an absolute SD path, at most 240 UTF-8 bytes')
    if any(ord(c) < 32 or c in '\\:"' for c in value) or any(x in ('.', '..') for x in value.split('/')):
        raise ValueError('Unsafe SD path')
    return '/' + '/'.join(filter(None, value.split('/')))

def parse_listing(text):
    rows = []
    for line in text.splitlines():
        if not line.startswith(('Fi:', 'Fo:')):
            continue
        kind, tail = line.split(':', 1)
        name, size = tail.rsplit(':', 1)
        if not name or '/' in name:
            raise ValueError('Invalid directory entry')
        remote_path('/' + name)
        rows.append((name, kind == 'Fo', size))
    return sorted(rows, key=lambda x: (not x[1], x[0].casefold()))
