"""qDbruce desktop companion — Qt 6 / Windows, Python 3.10+."""
import hashlib
import json
import queue
import struct
import sys
import threading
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
VERSION = '0.1.0'

def color565(value):
    return QColor(((value >> 11) & 31) * 255 // 31, ((value >> 5) & 63) * 255 // 63, (value & 31) * 255 // 31)

class SerialWorker(QThread):
    message = Signal(str)
    information = Signal(str)
    drawings = Signal(object)
    connected = Signal(bool)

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
        connection, streaming = None, False
        try:
            connection = serial.Serial(port=None, baudrate=115200, timeout=.08, write_timeout=2)
            connection.dtr = False; connection.rts = False
            connection.port = self.port; connection.open()
            decoder = StreamDecoder(); info_buffer = None
            self.connected.emit(True)
            self.commands.put('info')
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
            self.message.emit('USB connection: ' + str(error))
        finally:
            if connection and connection.is_open:
                try:
                    if streaming:
                        connection.write(b'display stop\n'); connection.flush()
                except (OSError, serial.SerialException):
                    pass
                connection.close()
            self.connected.emit(False)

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
        super().__init__(); self.worker = None; self.job = None; self.web = None; self.folder = '/'
        self.accent = '#ef7ed9'; self.setWindowTitle('qDbruce'); self.resize(990, 650); self.setMinimumSize(870, 600)
        self.setWindowIcon(QIcon(str(ROOT/'assets'/'icon.svg')))
        outer = QWidget(); self.setCentralWidget(outer); layout = QVBoxLayout(outer)
        top = QHBoxLayout(); title = QLabel('qDbruce'); title.setObjectName('brand'); top.addWidget(title)
        top.addStretch(); top.addWidget(QLabel('Dbruce desktop companion  '+VERSION)); layout.addLayout(top)
        panel = GridPanel(); panel.setObjectName('panel'); panel_layout = QHBoxLayout(panel); layout.addWidget(panel, 1)
        self.tabs = QTabWidget(); self.tabs.setMaximumWidth(360); self.tabs.setMinimumWidth(300); panel_layout.addWidget(self.tabs)
        info, il = self.page('Device')
        il.addWidget(self.label('DEVICE INFORMATION', 'section'))
        self.info = QLabel('Not connected\n\nChoose your T-Embed USB port.\nNo ports are opened automatically.'); self.info.setWordWrap(True); self.info.setTextFormat(Qt.TextFormat.PlainText); il.addWidget(self.info)
        self.ports = QComboBox(); il.addWidget(self.ports)
        il.addWidget(self.button('Refresh USB ports', self.refresh_ports))
        self.connect_button = self.button('Connect USB', self.connect_usb); il.addWidget(self.connect_button)
        self.refresh_button = self.button('Refresh device information', lambda: self.command('info')); il.addWidget(self.refresh_button)
        il.addStretch()
        il.addWidget(self.button('Open web flasher', lambda: QDesktopServices.openUrl(QUrl(SITE+'#flash'))))
        il.addWidget(self.label('Firmware installation uses the existing verified-slot web flasher. qDbruce does not change partitions.', 'hint'))
        controls, cl = self.page('Controls')
        cl.addWidget(self.label('DISPLAY & NAVIGATION', 'section'))
        self.start_button = self.button('Start display', self.start_display); cl.addWidget(self.start_button)
        self.stop_button = self.button('Stop display', self.stop_display); cl.addWidget(self.stop_button)
        cl.addWidget(self.button('Save screenshot…', self.save_screen))
        for text, cmd in [('Previous  ←', 'prev'), ('Next  →', 'next'), ('Select  ↵', 'select'), ('Back  Esc', 'esc'), ('Up  ↑', 'up'), ('Down  ↓', 'down')]:
            cl.addWidget(self.button(text, lambda _=False, c=cmd: self.command('nav '+c)))
        cl.addWidget(self.label('Display streaming starts only when requested. This is a reconstruction of Bruce drawing commands, not a pixel-perfect framebuffer.', 'hint')); cl.addStretch()
        files, fl = self.page('Files')
        fl.addWidget(self.label('SD CARD · WEBUI CONNECTION', 'section'))
        self.host = QLineEdit(); self.host.setPlaceholderText('http://device-ip'); fl.addWidget(self.host)
        self.user = QLineEdit(); self.user.setPlaceholderText('WebUI username'); fl.addWidget(self.user)
        self.password = QLineEdit(); self.password.setPlaceholderText('WebUI password'); self.password.setEchoMode(QLineEdit.EchoMode.Password); fl.addWidget(self.password)
        fl.addWidget(self.label('Start WebUI on the T-Embed first. HTTP sends credentials over your local connection. Credentials are kept in memory only.', 'hint'))
        self.login_button = self.button('Connect WebUI', self.login); fl.addWidget(self.login_button)
        self.path = QLineEdit('/'); fl.addWidget(self.path)
        bar = QHBoxLayout(); bar.addWidget(self.button('Up', self.up_folder)); bar.addWidget(self.button('Refresh', self.list_folder)); fl.addLayout(bar)
        self.tree = QTreeWidget(); self.tree.setHeaderLabels(['Name', 'Size']); self.tree.setRootIsDecorated(False); self.tree.itemDoubleClicked.connect(self.open_item); fl.addWidget(self.tree,1)
        bar = QHBoxLayout(); bar.addWidget(self.button('Upload…',self.upload)); bar.addWidget(self.button('Download…',self.download)); fl.addLayout(bar)
        fl.addWidget(self.button('New folder…', self.mkdir))
        fl.addWidget(self.label('Uploads receive a unique qd- prefix, preserve existing files, and are read back for SHA-256 verification. Close other WebUI sessions during uploads.', 'hint'))
        self.right_container = QWidget()
        right = QVBoxLayout(self.right_container); panel_layout.addWidget(self.right_container,1)
        name = self.label('Dbruce', 'device-name'); name.setAlignment(Qt.AlignmentFlag.AlignCenter); right.addWidget(name)
        self.device = DeviceView(); right.addWidget(self.device,1)
        self.connection_status = QLabel('USB disconnected'); self.connection_status.setAlignment(Qt.AlignmentFlag.AlignCenter); right.addWidget(self.connection_status)
        main_action = self.button('DOWNLOADS & WEB FLASHER', lambda: QDesktopServices.openUrl(QUrl(SITE))); main_action.setObjectName('main-action'); right.addWidget(main_action)
        row = QHBoxLayout()
        row.addWidget(self.button('Verify local BIN…', self.inspect_bin))
        row.addWidget(self.button('GitHub', lambda: QDesktopServices.openUrl(QUrl('https://github.com/denagiu54/T-Store/tree/main/qdbruce'))))
        right.addLayout(row)
        self.progress = QProgressBar(); self.progress.setRange(0,100); layout.addWidget(self.progress)
        footer = QHBoxLayout(); self.logs_button=self.button('LOGS',self.toggle_logs); footer.addWidget(self.logs_button)
        self.status = QLabel('Ready · no device accessed'); footer.addWidget(self.status,1)
        self.cancel_button=self.button('Cancel transfer',self.cancel_job); self.cancel_button.setEnabled(False); footer.addWidget(self.cancel_button)
        footer.addWidget(self.button('THEME',self.theme)); layout.addLayout(footer)
        self.log = QPlainTextEdit(); self.log.setReadOnly(True); self.log.setMaximumBlockCount(1200); self.log.setMaximumHeight(180); self.log.hide(); layout.addWidget(self.log)
        self.tabs.currentChanged.connect(self.switch_tab)
        self.refresh_ports(); self.apply_theme(); self.usb_state(False)

    def switch_tab(self,index):
        self.right_container.setVisible(index != 2)
        self.tabs.setMaximumWidth(16777215 if index == 2 else 360)

    def label(self,text,name):
        w=QLabel(text); w.setObjectName(name); w.setWordWrap(True); return w

    def button(self,text,callback):
        w=QPushButton(text); w.clicked.connect(callback); return w

    def page(self,name):
        w=QWidget(); lay=QVBoxLayout(w); lay.setSpacing(9); self.tabs.addTab(w,name); return w,lay

    def apply_theme(self):
        self.setStyleSheet('''QWidget{background:#100d12;color:#e9dfeb;font-family:Segoe UI;font-size:12px}
QMainWindow{border:1px solid ACCENT} QLabel#brand{font:700 26px Consolas;color:ACCENT} QLabel#device-name{font:700 38px Consolas;color:ACCENT}
QLabel#section{font:700 12px Consolas;color:ACCENT} QLabel#hint{color:#aa9aaf;font-size:11px}
QPushButton{padding:9px;border:1px solid #6b4266;border-radius:4px;background:#1f1421} QPushButton:hover{background:#39223b;border-color:ACCENT}
QPushButton:disabled{color:#6e6271;border-color:#39303c} QPushButton#main-action{background:ACCENT;color:#140e16;font:700 15px Consolas;padding:18px}
QLineEdit,QComboBox,QTreeWidget,QPlainTextEdit{border:1px solid #533450;background:#0b080d;padding:6px;selection-background-color:#704067}
QTabWidget::pane{border:1px solid #6b4266} QTabBar::tab{padding:10px 17px;border:1px solid #533450;background:#1a111c} QTabBar::tab:selected{color:ACCENT;border-bottom:2px solid ACCENT}
QProgressBar{border:1px solid #3b283e;height:6px;text-align:center} QProgressBar::chunk{background:ACCENT}
QHeaderView::section{background:#261829;color:#e9dfeb;padding:5px;border:0}'''.replace('ACCENT',self.accent))

    def theme(self):
        name,ok=QInputDialog.getItem(self,'Theme','Accent',['Dbruce magenta','qT-Embed amber','Ice blue'],0,False)
        if ok: self.accent={'Dbruce magenta':'#ef7ed9','qT-Embed amber':'#ff9b43','Ice blue':'#94dfff'}[name]; self.apply_theme()

    def toggle_logs(self):
        self.log.setVisible(not self.log.isVisible())

    def message(self,text):
        self.log.appendPlainText(str(text))

    def refresh_ports(self):
        old=self.ports.currentData(); self.ports.clear()
        for p in list_ports.comports(): self.ports.addItem(f'{p.device} · {p.description}',p.device)
        if old is not None:
            i=self.ports.findData(old)
            if i>=0: self.ports.setCurrentIndex(i)

    def usb_state(self,connected):
        self.connect_button.setText('Disconnect USB' if connected else 'Connect USB')
        self.connection_status.setText('USB connected · '+str(self.ports.currentData()) if connected else 'USB disconnected')
        self.start_button.setEnabled(connected); self.stop_button.setEnabled(connected); self.refresh_button.setEnabled(connected)
        self.ports.setEnabled(not connected)
        if not connected: self.device.reset()

    def connect_usb(self):
        if self.worker and self.worker.isRunning(): self.worker.stop.set(); return
        port=self.ports.currentData()
        if not port: self.error('No serial port selected'); return
        self.worker=SerialWorker(port); self.worker.message.connect(self.message); self.worker.information.connect(self.info.setText); self.worker.drawings.connect(self.device.apply); self.worker.connected.connect(self.usb_state); self.worker.start()

    def command(self,cmd):
        if not self.worker or not self.worker.isRunning(): self.error('Connect USB first'); return
        self.worker.command(cmd)

    def start_display(self):
        self.device.reset(); self.command('display start')
        self.message('Display enabled. Navigate once to repaint the device menu. Image assets and fonts may differ.')

    def stop_display(self):
        self.command('display stop')

    def save_screen(self):
        if not self.device.live: self.error('No live drawing received yet'); return
        name,_=QFileDialog.getSaveFileName(self,'Save screenshot','Dbruce-screen.png','PNG (*.png)')
        if name and not self.device.image.save(name): self.error('Could not save screenshot')

    def error(self,text):
        self.message(text); self.status.setText(str(text)[:130]); QMessageBox.warning(self,'qDbruce',str(text))

    def run_job(self,work,done):
        if self.job and self.job.isRunning(): self.error('Wait for the current operation or cancel it'); return
        self.job=Job(work); self.cancel_button.setEnabled(True); self.login_button.setEnabled(False); self.progress.setValue(0); self.status.setText('Working…')
        self.job.progress.connect(lambda a,b:self.progress.setValue(int(a*100/b) if b else 0))
        self.job.result.connect(done); self.job.error.connect(self.error)
        self.job.finished.connect(self.job_finished); self.job.start()

    def job_finished(self):
        self.cancel_button.setEnabled(False); self.login_button.setEnabled(True)
        if self.status.text()=='Working…': self.status.setText('Complete')

    def cancel_job(self):
        if self.job: self.job.stop.set(); self.status.setText('Cancelling… waiting for current network read')

    def login(self):
        if self.job and self.job.isRunning(): return
        try: client=WebClient(self.host.text().strip())
        except ValueError as e: self.error(str(e)); return
        username,password=self.user.text(),self.password.text(); self.password.clear()
        def finish(rows): self.web=client; self.folder='/'; self.path.setText('/'); self.show_rows(rows); self.status.setText('WebUI connected · SD card')
        self.run_job(lambda *_:client.login(username,password),finish)

    def show_rows(self,rows):
        self.tree.clear()
        for name,isdir,size in rows:
            item=QTreeWidgetItem([('▸ ' if isdir else '')+name,'Folder' if isdir else size]); item.setData(0,Qt.ItemDataRole.UserRole,(name,isdir)); self.tree.addTopLevelItem(item)
        self.tree.resizeColumnToContents(0)

    def list_folder(self):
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
        event.accept()

def main():
    app=QApplication(sys.argv); app.setApplicationName('qDbruce'); app.setOrganizationName('denagiu54')
    window=Window(); window.show()
    if '--smoke-test' in sys.argv:
        QTimer.singleShot(700,lambda: (window.grab().save(str(ROOT/'smoke-test.png')),window.close()))
    return app.exec()

if __name__=='__main__':
    sys.exit(main())
