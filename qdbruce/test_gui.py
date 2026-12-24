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

    def test_serial_open_has_no_reset_signals_and_no_auto_stream(self):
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

if __name__=='__main__': unittest.main()
