"""Generate a private Switch configuration or check a deployed NX Boot mirror."""
import argparse
import configparser
import hashlib
import http.client
import os
from pathlib import Path
import re
import secrets
import ssl
import sys

import sync


def hostname(value):
    """Match the device's DNS-only HTTPS endpoint and fixed server path."""
    labels = value.lower().split('.')
    if (len(labels) < 2 or len('https://' + value + '/nxboot/') >= 192
            or not re.search('[a-z]', labels[-1])
            or any(not re.fullmatch(r'[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?', x) for x in labels)
            or any(value.lower() == d or value.lower().endswith('.' + d)
                   for d in ('github.com', 'githubusercontent.com'))):
        raise ValueError('Expected a DNS name without scheme, port or path')
    return value.lower()


def generate(domain, folder):
    host = hostname(domain)
    token = secrets.token_hex(32)
    digest = hashlib.sha256(token.encode('ascii')).hexdigest()
    config = ('[update]\nsource=custom\ncustom_url=https://{}/nxboot/\n'
              'token={}\nfallback_github=1\nconnect_timeout=12\nretry_count=4\n')
    folder.mkdir(mode=0o700, parents=True, exist_ok=False)
    for name, data in [('config.ini', config.format(host, token)), ('download.sha256', digest + '\n')]:
        fd = os.open(str(folder / name), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, 'wb') as f:
            f.write(data.encode('ascii'))


def request(host, name, token, limit, offset=None):
    headers = {'Accept-Encoding': 'identity', 'User-Agent': 'NXBoot-Mirror-Check'}
    if token:
        headers['Authorization'] = 'Bearer ' + token
    if offset is not None:
        headers['Range'] = 'bytes={}-'.format(offset)
    tls = ssl.create_default_context()
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.maximum_version = ssl.TLSVersion.TLSv1_2
    conn = http.client.HTTPSConnection(host, timeout=40, context=tls)
    try:
        conn.request('GET', '/nxboot/' + name, headers=headers)
        with conn.getresponse() as resp:
            expected = 401 if not token else 200 if offset is None else 206
            if resp.status != expected:
                raise ValueError('{} expected HTTP {}, got {}'.format(name, expected, resp.status))
            if not token:
                return b''
            if resp.getheader('Content-Encoding') is not None:
                raise ValueError('Disable response compression for /nxboot/')
            if offset is not None:
                span = 'bytes {}-{}/{}'.format(offset, offset + limit - 1, offset + limit)
                if resp.getheader('Content-Range') != span:
                    raise ValueError('Incorrect Content-Range')
            body = resp.read(limit + 1)
            if len(body) > limit or resp.getheader('Content-Length') != str(len(body)):
                raise ValueError('Unexpected response size')
            return body
    finally:
        conn.close()


def check(path):
    cfg = configparser.ConfigParser(interpolation=None)
    with path.open(encoding='utf-8-sig') as f:
        cfg.read_file(f)
    section = cfg['update']
    url = re.fullmatch(r'https://([a-zA-Z0-9.-]+)/nxboot/', section['custom_url'])
    token = section['token']
    if not url or not re.fullmatch('[A-Za-z0-9._~-]{24,96}', token):
        raise ValueError('Invalid custom URL or token')
    host = hostname(url.group(1))
    request(host, 'catalog.bin', None, 0)
    catalog = sync.decode(request(host, 'catalog.bin', token, sync.MAX_CATALOG))
    if request(host, 'compat.db', token, sync.MAX_CATALOG) != catalog['db']:
        raise ValueError('Database differs from signed catalog')
    print('Anonymous 401, signed catalog {} and database {} OK'.format(
        catalog['serial'], catalog['revision']))
    for item in catalog['entries']:
        name, size = item['path'], item['size']
        body = request(host, name, token, size)
        if not sync.valid(body, item):
            raise ValueError('SHA-256 or size mismatch for ' + name)
        if request(host, name, token, 1024, size - 1024) != body[-1024:]:
            raise ValueError('Resume failed for ' + name)
        print(name, size, 'bytes, SHA-256 and HTTP 206 OK')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest='mode', required=True)
    init = modes.add_parser('init')
    init.add_argument('domain')
    init.add_argument('folder', type=Path)
    verify = modes.add_parser('check')
    verify.add_argument('config', type=Path)
    args = parser.parse_args()
    try:
        if args.mode == 'init':
            generate(args.domain, args.folder)
            print('Created config.ini for the SD card and download.sha256 for the server.')
        else:
            check(args.config)
    except FileExistsError:
        parser.error('Target exists. Choose a new folder to avoid overwriting credentials.')
    except (OSError, ValueError, KeyError, configparser.Error, http.client.HTTPException) as error:
        # A malformed configuration can include the secret in the exception message.
        message = str(error) if type(error) in (ValueError, sync.Invalid) else type(error).__name__
        sys.exit('Mirror client failed: ' + message)


if __name__ == '__main__':
    main()
