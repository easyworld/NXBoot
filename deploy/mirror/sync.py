#!/usr/bin/env python3
"""Publish a verified Linux mirror under NXBOOT_DATA_DIR/current.

Run with no arguments to fetch updates, or --import-dir inbox to use only local
files. An inbox contains catalog.bin and three ZIPs with the GitHub filenames
or their versioned mirror paths. --export-dir out prepares such an inbox on
another computer without touching the live mirror.
"""
import argparse
import base64
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import shutil
import signal
import ssl
import struct
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit

ROOT = Path(os.environ.get('NXBOOT_DATA_DIR', '/var/lib/nxboot-mirror')).resolve()
PUBLISHER = 'MCowBQYDK2VwAyEA/8wA6wIys67i3GyYrAVMtcM/XzekGSUdXTEt4xeWyvg='
SOURCES = {
    'api': 'https://api.github.com/repos/easyworld/NXBoot-Database/contents/catalog-sc.bin',
    'github': 'https://raw.githubusercontent.com/easyworld/NXBoot-Database/main/catalog-sc.bin',
    'jsdelivr': 'https://cdn.jsdelivr.net/gh/easyworld/NXBoot-Database@main/catalog-sc.bin',
}
REPOS = ('Atmosphere-NX/Atmosphere', 'easyworld/hekate', 'easyworld/NXBoot')
PATHS = ('atmosphere/{}/atmosphere.zip', 'hekate/{}/hekate.zip', 'nxboot/{}/gui.zip')
NAMES = ('Atmosphere', 'Hekate')
MAX_CATALOG = 5120
KEEP = 3


class Invalid(ValueError):
    pass


class Cancelled(Exception):
    """A service stop must interrupt all candidate and retry paths."""


def require(ok, reason):
    if not ok:
        raise Invalid(reason)


def verify(data):
    """Verify exact original bytes, including all padding, against the pinned publisher."""
    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
        from cryptography.exceptions import InvalidSignature
    except ImportError:
        # OpenSSL 3+ pkeyutl requires a seekable input for Ed25519.
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / 'pub').write_bytes(base64.b64decode(PUBLISHER))
            (folder / 'body').write_bytes(data[:-64])
            (folder / 'sig').write_bytes(data[-64:])
            result = subprocess.run(['openssl', 'pkeyutl', '-verify', '-rawin', '-pubin',
                                     '-keyform', 'DER', '-inkey', 'pub', '-in', 'body',
                                     '-sigfile', 'sig'], cwd=str(folder), timeout=10,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        require(result.returncode == 0, 'invalid Ed25519 signature or unsupported verifier')
    else:
        key = Ed25519PublicKey.from_public_bytes(base64.b64decode(PUBLISHER)[-32:])
        try:
            key.verify(data[-64:], data[:-64])
        except InvalidSignature:
            raise Invalid('invalid Ed25519 signature')


def version(number):
    require(number and not number & 255, 'invalid version')
    return '{}.{}.{}'.format(number >> 24, (number >> 16) & 255, (number >> 8) & 255)


def decode(raw):
    require(1080 <= len(raw) <= MAX_CATALOG, 'catalog size')
    magic, serial, size, count = struct.unpack_from('<4sIII', raw)
    db = raw[904:-64]
    require(magic == b'NXC1' and serial >= 10 and size == len(db) and count == 3, 'catalog header')
    magic, rev, builds, rules = struct.unpack_from('<4sIII', db)
    require(magic == b'NXD1' and 2 <= rev < 2**31 and 0 < builds <= 96 and
            0 < rules <= 128 and len(db) == 80 + 16 * (builds + rules), 'database header')
    verify(raw)
    verify(db)
    manifest = {'serial': serial, 'revision': rev}
    mapping = {'revision': rev, 'builds': [], 'components': []}
    limits = {}
    for i in range(builds + rules):
        p = 16 + 16 * i
        lo, hi = struct.unpack_from('<II', db, p + 8)
        require(lo <= hi, 'inverted firmware range')
        if i < builds:
            date = db[p:p+8]
            require(re.fullmatch(b'[0-9]{8}', date), 'invalid build date')
            mapping['builds'].append([date.decode('ascii'), version(lo), version(hi)])
        else:
            kind, number = struct.unpack_from('<II', db, p)
            require(kind < len(NAMES) and (kind, number) not in limits, 'invalid compatibility entry')
            bounds = [version(lo), version(hi)]
            limits[kind, number] = bounds
            mapping['components'].append([NAMES[kind], version(number)] + bounds)
    entries = []
    for i, repo in enumerate(REPOS):
        number, size, digest, field = struct.unpack_from('<II32s256s', raw, 16 + 296*i)
        v = version(number)
        require(65536 <= size <= 8388608 and field.endswith(b'\0'), 'invalid release record')
        url = field.rstrip(b'\0').decode('ascii')
        prefix = 'https://github.com/{}/releases/download/{}{}/'.format(repo, 'v' if i else '', v)
        name = url[len(prefix):]
        require(url.startswith(prefix) and re.fullmatch(r'[A-Za-z0-9.+_-]+\.zip', name),
                'unapproved release URL')
        require(i != 1 or re.fullmatch(re.escape('hekate_ctcaer_' + v + '_Nyx_') +
                                       r'[0-9]+\.[0-9]+\.[0-9]+_sc\.zip', name),
                'expected Simplified Chinese Hekate')
        require(i != 2 or name == 'NXBoot-' + v + '-GUI.zip', 'unexpected GUI filename')
        item = dict(version=v, url=url, size=size, digest='sha256:' + digest.hex())
        if i < 2:
            item['compatibility'] = limits.get((i, number))
        manifest[repo] = item
        entries.append(dict(number=number, path=PATHS[i].format(v), url=url, name=name,
                            size=size, digest=digest))
    return dict(serial=serial, revision=rev, raw=raw, db=db, entries=entries,
                manifest=manifest, mapping=mapping)


def advance(old, new):
    if not old:
        return
    for index, field in [('serial', 'raw'), ('revision', 'db')]:
        require(new[index] > old[index] or new[field] == old[field], index + ' rollback or mutation')
    for before, after in zip(old['entries'], new['entries']):
        require(after['number'] > before['number'] or after == before, 'release rollback or mutation')


def fetch(url, limit, asset=False, api=False):
    # Callers pass only fixed catalog URLs and signed, repo-checked release URLs.
    for hop in range(2):
        parts = urlsplit(url)
        require(parts.scheme == 'https' and not parts.fragment and
                not re.search(r'[\x00-\x20\x7f\\]', url), 'invalid upstream URL')
        if hop:
            require(parts.netloc == 'release-assets.githubusercontent.com' and
                    parts.path.startswith('/github-production-release-asset/'), 'unapproved redirect')
        else:
            if api:
                endpoint = r'/releases/assets/[0-9]+' if asset else r'/releases/tags/v?[0-9.]+'
                require(parts.netloc == 'api.github.com' and not parts.query and any(
                    re.fullmatch('/repos/' + re.escape(repo) + endpoint, parts.path)
                    for repo in REPOS), 'unapproved API origin')
            else:
                require((asset and parts.netloc == 'github.com') or
                    (not asset and url in SOURCES.values()), 'unapproved origin')
        conn = http.client.HTTPSConnection(parts.netloc, timeout=90 if hop else 15,
                                           context=ssl.create_default_context())
        try:
            target = parts.path + ('?' + parts.query if parts.query else '')
            headers = {'User-Agent': 'NXBoot-Mirror', 'Accept-Encoding': 'identity'}
            if api and asset and not hop:
                headers['Accept'] = 'application/octet-stream'
            if url == SOURCES['api']:
                headers['Accept'] = 'application/vnd.github.raw+json'
            conn.request('GET', target, headers=headers)
            with conn.getresponse() as resp:
                if asset and not hop and resp.status in (301, 302, 303, 307, 308):
                    url = resp.getheader('Location', '')
                    continue
                require(resp.status == 200 and resp.getheader('Content-Range') is None and
                        resp.getheader('Content-Encoding', 'identity') == 'identity', 'upstream response')
                length = resp.getheader('Content-Length')
                if length is not None:
                    require(re.fullmatch('[0-9]{1,10}', length) and int(length) <= limit, 'upstream size')
                body = resp.read(limit + 1)
                require(len(body) <= limit and (length is None or int(length) == len(body)),
                        'truncated or oversized response')
                return body
        finally:
            conn.close()
    raise Invalid('too many redirects')


def read(path, limit):
    require(not path.is_symlink() and path.is_file(), 'missing or non-regular file')
    with path.open('rb') as f:
        data = f.read(limit + 1)
    require(len(data) <= limit, 'oversized file')
    return data


def candidate(old, inbox, source):
    if inbox:
        result = decode(read(inbox / 'catalog.bin', MAX_CATALOG))
        advance(old, result)
        return result
    for name in (('api', 'github', 'jsdelivr') if source == 'auto' else (source,)):
        try:
            result = decode(fetch(SOURCES[name], MAX_CATALOG))
            advance(old, result)
            return result
        except (ValueError, OSError, http.client.HTTPException) as exc:
            # Avoid printing transient signed asset URLs or request details in logs.
            print('catalog {} rejected ({})'.format(name, type(exc).__name__), file=sys.stderr)
    raise Invalid('no valid catalog source')


def valid(data, item):
    return len(data) == item['size'] and hashlib.sha256(data).digest() == item['digest']


def api_asset(item):
    # Derive the API endpoint from the verified release URL, never from API links.
    _, owner, repo, _, _, tag, name = urlsplit(item['url']).path.split('/')
    base = f'https://api.github.com/repos/{owner}/{repo}/releases/'
    release = json.loads(fetch(base + 'tags/' + tag, 2**20, api=True))
    require(isinstance(release, dict) and release.get('tag_name') == tag and
            isinstance(release.get('assets'), list), 'invalid release')
    ids = [a.get('id') for a in release['assets'] if isinstance(a, dict)
           and a.get('name') == name and a.get('size') == item['size']]
    require(len(ids) == 1 and type(ids[0]) is int and ids[0] > 0, 'invalid asset')
    return fetch(base + 'assets/' + str(ids[0]), item['size'], asset=True, api=True)


def obtain(item, inbox):
    if inbox:
        path = inbox / item['name']
        if not path.exists():
            path = inbox / item['path']
        data = read(path, item['size'])
    else:
        try:
            data = fetch(item['url'], item['size'], asset=True)
        except (OSError, http.client.HTTPException, Invalid) as exc:
            print('retrying {} via API ({})'.format(item['name'], type(exc).__name__), file=sys.stderr)
            data = api_asset(item)
    require(valid(data, item), 'ZIP size or SHA-256 mismatch')
    return data


def write(path, data):
    with path.open('xb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())


def export(folder, source):
    data = candidate(None, None, source)
    folder.mkdir(parents=True, exist_ok=False)
    for item in data['entries']:
        write(folder / item['name'], obtain(item, None))
    write(folder / 'catalog.bin', data['raw'])
    return data


def reuse(current, item, dest):
    src = current / item['path']
    try:
        if valid(read(src, item['size']), item):
            os.link(str(src), str(dest))
            return True
    except (OSError, Invalid):
        pass
    return False


def prepare(stage, current, old, new, inbox):
    public = stage / 'public'
    history = stage / 'history'
    public.mkdir()
    history.mkdir()
    for item in new['entries']:
        dest = public / item['path']
        dest.parent.mkdir(parents=True)
        if not old or not reuse(current, item, dest):
            write(dest, obtain(item, inbox))
    if old:
        previous = [old]
        for archive in (current.parent / 'history').glob('*.bin'):
            previous.append(decode(read(archive, MAX_CATALOG)))
        previous.sort(key=lambda cat: cat['serial'], reverse=True)
        newer = new
        seen = [{item['number']} for item in new['entries']]
        for catalog in previous:
            advance(catalog, newer)
            newer = catalog
            retained = False
            for versions, item in zip(seen, catalog['entries']):
                if len(versions) >= KEEP or item['number'] in versions:
                    continue
                dest = public / item['path']
                dest.parent.mkdir(parents=True, exist_ok=True)
                if reuse(current, item, dest):
                    versions.add(item['number'])
                    retained = True
            if retained:
                write(history / (str(catalog['serial']) + '.bin'), catalog['raw'])
    write(public / 'catalog.bin', new['raw'])
    write(public / 'compat.db', new['db'])
    for name, key in [('catalog.json', 'manifest'), ('rules.json', 'mapping')]:
        write(public / name, (json.dumps(new[key], indent=2) + '\n').encode('utf-8'))


def activate(root, stage):
    tmp = stage / 'next'
    os.symlink(os.path.relpath(str(stage / 'public'), str(root)), str(tmp))
    os.replace(str(tmp), str(root / 'current'))


def publish(root, inbox=None, source='auto'):
    snapshots = root / 'snapshots'
    snapshots.mkdir(exist_ok=True)
    require(not snapshots.is_symlink(), 'unexpected snapshots symlink')
    link = root / 'current'
    current = old = None
    if link.is_symlink():
        current = link.resolve()
        require(current.parent.parent == snapshots and current.name == 'public', 'unexpected current link')
        old = decode(read(current / 'catalog.bin', MAX_CATALOG))
    else:
        require(not link.exists(), 'current must be a symlink')
    new = candidate(old, inbox, source)
    stage = Path(tempfile.mkdtemp(prefix='nxb-{}-'.format(new['serial']), dir=str(snapshots)))
    try:
        prepare(stage, current, old, new, inbox)
        activate(root, stage)
    except Exception:
        # A timeout can arrive after replace() committed but before it returned.
        # Never remove the directory now serving live clients.
        if not link.is_symlink() or link.resolve() != stage / 'public':
            shutil.rmtree(str(stage), ignore_errors=True)
        raise
    # Keep one complete prior snapshot for readers with an already resolved path.
    for path in snapshots.iterdir():
        if (path != stage and (not current or path != current.parent) and not path.is_symlink()
                and re.fullmatch(r'nxb-[0-9]+-[a-z0-9_]{8}', path.name)):
            shutil.rmtree(str(path), ignore_errors=True)
    return new


def main():
    os.umask(0o077)
    # Let the scheduled timeout unwind staging before the next refresh.
    def cancel(signum, frame):
        raise Cancelled('synchronization interrupted')
    signal.signal(signal.SIGTERM, cancel)
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--import-dir', type=Path)
    mode.add_argument('--export-dir', type=Path)
    parser.add_argument('--source', choices=['auto', 'api', 'github', 'jsdelivr'], default='auto')
    args = parser.parse_args()
    if args.export_dir:
        result = export(args.export_dir, args.source)
    else:
        import fcntl
        ROOT.mkdir(exist_ok=True, parents=True)
        with (ROOT / '.sync.lock').open('a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            result = publish(ROOT, args.import_dir, args.source)
    print(json.dumps(dict(serial=result['serial'], revision=result['revision'],
                          assets=[item['path'] for item in result['entries']])))


if __name__ == '__main__':
    try:
        main()
    except Exception as exc:
        print('NXBoot sync failed: {}'.format(str(exc) if isinstance(exc, (Invalid, Cancelled))
                                               else type(exc).__name__), file=sys.stderr)
        sys.exit(1)
