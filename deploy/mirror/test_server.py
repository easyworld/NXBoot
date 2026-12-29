"""End-to-end HTTP tests using temporary data and a real Unix socket."""
import hashlib
import http.client
import os
from pathlib import Path
import secrets
import socket
import stat
import subprocess
import sys
import tempfile
import time
import unittest


class DownloadTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.data = root / 'data'
        self.public = self.data / 'snapshots' / 'sample' / 'public'
        self.public.mkdir(parents=True)
        (self.data / 'current').symlink_to(self.public)
        self.socket = root / 'origin.sock'
        token = secrets.token_hex(32)
        self.auth = 'Bearer ' + token
        self.digest = hashlib.sha256(token.encode()).hexdigest()
        (self.data / 'download.sha256').write_text(self.digest + '\n')
        self.asset = 'nxboot/0.16.0/gui.zip'
        self.path = '/nxboot/' + self.asset
        self.payload = bytes(range(256)) * 512
        for name in (self.asset, 'atmosphere/1.12.3/atmosphere.zip', 'hekate/6.5.6/hekate.zip',
                     'catalog.bin', 'catalog.json', 'compat.db', 'rules.json'):
            f = self.public / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(self.payload)
        self.start('0')

    def start(self, public_read):
        self.process = subprocess.Popen(
            [sys.executable, '-IB', str(Path(__file__).with_name('server.py').resolve())],
            env=dict(os.environ, NXBOOT_PUBLIC_READ=public_read,
                     NXBOOT_DATA_DIR=str(self.data), NXBOOT_SOCKET=str(self.socket)))
        self.addCleanup(self.stop)
        for _ in range(200):
            if self.process.poll() is not None:
                self.fail('origin failed to start')
            if (self.socket.exists() and
                    stat.S_IMODE(self.socket.stat().st_mode) == 0o660):
                break
            time.sleep(0.01)
        else:
            self.fail('missing socket or wrong permissions')

    def stop(self):
        self.process.terminate()
        self.process.wait(timeout=5)

    def request(self, path=None, method='GET', auth=True, extra=()):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
            sock.settimeout(3)
            sock.connect(str(self.socket))
            lines = [f'{method} {path or self.path} HTTP/1.1', 'Host: localhost']
            if auth:
                lines.append('Authorization: ' + self.auth)
            lines.extend(extra)
            sock.sendall(('\r\n'.join(lines) + '\r\n\r\n').encode())
            with http.client.HTTPResponse(sock, method=method) as response:
                response.begin()
                self.assertEqual(response.version, 11)
                self.assertNotIn('Content-Encoding', response.headers)
                self.assertIn('no-store', response.headers['Cache-Control'])
                return response.status, response.headers, response.read()

    def test_public_read(self):
        self.stop()
        self.socket.unlink(missing_ok=True)
        (self.data / 'download.sha256').unlink()
        self.start('1')
        self.assertEqual(self.request(auth=False)[0], 200)
        self.assertEqual(self.request(method='POST', auth=False)[0], 405)
        self.assertEqual(self.request('/nxboot/unknown', auth=False)[0], 404)

    def test_bearer_required(self):
        for auth, extra in ((False, []), (False, ['Authorization: Bearer ' + self.digest]),
                            (True, ['Authorization: ' + self.auth])):
            code, _, body = self.request(auth=auth, extra=extra)
            self.assertEqual((code, body), (401, b''))
        self.assertEqual(self.request(method='POST')[0], 405)

    def test_fixed_resources(self):
        for name in (self.asset, 'atmosphere/1.12.3/atmosphere.zip', 'hekate/6.5.6/hekate.zip',
                     'catalog.bin', 'catalog.json', 'compat.db', 'rules.json'):
            code, headers, body = self.request('/nxboot/' + name)
            self.assertEqual((code, body), (200, self.payload))
            self.assertEqual(int(headers['Content-Length']), len(body))
        code, headers, body = self.request(method='HEAD')
        self.assertEqual((code, body), (200, b''))
        self.assertEqual(int(headers['Content-Length']), len(self.payload))

    def test_reject_unlisted_paths(self):
        for path in ('/catalog.bin', '/nxboot/download.sha256', '/nxboot/../catalog.bin',
                     '/nxboot/%2E%2E/catalog.bin', '/nxboot/catalog.bin?token=x',
                     '/nxboot/hekate/6.5.6/gui.zip', '/nxboot/atmosphere/0.1/gui.zip',
                     '/nxboot/nxboot/1.0.0/gui.zip', '//nxboot/catalog.bin'):
            self.assertEqual(self.request(path)[0], 404, path)
        # A link must not turn a valid resource name into access to private files.
        target = self.public / 'compat.db'
        target.unlink()
        target.symlink_to(self.data / 'download.sha256')
        self.assertEqual(self.request('/nxboot/compat.db')[0], 404)
        (self.data / 'current').unlink()
        self.assertEqual(self.request()[0], 503)

    def test_resume_and_reject_invalid_ranges(self):
        n = len(self.payload)
        for span, start, stop in [('0-0', 0, 1), ('100-111', 100, 112), ('128000-', 128000, n),
                                  ('-8', n - 8, n), ('131071-999999', n - 1, n)]:
            code, headers, body = self.request(extra=['Range: bytes=' + span])
            self.assertEqual((code, body), (206, self.payload[start:stop]))
            self.assertEqual(int(headers['Content-Length']), stop - start)
            self.assertEqual(headers['Content-Range'], f'bytes {start}-{stop - 1}/{n}')
        for span in ['bytes=0-1,3-4', 'items=1-2', 'bytes=131072-', 'bytes=5-2', 'bytes=-0']:
            code, headers, body = self.request(extra=['Range: ' + span])
            self.assertEqual((code, body), (416, b''))
            self.assertEqual(headers['Content-Range'], f'bytes */{n}')
        self.assertEqual(self.request(extra=['Range: bytes=1-', 'Range: bytes=2-'])[0], 416)

    def test_request_budget(self):
        for _ in range(60):
            self.assertEqual(self.request(method='HEAD')[0], 200)
        code, headers, body = self.request()
        self.assertEqual((code, body), (429, b''))
        self.assertEqual(headers['Retry-After'], '60')


if __name__ == '__main__':
    unittest.main()
