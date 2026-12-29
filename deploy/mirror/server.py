"""Read-only NX Boot mirror. Serve a private Unix socket behind HTTPS."""
import fcntl
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler
import os
from pathlib import Path
import re
import socketserver
import stat
import threading
import time

BASE = Path(os.environ.get('NXBOOT_DATA_DIR', '/var/lib/nxboot-mirror')).resolve()
SOCKET = Path(os.environ.get('NXBOOT_SOCKET', '/run/nxboot-mirror/origin.sock'))
VERSION = r'[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}'
WIRE = re.compile(r'/nxboot/(catalog\.bin|compat\.db|catalog\.json|rules\.json|'
                  rf'(?:atmosphere/{VERSION}/atmosphere|hekate/{VERSION}/hekate|'
                  rf'nxboot/{VERSION}/gui)\.zip)')
BEARER = re.compile(r'Bearer ([A-Za-z0-9._~-]{24,96})')


def interval(header, size):
    if header is None:
        return 0, size
    match = re.fullmatch(r'bytes=(\d{0,15})-(\d{0,15})', header, re.ASCII)
    if not match:
        return None
    a, b = match.groups()
    if not a:
        if not b or int(b) == 0:
            return None
        return max(0, size - int(b)), size
    first, stop = int(a), min(size, int(b)+1) if b else size
    return (first, stop) if first < stop else None


class Origin(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True
    request_queue_size = 16

    def __init__(self, address, digest):
        self.digest = digest
        self.permits = threading.BoundedSemaphore(10)
        self.guard = threading.Lock()
        self.started = time.monotonic()
        self.requests = self.bytes = 0
        super().__init__(address, Handler)

    def budget(self, count):
        with self.guard:
            now = time.monotonic()
            if now - self.started >= 60:
                self.started, self.requests, self.bytes = now, 0, 0
            if self.requests >= 60 or self.bytes + count > 64 * 1024**2:
                return False
            self.requests += 1
            self.bytes += count
            return True

    def process_request(self, request, client_address):
        if not self.permits.acquire(False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except Exception:
            self.permits.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.permits.release()

    def handle_error(self, request, client_address):
        # Don't log client-supplied data or disconnected clients.
        pass


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    timeout = 15

    def log_message(self, *args):
        pass

    def reply(self, code, size=0, content_range=None, mime='application/octet-stream'):
        self.close_connection = True
        self.send_response_only(code)
        self.send_header('Connection', 'close')
        self.send_header('Content-Length', str(size))
        self.send_header('Content-Type', mime)
        self.send_header('Cache-Control', 'private, no-store, no-transform')
        self.send_header('X-Content-Type-Options', 'nosniff')
        if code == 401:
            self.send_header('WWW-Authenticate', 'Bearer')
        if code == 429:
            self.send_header('Retry-After', '60')
        if code in (200, 206, 416):
            self.send_header('Accept-Ranges', 'bytes')
        if content_range:
            self.send_header('Content-Range', content_range)
        self.end_headers()

    def send_error(self, code, *args, **kwargs):
        self.reply(405 if code == 501 else code)

    def do_GET(self):
        values = self.headers.get_all('Authorization', [])
        auth = BEARER.fullmatch(values[0]) if len(values) == 1 else None
        if self.server.digest is not None and (not auth or not hmac.compare_digest(
                hashlib.sha256(auth.group(1).encode('ascii')).digest(), self.server.digest)):
            return self.reply(401)
        route = WIRE.fullmatch(self.path)
        if not route or self.requestline.split()[1] != self.path:
            return self.reply(404)
        name = route.group(1)
        try:
            base = (BASE / 'current').resolve()
            if base.parent.parent != BASE / 'snapshots' or base.name != 'public':
                return self.reply(503)
            path = base / name
            if path.resolve() != path or not path.is_file():
                return self.reply(404)
            stream = path.open('rb')
        except FileNotFoundError:
            return self.reply(404)
        except (OSError, RuntimeError):
            return self.reply(503)
        with stream:
            total = os.fstat(stream.fileno()).st_size
            headers = self.headers.get_all('Range', [])
            part = interval(self.headers.get('Range'), total)
            if not part or len(headers) > 1:
                return self.reply(416, 0, 'bytes */{}'.format(total))
            start, stop = part
            left = stop - start
            head = self.command == 'HEAD'
            if not self.server.budget(0 if head else left):
                return self.reply(429)
            mime = ('application/json' if name.endswith('.json') else
                    'application/zip' if name.endswith('.zip') else 'application/octet-stream')
            span = 'bytes {}-{}/{}'.format(start, stop-1, total) if headers else None
            self.reply(206 if headers else 200, left, span, mime)
            if not head:
                stream.seek(start)
                while left:
                    data = stream.read(min(left, 65536))
                    if not data:
                        break
                    self.wfile.write(data)
                    left -= len(data)

    do_HEAD = do_GET


def run():
    os.umask(0o077)
    with (SOCKET.parent / 'service.lock').open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise SystemExit('Another mirror process is already running')
        digest = None
        if os.environ.get('NXBOOT_PUBLIC_READ') != '1':
            stored = (BASE / 'download.sha256').read_bytes().strip()
            if not re.fullmatch(b'[0-9a-f]{64}', stored):
                raise SystemExit('Invalid download token hash')
            digest = bytes.fromhex(stored.decode('ascii'))
        if SOCKET.exists() and stat.S_ISSOCK(SOCKET.lstat().st_mode):
            SOCKET.unlink()
        with Origin(str(SOCKET), digest) as origin:
            # Only the account and the reverse proxy's group need socket access.
            os.chmod(str(SOCKET), 0o660)
            origin.serve_forever()


if __name__ == '__main__':
    run()
