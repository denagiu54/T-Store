"""qDbruce desktop companion — Qt 6 / Windows, Python 3.10+."""
import hashlib
import json
import queue
import struct
import sys
import threading
import time
from pathlib import Path
from urllib.request import urlopen

import serial
from serial.tools import list_ports
from PySide6.QtCore import Qt, QThread, Signal, QTimer, QRectF, QPointF, QUrl
from PySide6.QtGui import QColor, QPainter, QPen, QFont, QImage, QPolygonF, QDesktopServices, QIcon
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import (QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QLabel, QPushButton, QComboBox, QTabWidget, QPlainTextEdit, QLineEdit, QTreeWidget,
    QTreeWidgetItem, QFileDialog, QMessageBox, QProgressBar, QInputDialog, QCheckBox)

from protocol import StreamDecoder, remote_path
from webclient import WebClient, Cancelled

ROOT = Path(__file__).resolve().parent
SITE = 'https://denagiu54.github.io/T-Store/'
VERSION = '0.3.1'

def color565(value):
    return QColor(((value >> 11) & 31) * 255 // 31, ((value >> 5) & 63) * 255 // 63, (value & 31) * 255 // 31)

class SerialWorker(QThread):
    message = Signal(str)
    information = Signal(str)
    drawings = Signal(object)
    connected = Signal(bool)
    state = Signal(str)
    failed = Signal(str)

    def __init__(self, port):
        super().__init__(); self.port = port; self.stop = threading.Event(); self.commands = queue.Queue(64)

    def command(self, value):
        allowed = {'info', 'free', 'storage free sd', 'display start', 'display stop', 'display info',
                   'nav next', 'nav prev', 'nav select', 'nav esc', 'nav up', 'nav down'}
        if value not in allowed:
            raise ValueError('Unsupported companion command')
        try:
            self.commands.put_nowait(value)
        except queue.Full:
            self.message.emit('Navigation queue full; wait for the device')

    def run(self):
        connection, streaming, failure = None, False, None
        try:
            connection = serial.Serial(port=None, baudrate=115200, timeout=.08, write_timeout=2)
            connection.dtr = False; connection.rts = False
            connection.port = self.port; connection.open()
            decoder = StreamDecoder(); info_buffer = None
            self.state.emit('Checking Dbruce on '+self.port+'…')
            connection.write(b'info\n'); connection.flush()
            handshake=bytearray(); deadline=time.monotonic()+5
            while not self.stop.is_set() and time.monotonic()<deadline:
                chunk=connection.read(min(max(connection.in_waiting,1),4096))
                if chunk:handshake.extend(chunk)
                if len(handshake)>8192:raise ValueError('Device identification response exceeded 8 KiB')
                if b'Bruce v' in handshake and b'Device:' in handshake and b'# ' in handshake:break
            if self.stop.is_set():return
            identity=handshake.decode('utf-8',errors='replace')
            if 'Bruce v' not in identity or 'Device:' not in identity:
                raise ValueError('No Dbruce/Bruce reply on '+self.port+'. Boot Dbruce and close qT-Embed, serial monitors or other apps using this port.')
            self.connected.emit(True)
            self.information.emit(identity.strip());self.message.emit('Recognized firmware on '+self.port+'\n'+identity.strip())
            self.commands.put('display start')
            while not self.stop.is_set():
                try:
                    cmd = self.commands.get_nowait()
                except queue.Empty:
                    cmd = None
                if cmd:
                    if cmd == 'info': info_buffer = bytearray()
                    connection.write((cmd + '\n').encode()); connection.flush()
                    streaming = cmd == 'display start' or (streaming and cmd != 'display stop')
                    self.message.emit('→ ' + cmd)
                data = connection.read(min(max(connection.in_waiting, 1), 65536))
                if data:
                    frames, text = decoder.feed(data)
                    if frames:
                        self.drawings.emit(frames)
                    if text:
                        self.message.emit(text.decode('utf-8', errors='replace'))
                        if info_buffer is not None:
                            info_buffer.extend(text)
                            if b'# ' in info_buffer or len(info_buffer) >= 8192:
                                self.information.emit(info_buffer[:8192].decode('utf-8', errors='replace').strip())
                                info_buffer = None
        except Exception as error:
            failure='USB connection: '+str(error);self.message.emit(failure)
        finally:
            if connection and connection.is_open:
                try:
                    if streaming:
                        connection.write(b'display stop\n'); connection.flush()
                except (OSError, serial.SerialException):
                    pass
                connection.close()
            self.connected.emit(False)
            if failure:self.failed.emit(failure)

class Job(QThread):
    result = Signal(object)
    error = Signal(str)
    progress = Signal(object, object)

    def __init__(self, work):
        super().__init__(); self.work = work; self.stop = threading.Event()

    def run(self):
        try:
            self.result.emit(self.work(self.stop, self.progress.emit))
        except Cancelled as error:
            self.error.emit(str(error))
        except Exception as error:
            self.error.emit(str(error))
        finally:
            self.work = None

class DeviceView(QWidget):
    def __init__(self):
        super().__init__(); self.setMinimumSize(420, 230)
        self.shell = QSvgRenderer(str(ROOT / 'assets' / 'tembed-case.svg'))
        self.image = QImage(320, 170, QImage.Format.Format_RGB32); self.image.fill(Qt.GlobalColor.black)
        self.live = False; self.missing_images = 0

    def reset(self):
        self.image.fill(Qt.GlobalColor.black); self.live = False; self.missing_images = 0; self.update()

    def apply(self, frames):
        for drawing in frames:
            op, v = drawing.op, drawing.values
            if op == 99:
                if self.image.size().width() != v['w'] or self.image.height() != v['h']:
                    self.image = QImage(v['w'], v['h'], QImage.Format.Format_RGB32); self.image.fill(Qt.GlobalColor.black)
                continue
            if op == 18:
                self.missing_images += 1
                continue
            if not v:
                continue
            self.live = True
            p = QPainter(self.image)
            fg = color565(v.get('fg', 0)); p.setPen(QPen(fg, 1)); p.setBrush(Qt.BrushStyle.NoBrush)
            x, y = v.get('x', 0), v.get('y', 0)
            rect = QRectF(x, y, v.get('w', 0), v.get('h', 0))
            if op == 0:
                p.fillRect(self.image.rect(), fg)
            elif op in (1, 2):
                if op == 2: p.fillRect(rect, fg)
                else: p.drawRect(rect)
            elif op in (3, 4):
                if op == 4: p.setBrush(fg)
                p.drawRoundedRect(rect, v['r'], v['r'])
            elif op in (5, 6, 9, 10):
                if op in (6, 10): p.setBrush(fg)
                rx, ry = v.get('rx', v.get('r', 0)), v.get('ry', v.get('r', 0))
                p.drawEllipse(QPointF(x, y), rx, ry)
            elif op in (7, 8):
                if op == 8: p.setBrush(fg)
                p.drawPolygon(QPolygonF([QPointF(x, y), QPointF(v['x2'], v['y2']), QPointF(v['x3'], v['y3'])]))
            elif op == 11:
                p.drawLine(x, y, v['x1'], v['y1'])
            elif op == 12:
                radius = (v['r'] + v['ir']) / 2
                p.setPen(QPen(fg, max(1, v['r'] - v['ir'])))
                p.drawArc(QRectF(x-radius, y-radius, radius*2, radius*2), -(v['startAngle']+90)*16, -(v['endAngle']-v['startAngle'])*16)
            elif op == 13:
                p.setPen(QPen(fg, max(1, v['wd']))); p.drawLine(x, y, v['bx'], v['by'])
            elif op in (14, 15, 16, 17):
                size = max(1, min(v['size'], 16))
                font = QFont('Consolas'); font.setPixelSize(size * 8); p.setFont(font)
                text = v['txt'].replace('\n', '')
                width = p.fontMetrics().horizontalAdvance(text)
                left = x - (width // 2 if op == 14 else width if op == 15 else 0)
                if v['bg'] != v['fg']: p.fillRect(left, y, width, size*8+2, color565(v['bg']))
                p.drawText(left, y + p.fontMetrics().ascent(), text)
            elif op == 19:
                p.drawPoint(x, y)
            elif op == 20:
                p.drawLine(x, y, x, y + v['h'] - 1)
            elif op == 21:
                p.drawLine(x, y, x + v['w'] - 1, y)
            p.end()
        self.update()

    def paintEvent(self, event):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        width = min(self.width()-12, (self.height()-35)*600/290)
        target = QRectF((self.width()-width)/2, 0, width, width*290/600)
        self.shell.render(p, target)
        screen = QRectF(target.x()+width*61/600, target.y()+width*40/600, width*319/600, width*169/600)
        if self.live:
            p.drawImage(screen, self.image)
        else:
            p.fillRect(screen, Qt.GlobalColor.black); p.setPen(QColor('#ef7ed9'))
            p.setFont(QFont('Consolas', 10)); p.drawText(screen, Qt.AlignmentFlag.AlignCenter, 'qDbruce\n\nConnect USB, then Start display')
        p.setPen(QColor('#a59aa6')); p.setFont(QFont('Consolas', 9))
        p.drawText(QRectF(0, target.bottom()+6, self.width(), 25), Qt.AlignmentFlag.AlignCenter,
                   'Drawing stream · assets/fonts can differ' if self.live else 'LilyGO T-Embed CC1101 Plus')

class GridPanel(QWidget):
    def paintEvent(self, event):
        p = QPainter(self); p.fillRect(self.rect(), QColor('#100d12')); p.setPen(QColor('#211722'))
        for x in range(0, self.width(), 20): p.drawLine(x, 0, x, self.height())
        for y in range(0, self.height(), 20): p.drawLine(0, y, self.width(), y)

class Window(QMainWindow):
    def __init__(self):
        super().__init__()
        from reference_ui import build_window
        build_window(self)

    def switch_tab(self,index):
        self.reference_switch(index)

    def label(self,text,name):
        w=QLabel(text); w.setObjectName(name); w.setWordWrap(True); return w

    def button(self,text,callback):
        w=QPushButton(text); w.clicked.connect(callback); return w

    def page(self,name):
        w=QWidget(); lay=QVBoxLayout(w); lay.setSpacing(9); self.tabs.addTab(w,name); return w,lay

    def apply_theme(self):
        self.reference_apply_theme()

    def theme(self):
        self.reference_theme()

    def toggle_logs(self):
        self.reference_toggle_logs()

    def message(self,text):
        self.log.appendPlainText(str(text))

    def refresh_ports(self):
        self.reference_refresh()

    def usb_state(self,connected):
        self.reference_usb_state(connected)

    def connect_usb(self):
        if self.worker and self.worker.isRunning():
            self.auto_connect_paused=True;self.worker.stop.set();return
        try: port=self.reference_resolve()
        except ValueError as e: self.error(str(e)); return
        if not port: return
        self.worker=SerialWorker(port); self.worker.message.connect(self.message); self.worker.information.connect(self.reference_info); self.worker.drawings.connect(self.device.apply); self.worker.connected.connect(self.usb_state)
        self.worker.state.connect(self.status.setText);self.worker.failed.connect(self.connection_failed);self.worker.start()

    def connection_failed(self,text):
        self.status.setText(text);self.auto_retry_after=time.monotonic()+10

    def command(self,cmd):
        if not self.worker or not self.worker.isRunning(): self.error('Connect USB first'); return
        self.worker.command(cmd)

    def start_display(self):
        self.device.reset(); self.device.stream_waiting=True; self.command('display start')
        self.message('Display enabled. Navigate once to repaint the device menu. Image assets and fonts may differ.')

    def stop_display(self):
        self.device.stream_waiting=False; self.device.update()
        self.command('display stop')

    def save_screen(self):
        if not self.device.live: self.error('No live drawing received yet'); return
        name,_=QFileDialog.getSaveFileName(self,'Save screenshot','Dbruce-screen.png','PNG (*.png)')
        if name and not self.device.image.save(name): self.error('Could not save screenshot')

    def error(self,text):
        self.message(text); self.status.setText(str(text)[:130]); QMessageBox.warning(self,'qDbruce',str(text))

    def run_job(self,work,done):
        if self.job and self.job.isRunning(): self.error('Wait for the current operation or cancel it'); return
        self.files_page.setEnabled(False); self.tabs.setEnabled(False); self.auth.setEnabled(False)
        self.job=Job(work); self.cancel_button.show(); self.cancel_button.setEnabled(True); self.login_button.setEnabled(False); self.progress.setValue(0); self.status.setText('Working…')
        self.job.progress.connect(lambda a,b:self.progress.setValue(int(a*100/b) if b else 0))
        self.job.result.connect(done); self.job.error.connect(self.error)
        self.job.finished.connect(self.job_finished); self.job.start()

    def job_finished(self):
        self.cancel_button.setEnabled(False); self.login_button.setEnabled(True)
        self.reference_job_finished()
        if self.status.text().casefold()=='working…': self.status.setText('Complete')

    def cancel_job(self):
        if self.job: self.job.stop.set(); self.status.setText('Cancelling… waiting for current network read')

    def login(self):
        if self.job and self.job.isRunning(): return
        try:
            client=WebClient(self.host.text().strip())
            client.fs=getattr(self,'selected_fs','SD')
        except ValueError as e: self.error(str(e)); return
        username,password=self.user.text(),self.password.text(); self.password.clear()
        def finish(rows): self.web=client; self.folder='/'; self.path.setText('/'); self.show_rows(rows); self.status.setText('WebUI connected · SD card')
        self.run_job(lambda *_:client.login(username,password),finish)

    def show_rows(self,rows):
        self.reference_show_rows(rows)

    def _show_rows_backend(self,rows):
        self.tree.clear()
        for name,isdir,size in rows:
            item=QTreeWidgetItem([('▸ ' if isdir else '')+name,'Folder' if isdir else size]); item.setData(0,Qt.ItemDataRole.UserRole,(name,isdir)); self.tree.addTopLevelItem(item)
        self.tree.resizeColumnToContents(0)

    def list_folder(self):
        self.reference_list()

    def _list_folder_backend(self):
        if not self.web: self.error('Start the device WebUI and connect it first'); return
        try: folder=remote_path(self.path.text())
        except ValueError as e: self.error(str(e)); return
        def finish(rows): self.folder=folder; self.path.setText(folder); self.show_rows(rows)
        self.run_job(lambda *_:self.web.list(folder),finish)

    def up_folder(self):
        self.path.setText(self.folder.rsplit('/',1)[0] or '/'); self.list_folder()

    def open_item(self,item,column):
        name,isdir=item.data(0,Qt.ItemDataRole.UserRole)
        if isdir: self.path.setText(self.folder.rstrip('/')+'/'+name); self.list_folder()
        else: self.download()

    def selected_file(self):
        item=self.tree.currentItem()
        if item:
            name,isdir=item.data(0,Qt.ItemDataRole.UserRole)
            if not isdir: return self.folder.rstrip('/')+'/'+name,name
        raise ValueError('Select a file first')

    def completed_transfer(self,text):
        self.message(text); self.status.setText('Transfer complete'); self.progress.setValue(100); QMessageBox.information(self,'Transfer complete',text)

    def download(self):
        if not self.web: self.error('Connect WebUI first'); return
        try: source,name=self.selected_file()
        except ValueError as e: self.error(str(e)); return
        target,_=QFileDialog.getSaveFileName(self,'Save SD file as a new local file',name)
        if target: self.run_job(lambda stop,progress:self.web.download(source,target,stop,progress),self.completed_transfer)

    def upload(self):
        if not self.web: self.error('Connect WebUI first'); return
        source,_=QFileDialog.getOpenFileName(self,'Choose file to upload')
        if not source: return
        if QMessageBox.question(self,'Upload to SD?',f'Copy {Path(source).name} to {self.folder}?\n\nA unique qd- prefix preserves existing files. Close other WebUI sessions so they cannot change the upload folder. SHA-256 read-back follows the upload.')!=QMessageBox.StandardButton.Yes: return
        self.run_job(lambda stop,progress:self.web.upload(source,self.folder,stop,progress),self.completed_transfer)

    def mkdir(self):
        if not self.web: self.error('Connect WebUI first'); return
        name,ok=QInputDialog.getText(self,'New SD folder','Folder name')
        if ok and name:
            try:
                if '/' in name: raise ValueError('Enter one folder name')
                target=remote_path(self.folder.rstrip('/')+'/'+name)
            except ValueError as e: self.error(str(e)); return
            self.run_job(lambda *_:self.web.mkdir(target),self.completed_transfer)

    def inspect_bin(self):
        name,_=QFileDialog.getOpenFileName(self,'Verify local Dbruce BIN','','Firmware (*.bin)')
        if not name: return
        def work(stop,progress):
            f=Path(name); digest=hashlib.sha256(); size=f.stat().st_size
            with f.open('rb') as stream:
                header=stream.read(24)
                if len(header)!=24 or header[0]!=0xe9 or struct.unpack('<H',header[12:14])[0]!=9: raise ValueError('Not an ESP32-S3 application image')
                stream.seek(0); count=0
                while True:
                    if stop.is_set(): raise Cancelled('Verification cancelled')
                    data=stream.read(65536)
                    if not data: break
                    digest.update(data); count+=len(data); progress(count,size)
            with urlopen('https://raw.githubusercontent.com/denagiu54/T-Store/main/releases.json',timeout=15) as response:
                raw=response.read(262145)
                if len(raw)>262144: raise ValueError('Release manifest too large')
                manifest=json.loads(raw)
            items=manifest if isinstance(manifest,list) else manifest.get('releases',[])
            match=next((x for x in items if x.get('sha256')==digest.hexdigest() and x.get('bytes')==size),None)
            if not match: raise ValueError('BIN does not match a published build hash and byte count. Nothing was flashed.')
            return f'Published image verified: {match["name"]}\n{size:,} bytes\nSHA-256 {digest.hexdigest()}\n\nThis does not prove it fits your device. Use the web flasher to inspect the actual existing OTA slot.'
        self.run_job(work,self.completed_transfer)

    def closeEvent(self,event):
        if self.job and self.job.isRunning():
            self.job.stop.set(); self.status.setText('Cancelling transfer; close again after it stops'); event.ignore(); return
        if self.worker and self.worker.isRunning():
            self.worker.stop.set()
            if not self.worker.wait(3500): event.ignore(); return
        if hasattr(self,'auth'): self.auth.close()
        if hasattr(self,'controls_window'): self.controls_window.close()
        event.accept()

def main():
    app=QApplication(sys.argv); app.setApplicationName('qDbruce'); app.setOrganizationName('denagiu54')
    window=Window(); window.show()
    if '--smoke-test' in sys.argv:
        QTimer.singleShot(700,lambda: (window.grab().save(str(ROOT/'smoke-test.png')),window.close()))
    return app.exec()

if __name__=='__main__':
    sys.exit(main())
