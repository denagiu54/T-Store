import os
os.environ.setdefault('QT_QPA_PLATFORM','offscreen')
import unittest
from types import SimpleNamespace
from unittest.mock import patch
from PySide6.QtWidgets import QApplication
from main import Window, SerialWorker
from protocol import Drawing

class GuiTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.app=QApplication.instance() or QApplication([])
    def test_file_browser_expands_and_display_is_real_only(self):
        with patch('main.list_ports.comports',return_value=[]): window=Window()
        self.assertFalse(window.device.live)
        self.assertTrue(window.tabs.isHidden())
        self.assertEqual(window.size().width(),830)
        self.assertEqual(window.size().height(),500)
        window.worker=SimpleNamespace(port='TEST',isRunning=lambda:False)
        window.usb_state(True)
        window.tabs.setCurrentIndex(2)
        self.assertTrue(window.right_container.isHidden())
        self.assertEqual(window.tabs.width(),748)
        window.tabs.setCurrentIndex(0)
        self.assertFalse(window.right_container.isHidden())
        self.assertEqual(window.tabs.width(),324)
        window.device.apply([Drawing(0,{'fg':0xf81f})])
        self.assertTrue(window.device.live)
        self.assertEqual(window.device.image.pixelColor(10,10).name(),'#ff00ff')
        window.device.reset(); self.assertFalse(window.device.live)
        window.close()

    def test_serial_open_preserves_signals_and_cancel_prevents_stream(self):
        worker=SerialWorker('MOCK'); actions=[]
        class FakeSerial:
            in_waiting=0
            is_open=False
            def __init__(self,**kw): self.dtr=True; self.rts=True
            def open(self):
                actions.append(('open',self.dtr,self.rts)); self.is_open=True
            def write(self,data): actions.append(data)
            def flush(self): pass
            def read(self,count): worker.stop.set(); return b'Bruce v1.17\r\n'
            def close(self): self.is_open=False; actions.append('closed')
        with patch('main.serial.Serial',FakeSerial): worker.run()
        self.assertIn(('open',False,False),actions)
        self.assertIn(b'info\n',actions)
        self.assertNotIn(b'display start\n',actions)
        self.assertEqual(actions[-1],'closed')
        with self.assertRaises(ValueError): worker.command('reboot')
        with self.assertRaises(ValueError): worker.command('nav select\nreboot')

    def test_auto_connect_requires_one_matching_native_usb_port(self):
        from reference_ui import auto_connect
        with patch('main.list_ports.comports',return_value=[]):window=Window()
        window.show()
        port=SimpleNamespace(device='COM_TEST',vid=0x303a,pid=0x1001)
        with patch('serial.tools.list_ports.comports',return_value=[port]),patch.object(window,'connect_usb') as connect:
            auto_connect(window);connect.assert_called_once()
        window.auto_candidates=();window.auto_retry_after=0
        with patch('serial.tools.list_ports.comports',return_value=[port,SimpleNamespace(device='COM_OTHER',vid=0x303a,pid=0x1001)]),patch.object(window,'connect_usb') as connect:
            auto_connect(window);connect.assert_not_called()
        window.close()

    def test_connected_only_after_valid_firmware_handshake(self):
        worker=SerialWorker('MOCK');states=[];writes=[];drawings=[]
        worker.connected.connect(states.append);worker.drawings.connect(drawings.extend)
        class FakeSerial:
            in_waiting=0;is_open=False
            def __init__(self,**kw):self.reads=0
            def open(self):self.is_open=True
            def write(self,data):writes.append(data)
            def flush(self):pass
            def close(self):self.is_open=False
            def read(self,count):
                self.reads+=1
                if self.reads==1:return b'Bruce vDbruce-'
                if self.reads==2:
                    assert not states
                    return b'1.17\r\nDevice: Lilygo T-Embed CC1101\r\n# '
                worker.stop.set();return b'\xaa\x08\x63\x01\x40\x00\xaa\x01'
        with patch('main.serial.Serial',FakeSerial):worker.run()
        self.assertEqual(states,[True,False]);self.assertEqual(writes[:2],[b'info\n',b'display start\n'])
        self.assertEqual(drawings[0].op,99);self.assertEqual(writes[-1],b'display stop\n')

    def test_wrong_firmware_never_reports_connected(self):
        worker=SerialWorker('MOCK');states=[];errors=[]
        worker.connected.connect(states.append);worker.failed.connect(errors.append)
        class FakeSerial:
            in_waiting=0;is_open=False
            def __init__(self,**kw):pass
            def open(self):self.is_open=True
            def write(self,data):pass
            def flush(self):pass
            def read(self,count):return b'ESP-ROM download mode\r\n'
            def close(self):self.is_open=False
        with patch('main.serial.Serial',FakeSerial),patch('main.time.monotonic',side_effect=[0,0,6]):worker.run()
        self.assertEqual(states,[False]);self.assertIn('No Dbruce/Bruce reply',errors[0])

if __name__=='__main__': unittest.main()
