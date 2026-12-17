import importlib.util
from pathlib import Path
import tempfile
import types
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[2]
spec=importlib.util.spec_from_file_location('s2_launcher',ROOT/'tools/s2_comm_test/launch.py')
launcher=importlib.util.module_from_spec(spec);spec.loader.exec_module(launcher)

class LauncherTests(unittest.TestCase):
    def test_adapter_selection(self):
        items=[dict(ip='192.168.0.106',name='Ethernet'),dict(ip='10.0.0.2',name='VPN')]
        self.assertEqual(launcher.choose(items[:1]),'192.168.0.106')
        with patch('builtins.input',side_effect=['bad','3','1']):
            self.assertEqual(launcher.choose(items),'192.168.0.106')
        self.assertEqual(launcher.choose(items,'10.0.0.2'),'10.0.0.2')
        with self.assertRaises(ValueError):launcher.choose(items,'192.168.0.99')
        with self.assertRaises(ValueError):launcher.choose([])
    def test_startup_and_shutdown(self):
        import contextlib
        import io
        for explicit in (False, True):
            with self.subTest(explicit=explicit), tempfile.TemporaryDirectory() as directory:
                root=Path(directory);here=root/'tools/s2_comm_test'
                (here/'local').mkdir(parents=True)
                config=here/'local/config.json';config.write_text('existing configuration')
                header=root/'src/files/s2/s2_comm_test_local.h';header.parent.mkdir(parents=True)
                header.write_bytes(b'firmware must remain untouched')
                events=[]
                class Server:
                    server_address=('0.0.0.0',8443)
                    state=types.SimpleNamespace(config={'hostname':'cem.test'})
                    def serve_forever(self):
                        events.append('serve');raise KeyboardInterrupt()
                    def server_close(self):events.append('close')
                def create(directory,ip,pairing_code=None):
                    self.assertEqual(ip,'192.168.0.106' if explicit else '0.0.0.0')
                    self.assertEqual(pairing_code,'TEST1234')
                    events.append('bind');return Server()
                argv=['launch.py','--ip','192.168.0.106'] if explicit else ['launch.py']
                output=io.StringIO()
                with patch.object(launcher,'ROOT',root),patch.object(launcher,'HERE',here), \
                     patch.object(launcher,'addresses',return_value=[dict(ip='192.168.0.106',name='Ethernet'),dict(ip='10.0.0.2',name='VPN')]), \
                     patch.object(launcher,'pairing_code',return_value='TEST1234'), \
                     patch('builtins.input',side_effect=AssertionError('one-click startup must not prompt')), \
                     patch('sys.argv',argv),patch.dict('sys.modules',{'server':types.SimpleNamespace(create_server=create)}),contextlib.redirect_stdout(output):
                    with self.assertRaises(KeyboardInterrupt):launcher.main()
                self.assertEqual(events,['bind','serve','close'])
                self.assertEqual(header.read_bytes(),b'firmware must remain untouched')
                self.assertEqual(config.read_text(),'existing configuration')
                self.assertIn('https://cem.test:8443/pairing/',output.getvalue())
                self.assertIn('TEST1234',output.getvalue())
                self.assertIn('192.168.0.106',output.getvalue())

    def test_generated_codes(self):
        codes={launcher.pairing_code() for _ in range(64)}
        self.assertEqual(len(codes),64)
        for code in codes:self.assertRegex(code,r'^[A-Z0-9]{8}$')

    def test_real_tls_pairing_start(self):
        import contextlib
        import io
        import json
        import socket
        import ssl
        import sys
        import threading
        sys.path.insert(0,str(ROOT/'tools/s2_comm_test'))
        try:
            import server
            with tempfile.TemporaryDirectory() as directory,contextlib.redirect_stdout(io.StringIO()):
                path=Path(directory)
                server.initialize(path,'127.0.0.1','cem.test',8443,header_path=path/'fixture.h')
                config=json.loads((path/'config.json').read_text());config['port']=0
                (path/'config.json').write_text(json.dumps(config))
                before=(path/'config.json').read_bytes()
                instance=server.create_server(path,'127.0.0.1',pairing_code=launcher.pairing_code())
                worker=threading.Thread(target=instance.serve_forever,daemon=True);worker.start()
                try:
                    context=ssl.create_default_context(cafile=str(path/'ca.pem'))
                    with socket.create_connection(instance.server_address,timeout=5) as raw:
                        with context.wrap_socket(raw,server_hostname='cem.test') as connection:
                            connection.sendall(b'GET /pairing/v1/nodes HTTP/1.1\r\nHost: cem.test\r\nConnection: close\r\n\r\n')
                            response=b''
                            while True:
                                chunk=connection.recv(4096)
                                if not chunk:break
                                response+=chunk
                    self.assertIn(b'200 OK',response)
                    self.assertIn(b'"CEM"',response)
                    self.assertEqual((path/'config.json').read_bytes(),before)
                    self.assertIsNotNone(instance.pairing)
                finally:
                    instance.shutdown();instance.server_close();worker.join(timeout=5)
        finally:
            sys.path.pop(0)

    def test_reject_unusable_addresses(self):
        for value in ['127.0.0.1','0.0.0.0','169.254.1.2','224.0.0.1','255.255.255.255','invalid']:
            self.assertFalse(launcher.usable(value))
        self.assertTrue(launcher.usable('192.168.0.106'))

if __name__=='__main__':unittest.main()
