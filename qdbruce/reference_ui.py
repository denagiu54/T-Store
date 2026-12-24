"""GPL-3.0-or-later. qT-Embed reference layout with Dbruce's own backend."""
from pathlib import Path
from PySide6.QtCore import Qt, QRectF, QSize, QTimer, QUrl
from PySide6.QtGui import (QColor,QPainter,QPen,QFont,QFontDatabase,QPixmap,QIcon,
                          QLinearGradient,QPainterPath,QShortcut,QKeySequence)
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import (QWidget,QLabel,QPushButton,QComboBox,QTabWidget,
    QVBoxLayout,QHBoxLayout,QLineEdit,QTreeWidget,QPlainTextEdit,QProgressBar,
    QDialog,QDialogButtonBox,QGraphicsScene,QGraphicsPixmapItem,QGraphicsColorizeEffect,
    QMenu,QMessageBox,QInputDialog,QCheckBox,QColorDialog)

BASE=Path(__file__).resolve().parent
ASSETS=BASE/'assets/reference'
ACCENT='#00d7a2'

def pixel_font(family='HaxrCorp 4089',size=32):
    f=QFont(family);f.setPixelSize(size);f.setStyleStrategy(QFont.StyleStrategy.NoAntialias);return f

def icon(name,color,size=30,height=None):
    path=ASSETS/(name+'.svg'); pix=QPixmap(size,height or size);pix.fill(Qt.GlobalColor.transparent)
    if path.exists():
        p=QPainter(pix);QSvgRenderer(str(path)).render(p)
        p.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceIn);p.fillRect(pix.rect(),QColor(color));p.end()
    return QIcon(pix)

def tint_image(color):
    import colorsys
    from PySide6.QtGui import QImage
    source=QImage(str(ASSETS/'flipper-custom.png')).convertToFormat(QImage.Format.Format_RGBA8888)
    data=bytearray(source.constBits());cache={};hue,saturation,lightness,_=QColor(color).getHslF()
    for i in range(0,len(data),4):
        key=bytes(data[i:i+3])
        result=cache.get(key)
        if result is None:
            _,l,s=colorsys.rgb_to_hls(*(v/255 for v in key))
            factor=1+min(0,lightness-.65)
            result=bytes(round(v*255*factor) for v in colorsys.hls_to_rgb(hue,l,s*saturation))
            cache[key]=result
        data[i:i+3]=result
    return QPixmap.fromImage(QImage(data,source.width(),source.height(),source.bytesPerLine(),QImage.Format.Format_RGBA8888).copy())

class ReferencePanel(QWidget):
    def __init__(self,parent):
        super().__init__(parent);self.accent=ACCENT;self.phase=0;self.animate=True
        self.timer=QTimer(self);self.timer.timeout.connect(self.advance);self.timer.start(50)
    def advance(self):
        if self.animate and self.window().isVisible() and not self.window().isMinimized():
            self.phase=(self.phase+5)%(self.height()+180);self.update()
    def paintEvent(self,event):
        p=QPainter(self);p.setRenderHint(QPainter.RenderHint.Antialiasing)
        path=QPainterPath();path.addRoundedRect(QRectF(1.5,1.5,self.width()-3,self.height()-3),9,9)
        hue,sat,_,_=QColor(self.accent).getHslF()
        p.setClipPath(path);gradient=QLinearGradient(0,0,0,self.height());gradient.setColorAt(0,QColor.fromHslF(max(0,hue),sat,.017));gradient.setColorAt(1,QColor.fromHslF(max(0,hue),sat,.048));p.fillPath(path,gradient)
        grid=QColor(self.accent);grid.setAlpha(38);p.setPen(QPen(grid,1.5))
        step=(self.width()-6)/30
        for i in range(1,45):
            pos=int(3+i*step);p.drawLine(pos,3,pos,self.height()-3);p.drawLine(3,pos,self.width()-3,pos)
        if self.animate:
            band=QLinearGradient(0,self.phase-180,0,self.phase)
            transparent=QColor(self.accent);transparent.setAlpha(0)
            glow=QColor(self.accent);glow.setAlpha(12)
            band.setColorAt(0,transparent);band.setColorAt(.82,glow);band.setColorAt(1,transparent)
            p.fillRect(QRectF(3,self.phase-180,self.width()-6,180),band)
        p.setClipping(False);p.setPen(QPen(QColor(self.accent),3));p.setBrush(Qt.BrushStyle.NoBrush);p.drawPath(path)

class StatusLabel(QLabel):
    def setText(self,text):
        self.setToolTip(text);super().setText(str(text).upper())

class PortCombo(QComboBox):
    def showPopup(self):
        if hasattr(self,'window_owner'):refresh_ports(self.window_owner)
        super().showPopup()

class HiddenToggle(QCheckBox):
    def paintEvent(self,event):
        p=QPainter(self);p.setRenderHint(QPainter.RenderHint.Antialiasing);p.setPen(Qt.PenStyle.NoPen)
        accent=self.palette().color(self.foregroundRole())
        p.setBrush(accent.darker(340));p.drawRoundedRect(QRectF(0,7,32,17),9,9)
        p.setBrush(accent if self.isChecked() else accent.darker(220));p.drawEllipse(QRectF(16 if self.isChecked() else 1,8,15,15))
        p.setPen(self.palette().color(self.foregroundRole()));p.setFont(pixel_font(size=22));p.drawText(38,23,self.text())

class DriveButton(QPushButton):
    def paintEvent(self,event):
        p=QPainter(self);p.fillRect(self.rect(),self.palette().color(self.foregroundRole()).darker(650) if self.underMouse() else QColor('black'))
        self.icon().paint(p,(self.width()-36)//2,0,36,36)
        p.setPen(self.palette().color(self.foregroundRole()));p.setFont(self.font())
        p.drawText(QRectF(0,40,self.width(),30),Qt.AlignmentFlag.AlignHCenter,self.text())

class InfoLabel(QLabel):
    def __init__(self,parent):
        super().__init__(parent);self.rows=[(k,'—') for k in ('FIRMWARE','BUILD DATE','SD CARD','DATABASES','HARDWARE','RADIO FW')]
    def paintEvent(self,event):
        p=QPainter(self);p.setClipRect(self.rect());p.setPen(self.palette().color(self.foregroundRole()))
        for i,(key,value) in enumerate(self.rows):
            line=QColor(self.palette().color(self.foregroundRole()));line.setAlpha(30);p.setPen(line);p.drawLine(4,30+i*27,self.width()-4,30+i*27)
            p.setPen(self.palette().color(self.foregroundRole()))
            p.setFont(pixel_font(size=32));p.drawText(124-p.fontMetrics().horizontalAdvance(key),24+i*27,key)
            p.setFont(pixel_font(size=26));p.drawText(140,24+i*27,p.fontMetrics().elidedText(value,Qt.TextElideMode.ElideRight,self.width()-143))

def build_window(w):
    from main import DeviceView
    class ReferenceDevice(DeviceView):
        def __init__(self,parent):
            super().__init__();self.setParent(parent);self.setMinimumSize(0,0);self.art=tint_image(ACCENT)
        def paintEvent(self,event):
            p=QPainter(self);height=self.width()*self.art.height()/self.art.width();target=QRectF(0,(self.height()-height)/2,self.width(),height);p.drawPixmap(target,self.art,QRectF(self.art.rect()))
            if self.live:
                # Coordinates from qT-Embed's DeviceWidget.qml (360x156).
                screen=QRectF(self.width()*61/360,self.height()*34/156,self.width()*164/360,self.height()*88/156)
                p.drawImage(screen,self.image)
            elif getattr(w,'usb_online',False):
                screen=QRectF(self.width()*61/360,self.height()*34/156,self.width()*164/360,self.height()*88/156)
                label='WAITING FOR REPAINT' if getattr(self,'stream_waiting',False) else 'DISPLAY STOPPED'
                p.fillRect(screen,QColor(w.accent).darker(650));p.setPen(QColor(w.accent));p.setFont(pixel_font(size=24));p.drawText(screen,Qt.AlignmentFlag.AlignCenter,'DBRUCE\n'+label)
        def mouseDoubleClickEvent(self,event):controls_dialog(w)

    for name in ('Born2bSportyV2.ttf','haxrcorp-4089.ttf','ProggySquare.ttf'):
        QFontDatabase.addApplicationFont(str(ASSETS/name))
    w.worker=None;w.job=None;w.web=None;w.folder='/';w.selected_fs='SD';w.storage_root=True;w.usb_online=False;w.accent=ACCENT
    w.auto_connect_paused=False;w.auto_retry_after=0;w.auto_candidates=()
    w.setWindowTitle('qDbruce');w.setWindowFlags(Qt.WindowType.Window|Qt.WindowType.FramelessWindowHint)
    w.setFixedSize(830,500);w.setFont(pixel_font());w.setWindowIcon(QIcon(str(BASE/'assets/icon.svg')))
    center=QWidget();center.setObjectName('root');w.setCentralWidget(center)
    panel=ReferencePanel(center);panel.setGeometry(10,30,804,394);w.reference_panel=panel
    author=QLabel('DENAGIU54',panel);author.setGeometry(712,5,80,18);author.setFont(pixel_font(size=18));author.setObjectName('author')
    from main import VERSION
    version=QLabel('qDbruce '+VERSION,panel);version.setGeometry(16,365,160,20);version.setFont(pixel_font(size=18));version.setObjectName('muted')
    credit=QLabel('INSPIRED BY qFlipper',panel);credit.setGeometry(530,365,256,20);credit.setAlignment(Qt.AlignmentFlag.AlignRight);credit.setFont(pixel_font(size=18));credit.setObjectName('muted');credit.setToolTip('Original idea: qFlipper by Flipper Devices. T-Embed layout/assets: qT-Embed contributors. See GitHub for credits and licences.')
    close=QPushButton('×',center);close.setObjectName('window-control');close.setGeometry(794,0,30,28);close.clicked.connect(w.close)
    minimize=QPushButton('−',center);minimize.setObjectName('window-control');minimize.setGeometry(760,0,30,28);minimize.clicked.connect(w.showMinimized)
    # Native system move keeps drag behaviour and multi-monitor placement correct.
    class DragRegion(QWidget):
        def mousePressEvent(self,event):
            if event.button()==Qt.MouseButton.LeftButton and w.windowHandle():w.windowHandle().startSystemMove()
    drag=DragRegion(center);drag.setGeometry(0,0,750,28);w.drag_region=drag

    def label(text,parent,x,y,width,height,font=32):
        item=QLabel(text,parent);item.setFont(pixel_font(size=font));item.setGeometry(x,y,width,height);return item
    def button(text,parent,x,y,width,height,callback,ico=None):
        item=QPushButton(text,parent);item.setFont(pixel_font());item.setGeometry(x,y,width,height);item.clicked.connect(callback)
        if ico:item.setProperty('referenceIcon',ico);item.setIcon(icon(ico,w.accent));item.setIconSize(QSize(24,24))
        return item
    w.com_label=label('COM PORT',panel,16,10,150,20,18)
    w.ports=PortCombo(panel);w.ports.window_owner=w;w.ports.setGeometry(16,28,150,42);w.ports.setFont(pixel_font(size=22))
    w.waiting_device=ReferenceDevice(panel);w.waiting_device.setGeometry(216,82,360,156)
    w.usb_plug=QLabel(panel);w.usb_plug.setGeometry(590,145,159,37)
    w.connect_button=button('CONNECT YOUR T-EMBED',panel,145,258,520,55,w.connect_usb);w.connect_button.setObjectName('connect-heading');w.connect_button.setFont(pixel_font('Born2bSportyV2',48))

    w.tabs=QTabWidget(panel);w.tabs.setGeometry(26,32,324,235);w.tabs.setFont(pixel_font());w.tabs.setIconSize(QSize(27,27))
    pages=[]
    for title,ico in [('DEVICE INFORMATION','info'),('ADVANCED CONTROLS','wrench'),('FILE MANAGER','file-symbolic')]:
        page=QWidget();index=w.tabs.addTab(page,icon(ico,w.accent),'');w.tabs.setTabToolTip(index,title);pages.append(page)
    w.info=InfoLabel(pages[0]);w.info.setGeometry(8,6,304,182)
    w.refresh_button=button('REFRESH',pages[0],8,185,304,30,lambda:w.command('info'));w.refresh_button.setFont(pixel_font(size=22))
    w.refresh_button.hide()
    adv=pages[1]
    label('FIRMWARE UPDATE CHANNEL',adv,16,8,280,18,18)
    channel=QComboBox(adv);channel.addItem('RELEASE');channel.setGeometry(16,34,282,42);channel.setFont(pixel_font())
    label('BACKUP & RESTORE',adv,16,85,270,18,18)
    for text,x,y in [('BACKUP',16,111),('RESTORE',159,111),('ERASE',16,155),('REINSTALL',159,155)]:
        b=button(text,adv,x,y,124,34,lambda:None,'backup-symbolic' if text=='BACKUP' else None);b.setEnabled(False);b.setToolTip('Dbruce does not expose a compatible '+text.lower()+' operation. Use the file manager and verified-slot web flasher.')
        if text=='ERASE':b.setObjectName('erase')
    label('APPLICATION UPDATE',adv,16,198,280,18,18)
    button('CHECK APP UPDATES',adv,16,223,282,42,lambda:__import__('PySide6.QtGui',fromlist=['QDesktopServices']).QDesktopServices.openUrl(QUrl('https://github.com/denagiu54/T-Store/actions/workflows/qdbruce-windows.yml')),'refresh-small')
    for child in adv.findChildren(QWidget,options=Qt.FindChildOption.FindDirectChildrenOnly):child.move(child.x(),child.y()+9)
    w.right_container=QWidget(panel);w.right_container.setGeometry(400,18,384,324)
    name=label('Dbruce',panel,462,18,170,54);name.setFont(pixel_font('Born2bSportyV2',48));w.header_name=name
    w.connection_status=label('CONNECTED',panel,598,22,176,40,18);w.connection_status.setWordWrap(True);w.connection_status.setObjectName('connected-status')
    w.device=ReferenceDevice(w.right_container);w.device.setGeometry(0,70,360,156);w.device.setToolTip('Double-click for display and navigation controls')
    w.update_button=button('UPDATE',w.right_container,76,250,230,48,lambda:__import__('PySide6.QtGui',fromlist=['QDesktopServices']).QDesktopServices.openUrl(QUrl('https://denagiu54.github.io/T-Store/#flash')));w.update_button.setObjectName('update');w.update_button.setFont(pixel_font('Born2bSportyV2',42));w.update_button.setToolTip('Open the existing verified-slot web flasher; no automatic flashing')
    w.display_link=button('DISPLAY / CONTROLS',w.right_container,76,302,230,24,lambda:controls_dialog(w));w.display_link.setFont(pixel_font(size=20));w.display_link.setObjectName('link')

    # File pane follows the same root-drive, address bar and full-width layout.
    files=pages[2];w.files_page=files;files.setObjectName('file-pane');files.setAttribute(Qt.WidgetAttribute.WA_StyledBackground,True)
    back=button('‹',files,8,5,30,30,lambda:files_up(w));back.setFont(pixel_font(size=32))
    button('›',files,46,5,30,30,lambda:w.list_folder()).setFont(pixel_font(size=32))
    w.path=QLineEdit('/',files);w.path.setGeometry(84,5,500,30);w.path.setFont(pixel_font(size=26));w.path.returnPressed.connect(w.list_folder)
    button('',files,592,5,30,30,w.list_folder,'refresh-small')
    w.hidden_files=HiddenToggle('Hidden files',files);w.hidden_files.setGeometry(630,5,112,30);w.hidden_files.setFont(pixel_font(size=22))
    w.hidden_files.toggled.connect(lambda _:w.list_folder())
    w.drive_internal=DriveButton('Internal Flash',files);w.drive_internal.setGeometry(0,54,124,90);w.drive_internal.setIcon(icon('location-internal',w.accent));w.drive_internal.clicked.connect(lambda:open_drive(w,'LittleFS'))
    w.drive_sd=DriveButton('SD Card',files);w.drive_sd.setGeometry(136,54,100,90);w.drive_sd.setIcon(icon('location-sdcard',w.accent));w.drive_sd.clicked.connect(lambda:open_drive(w,'SD'))
    for b in (w.drive_internal,w.drive_sd):b.setObjectName('drive');b.setIconSize(QSize(36,36));b.setFont(pixel_font(size=24))
    w.tree=QTreeWidget(files);w.tree.setGeometry(8,45,726,210);w.tree.setHeaderLabels(['Name','Size']);w.tree.setRootIsDecorated(False);w.tree.setFont(pixel_font(size=26));w.tree.itemDoubleClicked.connect(w.open_item)
    w.file_actions=[]
    for text,x,width,callback in [('UPLOAD',8,135,w.upload),('DOWNLOAD',151,145,w.download),('NEW FOLDER',304,165,w.mkdir),('CONNECT WEBUI',477,180,lambda:auth_dialog(w))]:
        w.file_actions.append(button(text,files,x,264,width,34,callback))
    # Reuse the authenticated backend fields inside a compact connection dialog.
    w.auth=QDialog(w);w.auth.setWindowTitle('Connect Dbruce WebUI');layout=QVBoxLayout(w.auth)
    for text,attr in [('http://device-ip','host'),('WebUI username','user'),('WebUI password','password')]:
        entry=QLineEdit();entry.setPlaceholderText(text);entry.setFont(pixel_font(size=28));setattr(w,attr,entry);layout.addWidget(entry)
    w.password.setEchoMode(QLineEdit.EchoMode.Password)
    hint=QLabel('Start WebUI on Dbruce. HTTP sends credentials over your local connection. Credentials remain in memory.');hint.setWordWrap(True);hint.setFont(pixel_font(size=24));layout.addWidget(hint)
    w.login_button=QPushButton('CONNECT');w.login_button.clicked.connect(w.login);w.login_button.setFont(pixel_font());layout.addWidget(w.login_button)
    w.auth.resize(450,245)
    w.logs_button=button('LOGS',center,10,438,110,42,w.toggle_logs,'arrow-down')
    w.status=StatusLabel(center);w.status.setGeometry(135,438,556,42);w.status.setFont(pixel_font());w.status.setText('ⓘ WAITING FOR DEVICES ...');w.status.setObjectName('status')
    w.theme_button=button('THEME',center,706,438,110,42,lambda:theme_dialog(w),'wrench')
    w.progress=QProgressBar(center);w.progress.setGeometry(135,477,556,3);w.progress.setRange(0,100);w.progress.setValue(0);w.progress.setTextVisible(False)
    w.cancel_button=button('CANCEL',center,610,444,75,30,w.cancel_job);w.cancel_button.setFont(pixel_font(size=20));w.cancel_button.hide()
    w.log=QPlainTextEdit(center);w.log.setReadOnly(True);w.log.setMaximumBlockCount(1200);w.log.setGeometry(12,495,802,190);w.log.setFont(pixel_font('ProggySquareTT',16));w.log.hide()
    w.reference_connected_controls=[w.tabs,w.right_container]
    w.reference_waiting_controls=[w.waiting_device,w.usb_plug,w.connect_button,w.ports,w.com_label]
    w.tabs.currentChanged.connect(w.switch_tab)
    w.reference_refresh=lambda:refresh_ports(w)
    w.reference_usb_state=lambda online:usb_state(w,online)
    w.reference_switch=lambda index:switch_tab(w,index)
    w.reference_theme=lambda:theme_dialog(w)
    w.reference_apply_theme=lambda:apply_theme(w)
    w.reference_resolve=lambda:resolve_port(w)
    w.reference_toggle_logs=lambda:toggle_logs(w)
    w.reference_show_rows=lambda rows:show_rows(w,rows)
    w.reference_list=lambda:files_refresh(w)
    w.reference_info=lambda text:device_info(w,text)
    w.reference_job_finished=lambda:job_finished(w)
    w.ports.activated.connect(lambda index:port_selected(w,index))
    w.connect_button.setToolTip('Auto mode checks one Espressif USB port and waits for Dbruce to reply. Click to retry manually. Ctrl+F opens Wi-Fi files.')
    QShortcut(QKeySequence('Ctrl+F'),w,activated=lambda:open_files(w))
    QShortcut(QKeySequence('Ctrl+D'),w,activated=lambda:controls_dialog(w))
    apply_theme(w);refresh_ports(w);usb_state(w,False)
    w.reference_context=QMenu(w)
    w.reference_context.addAction('Open file manager (Ctrl+F)',lambda:open_files(w))
    w.reference_context.addAction('Display and navigation (Ctrl+D)',lambda:controls_dialog(w))
    w.reference_context.addAction('Connect / disconnect USB',w.connect_usb)
    w.reference_context.addAction('Verify local BIN',w.inspect_bin)
    w.reference_context.addAction('Refresh device information',lambda:w.command('info'))
    auto_action=w.reference_context.addAction('Auto connect USB');auto_action.setCheckable(True);auto_action.setChecked(True);w.auto_action=auto_action
    w.auto_timer=QTimer(w);w.auto_timer.timeout.connect(lambda:auto_connect(w));w.auto_timer.start(1200)
    w.setContextMenuPolicy(Qt.ContextMenuPolicy.CustomContextMenu);w.customContextMenuRequested.connect(lambda pos:w.reference_context.exec(w.mapToGlobal(pos)))

def refresh_ports(w):
    from serial.tools import list_ports
    previous=w.ports.currentData();w.ports.clear();w.ports.addItem('AUTO (DETECT)',None)
    for p in list_ports.comports():w.ports.addItem(p.device,p.device)
    w.ports.addItem('WI-FI FILE MANAGER…','WEBUI')
    index=w.ports.findData(previous)
    if index>=0:w.ports.setCurrentIndex(index)

def resolve_port(w):
    from serial.tools import list_ports
    selected=w.ports.currentData()
    if selected=='WEBUI':open_files(w);return None
    if selected:return selected
    eligible=[p.device for p in list_ports.comports() if p.vid==0x303a]
    if len(eligible)!=1:raise ValueError('Select your T-Embed COM port. Auto detect needs exactly one Espressif port; no ports were opened.')
    return eligible[0]

def port_selected(w,index):
    if w.ports.itemData(index)=='WEBUI':open_files(w)
    else:w.auto_connect_paused=False;w.auto_retry_after=0

def auto_connect(w):
    import time
    from serial.tools import list_ports
    if not w.isVisible() or w.isMinimized() or not w.auto_action.isChecked():return
    if w.worker and w.worker.isRunning():return
    if w.job and w.job.isRunning():return
    if w.auth.isVisible() or w.web or not w.connect_button.isVisible():return
    candidates=tuple(sorted(p.device for p in list_ports.comports() if p.vid==0x303a and p.pid==0x1001))
    if candidates!=w.auto_candidates:
        w.auto_candidates=candidates;w.auto_connect_paused=False;w.auto_retry_after=0;refresh_ports(w)
    if w.auto_connect_paused or time.monotonic()<w.auto_retry_after:return
    selected=w.ports.currentData()
    if selected=='WEBUI':return
    if selected is None and len(candidates)!=1:
        if len(candidates)>1:w.status.setText('Select a COM port: multiple Espressif devices found')
        return
    if selected is not None and selected not in candidates:return
    w.auto_retry_after=time.monotonic()+10;w.connect_usb()

def usb_state(w,online):
    w.usb_online=online
    for item in w.reference_waiting_controls:item.setVisible(not online)
    for item in w.reference_connected_controls:item.setVisible(online)
    w.header_name.setVisible(online);w.connection_status.setVisible(online)
    w.start_button.setEnabled(online) if hasattr(w,'start_button') else None
    w.refresh_button.setEnabled(online)
    if online:
        w.device.stream_waiting=True
        w.tabs.setCurrentIndex(0);w.connection_status.setText('CONNECTED\n'+w.worker.port);w.status.setText('ⓘ READY.')
    else:
        w.device.reset();w.status.setText('ⓘ WAITING FOR DEVICES ...')
    switch_tab(w,w.tabs.currentIndex())

def switch_tab(w,index):
    files=index==2
    w.tabs.setGeometry(26,32,748 if files else 324,346 if files else (334 if index==1 else 235))
    w.right_container.setVisible(not files and w.usb_online)
    for i,name in enumerate(('info','wrench','file-symbolic')):w.tabs.setTabIcon(i,icon(name,'#001c14' if index==i else w.accent))
    if files:
        for item in w.reference_waiting_controls:item.hide()
        if w.storage_root:root_drives(w)

def open_files(w):
    for item in w.reference_waiting_controls:item.hide()
    w.tabs.show();w.tabs.setCurrentIndex(2);switch_tab(w,2)

def root_drives(w):
    w.storage_root=True;w.path.setText('/');w.tree.hide();w.drive_internal.show();w.drive_sd.show()
    for item in w.file_actions:item.hide()

def open_drive(w,fs):
    w.selected_fs=fs;w.storage_root=False
    if not w.web:auth_dialog(w);return
    w.web.fs=fs;w.path.setText('/');w.list_folder()

def auth_dialog(w):
    w.auth.show();w.auth.raise_();w.auth.activateWindow()

def files_refresh(w):
    if w.storage_root:root_drives(w);return
    # The original implementation retains the actual transfer/backend behaviour.
    w._list_folder_backend()

def files_up(w):
    if w.folder=='/' or w.storage_root:root_drives(w)
    else:w.up_folder()

def show_rows(w,rows):
    w.storage_root=False;w.drive_internal.hide();w.drive_sd.hide();w.tree.show()
    for item in w.file_actions:item.show()
    w._show_rows_backend([row for row in rows if w.hidden_files.isChecked() or not row[0].startswith('.')])
    w.auth.hide()
    if w.web and w.web.fs=='LittleFS':
        w.file_actions[0].setEnabled(False);w.file_actions[2].setEnabled(False)
    else:
        w.file_actions[0].setEnabled(True);w.file_actions[2].setEnabled(True)

def device_info(w,text):
    import html,re
    version=re.search(r'Bruce v([^\r\n]+)',text);hardware=re.search(r'Device: ([^\r\n]+)',text)
    rows=[('FIRMWARE',version.group(1) if version else 'UNKNOWN'),('BUILD DATE','NOT REPORTED'),('SD CARD','USE FILE MANAGER'),('DATABASES','NOT REPORTED'),('HARDWARE',hardware.group(1) if hardware else 'NOT REPORTED'),('RADIO FW','NOT APPLICABLE')]
    w.info.rows=rows;w.info.update();w.info.setToolTip(text)

def toggle_logs(w):
    visible=not w.log.isVisible();w.setFixedHeight(700 if visible else 500);w.log.setVisible(visible);w.logs_button.setIcon(icon('arrow-up' if visible else 'arrow-down',w.accent))

def job_finished(w):
    w.cancel_button.hide()
    w.files_page.setEnabled(True);w.tabs.setEnabled(True);w.auth.setEnabled(True)

def apply_theme(w):
    c=w.accent;w.reference_panel.accent=c;w.reference_panel.update()
    hue,saturation,_,_=QColor(c).getHslF()
    shade=lambda level:QColor.fromHslF(max(0,hue),saturation*.86,level).name()
    background,hover,muted,edge=shade(.085),shade(.14),shade(.27),shade(.18)
    sheet='''QWidget{background:transparent;color:C} QWidget#root{background:black}
QPushButton{border:2px solid C;border-radius:5px;background:#003428;padding:0 6px} QPushButton:hover{background:#00513b} QPushButton:disabled{color:#24634f;border-color:#24634f;background:transparent}
QPushButton#window-control{border:0;background:black;font-family:Consolas;font-size:23px;border-radius:0} QPushButton#connect-heading{border:0;background:transparent} QPushButton#link{border:0;background:transparent}
QLabel#author{color:#1a7056} QLabel#status{background:#00372b;padding-left:9px} QLabel#connected-status{color:#43d825;font-size:18px}
QTabWidget::pane{border:2px solid C;border-radius:6px;background:transparent;top:-2px} QTabBar::tab{border:2px solid C;border-bottom:0;background:transparent;width:42px;height:38px} QTabBar::tab:selected{background:C}
QLineEdit,QComboBox{border:2px solid C;border-radius:5px;background:#003428;padding:0 8px} QComboBox QAbstractItemView{background:#001f17;color:C;selection-background-color:#096448}
QTreeWidget{border:0;background:black;font-size:26px;selection-background-color:#064c39} QHeaderView::section{border:0;background:#002a1d;color:C;font-size:24px} QPlainTextEdit{border:1px solid C;background:black;font-family:ProggySquareTT;font-size:16px}
QProgressBar{border:0;background:transparent} QProgressBar::chunk{background:C} QCheckBox{font-size:22px} QDialog,QMenu{background:black} QMenu::item:selected{background:#034c35}
QPushButton#drive{border:0;background:black;text-align:center;padding:0} QPushButton#erase{color:#f35a21;border-color:#74321c} QWidget#file-pane{background:black}
QPushButton:focus,QLineEdit:focus,QComboBox:focus{border:2px solid C;background:#00513b}
QTabBar::tab:hover:!selected{background:#003428} QToolTip{border:1px solid C;background:black;color:C;font-size:24px;padding:7px}
QSlider::groove:horizontal{height:6px;border-radius:3px;background:#24634f} QSlider::sub-page:horizontal{background:C;border-radius:3px}
QSlider::handle:horizontal{width:14px;height:14px;margin:-5px 0;border-radius:8px;background:C;border:2px solid black}
QLabel#muted{color:#24634f}
'''
    for old,new in {'#003428':background,'#00372b':background,'#00513b':hover,'#24634f':muted,'#1a7056':muted,'#001f17':shade(.045),'#096448':edge,'#064c39':edge,'#002a1d':shade(.07),'#034c35':edge}.items():sheet=sheet.replace(old,new)
    w.setStyleSheet(sheet.replace(':C',':'+c).replace('solid C','solid '+c))
    for button in w.findChildren(QPushButton):
        name=button.property('referenceIcon')
        if name:button.setIcon(icon(name,c))
    for index,name in enumerate(('info','wrench','file-symbolic')):w.tabs.setTabIcon(index,icon(name,'#001c14' if index==w.tabs.currentIndex() else c))
    w.theme_button.setIcon(icon('wrench',c));w.logs_button.setIcon(icon('arrow-up' if w.log.isVisible() else 'arrow-down',c))
    w.usb_plug.setPixmap(icon('typec',c,159,37).pixmap(159,37))
    w.drive_internal.setIcon(icon('location-internal',c));w.drive_sd.setIcon(icon('location-sdcard',c))
    w.device.art=tint_image(c);w.waiting_device.art=w.device.art;w.device.update();w.waiting_device.update()

def theme_dialog(w):
    from PySide6.QtWidgets import QGridLayout,QSlider
    class ThemeDialog(QDialog):
        def mousePressEvent(self,event):
            if event.button()==Qt.MouseButton.LeftButton and event.position().y()<50 and self.windowHandle():self.windowHandle().startSystemMove()
    dialog=ThemeDialog(w);dialog.setWindowTitle('THEME COLOR');dialog.setWindowFlag(Qt.WindowType.FramelessWindowHint);dialog.setFixedWidth(520)
    layout=QVBoxLayout(dialog);layout.setContentsMargins(20,15,20,20)
    header=QHBoxLayout();title=QLabel('THEME COLOR');title.setFont(pixel_font());header.addWidget(title);header.addStretch()
    close=QPushButton('×');close.setFixedSize(30,30);close.clicked.connect(dialog.close);header.addWidget(close);layout.addLayout(header)
    layout.addWidget(QLabel('PRESETS'));grid=QGridLayout();layout.addLayout(grid)
    def choose(value):w.accent=value;apply_theme(w)
    for i,value in enumerate(['#ff8a2c','#ff5a00','#ffd11a','#3bd13b','#00d7a2','#1ad1d1','#228cff','#a64dff','#ff4fa3','#e0e0e0']):
        b=QPushButton();b.setFixedSize(66,30);b.setStyleSheet('background:'+value+';border:1px solid #666');b.clicked.connect(lambda checked=False,c=value:choose(c));grid.addWidget(b,i//5,i%5)
    hue,saturation,lightness,_=QColor(w.accent).getHslF();sliders=[]
    timer=QTimer(dialog);timer.setSingleShot(True)
    def changed():
        choose(QColor.fromHslF(sliders[0].value()/359,sliders[1].value()/100,sliders[2].value()/100).name())
    timer.timeout.connect(changed)
    for text,maximum,value in [('HUE',359,max(0,int(hue*359))),('SATURATION',100,int(saturation*100)),('BRIGHTNESS',100,int(lightness*100))]:
        row=QHBoxLayout();row.addWidget(QLabel(text));slider=QSlider(Qt.Orientation.Horizontal);slider.setRange(0,maximum);slider.setValue(value);slider.valueChanged.connect(lambda _:timer.start(160));sliders.append(slider);row.addWidget(slider);layout.addLayout(row)
    motion=QCheckBox('ANIMATE SCANLINE');motion.setChecked(w.reference_panel.animate);motion.toggled.connect(lambda checked:setattr(w.reference_panel,'animate',checked));layout.addWidget(motion)
    done=QPushButton('DONE');done.clicked.connect(dialog.accept);layout.addWidget(done);dialog.exec()

def controls_dialog(w):
    if hasattr(w,'controls_window'):
        w.controls_window.show();w.controls_window.raise_();return
    dialog=QDialog(w);dialog.setWindowTitle('DISPLAY & CONTROLS');layout=QVBoxLayout(dialog)
    for text,callback in [('START DISPLAY',w.start_display),('STOP DISPLAY',w.stop_display),('SAVE SCREENSHOT',w.save_screen)]:
        b=QPushButton(text);b.clicked.connect(callback);layout.addWidget(b)
    for text,cmd in [('← PREVIOUS','prev'),('NEXT →','next'),('SELECT','select'),('BACK','esc'),('UP','up'),('DOWN','down')]:
        b=QPushButton(text);b.clicked.connect(lambda checked=False,c=cmd:w.command('nav '+c));layout.addWidget(b)
    hint=QLabel('Drawing stream: fonts/images can differ.');hint.setFont(pixel_font(size=22));layout.addWidget(hint)
    dialog.resize(360,480);w.controls_window=dialog;dialog.show()
