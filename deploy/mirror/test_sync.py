"""Offline tests for sync.py. No outbound requests or production writes."""
import base64
from contextlib import contextmanager
from copy import deepcopy
from hashlib import sha256
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import MagicMock, patch

import sync


def fixture(serial=10, versions=(1, 1, 1), revision=2, db=None):
    """Synthetic catalog and matching assets, with space for the catalog signature."""
    if db is None:
        db = (struct.pack('<4sIII', b'NXD1', revision, 1, 1) +
              struct.pack('<8sII', b'20260101', 0x1000000, 0x1010000) +
              struct.pack('<IIII', 0, 0x1000000, 0x1000000, 0x1010000) + bytes(64))
    raw = struct.pack('<4sIII', b'NXC1', serial, len(db), 3)
    files = {}
    for i, (repo, version) in enumerate(zip(sync.REPOS, versions)):
        major, minor, patchlevel = (version, 0, 0) if isinstance(version, int) else version
        v = '{}.{}.{}'.format(major, minor, patchlevel)
        number = major << 24 | minor << 16 | patchlevel << 8
        name = ['Atmosphere-' + v, 'hekate_ctcaer_' + v + '_Nyx_1.9.5_sc', 'NXBoot-' + v + '-GUI'][i] + '.zip'
        url = 'https://github.com/{}/releases/download/{}{}/{}'.format(repo, 'v' if i else '', v, name)
        data = files[name] = bytes([major, i]) * 32768
        raw += struct.pack('<II32s256s', number, len(data), sha256(data).digest(), url.encode())
    return raw + db + bytes(64), files


@contextmanager
def signed_fixture():
    """Check the distributed DB, then sign both layers with an in-memory test key."""
    db = (Path(__file__).resolve().parents[2] / 'database' / 'compat.db').read_bytes()
    sync.verify(db)
    key = subprocess.check_output(['openssl', 'genpkey', '-algorithm', 'ED25519'])
    public = subprocess.check_output(['openssl', 'pkey', '-pubout', '-outform', 'DER'], input=key)

    def sign(body):
        with tempfile.NamedTemporaryFile() as f:
            f.write(body)
            f.flush()
            signature = subprocess.check_output(
                ['openssl', 'pkeyutl', '-sign', '-rawin', '-inkey', '/dev/stdin', '-in', f.name],
                input=key)
        return body + signature

    raw, files = fixture(versions=((1, 12, 3), (6, 5, 6), (0, 16, 0)), db=sign(db[:-64]))
    with patch.object(sync, 'PUBLISHER', base64.b64encode(public).decode('ascii')):
        yield sign(raw[:-64]), files, sign


class SignatureTest(unittest.TestCase):
    def test_signed_catalog_and_db(self):
        with signed_fixture() as (raw, _, sign):
            data = sync.decode(raw)
            self.assertEqual(data['serial'], 10)
            self.assertEqual(data['db'], raw[904:-64])
            self.assertEqual(len(data['entries']), 3)
            self.assertEqual(data['entries'][2]['url'],
                             'https://github.com/easyworld/NXBoot/releases/download/'
                             'v0.16.0/NXBoot-0.16.0-GUI.zip')
            with self.assertRaisesRegex(sync.Invalid, 'Simplified Chinese'):
                sync.decode(sign(raw[:-64].replace(b'_sc.zip', b'_tc.zip')))
            for payload in (raw, data['db']):
                with self.assertRaises(sync.Invalid):
                    sync.verify(payload[:18] + bytes([payload[18] ^ 1]) + payload[19:])
                with self.assertRaises(sync.Invalid):
                    sync.verify(payload[:-1] + bytes([payload[-1] ^ 1]))
            for src, dst in [(b'github.com', b'github.net'), (b'/NXBoot/', b'/NXToys/')]:
                with self.assertRaisesRegex(sync.Invalid, 'unapproved release URL'):
                    sync.decode(sign(raw[:-64].replace(src, dst)))


class MirrorTest(unittest.TestCase):
    def setUp(self):
        # Synthetic records have all-zero signature fields. No test keys are stored.
        verification = patch.object(sync, 'verify')
        self.verify = verification.start()
        self.addCleanup(verification.stop)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.inbox = self.root / 'inbox'
        self.inbox.mkdir()
        self.raw, self.files = fixture()
        self.old = sync.decode(self.raw)

    def put(self, raw, files):
        (self.inbox / 'catalog.bin').write_bytes(raw)
        for name, body in files.items():
            target = self.inbox / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(body)

    def test_both_original_signed_blobs_verified(self):
        self.assertEqual([call[0][0] for call in self.verify.call_args_list],
                         [self.raw, self.raw[904:-64]])

    def test_header_repo_version_and_filename_checks(self):
        for bad in (self.raw[:-1], self.raw + bytes(6000),
                    self.raw.replace(b'NXC1', b'NXC2'), self.raw.replace(b'NXD1', b'NXD2'),
                    self.raw.replace(b'github.com', b'github.net'),
                    self.raw.replace(b'Atmosphere-NX', b'example-org42'),
                    self.raw.replace(b'NXBoot-1', b'NXBoot-2'),
                    self.raw.replace(b'Atmosphere-1', b'../../../z-1'),
                    self.raw.replace(b'v1.0.0/', b'v1.0.1/')):
            with self.assertRaises(sync.Invalid):
                sync.decode(bad)

    def test_rollback_and_equal_version_mutation(self):
        new = sync.decode(fixture(11, (1, 2, 1), 3)[0])
        sync.advance(self.old, new)
        sync.advance(new, new)
        for bad in [self.old, sync.decode(fixture(12, (1, 1, 1), 3)[0]),
                    sync.decode(fixture(12, (1, 2, 1), 2)[0]),
                    sync.decode(fixture(11, (2, 2, 1), 3)[0])]:
            with self.assertRaises(sync.Invalid):
                sync.advance(new, bad)
        for field in ['digest', 'url', 'size']:
            changed = deepcopy(new)
            changed['entries'][0][field] = None
            with self.assertRaises(sync.Invalid):
                sync.advance(new, changed)
        changed = deepcopy(new)
        changed['db'] = b'changed'
        with self.assertRaises(sync.Invalid):
            sync.advance(new, changed)

    def test_release_versions_and_historical_resume(self):
        old = current = None
        for i, versions in enumerate([(1, 1, 1), (1, 2, 1), (1, 2, 2), (1, 2, 3),
                                      (1, 2, 4), (2, 2, 4), (2, 2, 4)]):
            raw, files = fixture(10 + i, versions)
            self.put(raw, files)
            item = sync.candidate(old, self.inbox, 'auto')
            stage = self.root / str(i)
            stage.mkdir()
            sync.prepare(stage, current, old, item, self.inbox)
            old, current = item, stage / 'public'
            self.assertEqual((current / 'catalog.bin').read_bytes(), raw)
            self.assertEqual((current / 'compat.db').read_bytes(), raw[904:-64])
            self.assertEqual(json.loads((current / 'catalog.json').read_text())['serial'], 10+i)
            for entry in item['entries']:
                self.assertEqual((current / entry['path']).read_bytes(), files[entry['name']])
        self.assertEqual(sorted(p.parent.name for p in current.glob('nxboot/*/*.zip')),
                         ['2.0.0', '3.0.0', '4.0.0'])
        for family in ('atmosphere', 'hekate'):
            self.assertEqual(sorted(p.parent.name for p in current.glob(family + '/*/*.zip')),
                             ['1.0.0', '2.0.0'])
        self.assertFalse(list(current.glob('history/*')))

    def test_hash_and_size_failures_never_publish(self):
        name = list(self.files)[-1]
        for bad in [bytes(65536), bytes(65537), bytes(65535)]:
            self.put(self.raw, dict(self.files, **{name: bad}))
            with patch.object(sync, 'fetch') as network, patch.object(sync, 'activate') as activate:
                with self.assertRaises(sync.Invalid):
                    sync.publish(self.root, self.inbox)
                network.assert_not_called()
                activate.assert_not_called()
            self.assertEqual(list((self.root / 'snapshots').iterdir()), [])

    def test_offline_mirror_paths(self):
        self.put(self.raw, {item['path']: self.files[item['name']] for item in self.old['entries']})
        with patch.object(sync, 'fetch') as network:
            for item in self.old['entries']:
                self.assertEqual(sync.obtain(item, self.inbox), self.files[item['name']])
            network.assert_not_called()

    def test_release_api_retry(self):
        item = self.old['entries'][1]
        base = 'https://api.github.com/repos/easyworld/hekate/releases/'
        tag = item['url'].split('/')[-2]
        asset = dict(id=91, name=item['name'], size=item['size'])
        metadata = json.dumps(dict(tag_name=tag, assets=[asset])).encode()
        data = self.files[item['name']]
        with patch.object(sync, 'fetch', side_effect=[OSError(), metadata, data]) as fetch:
            self.assertEqual(sync.obtain(item, None), data)
            self.assertEqual(fetch.call_args_list[1][0][0], base + 'tags/' + tag)
            fetch.assert_called_with(base + 'assets/91', len(data), asset=True, api=True)
        with patch.object(sync, 'fetch', side_effect=[OSError(), metadata, bytes(len(data))]):
            with self.assertRaises(sync.Invalid):
                sync.obtain(item, None)
        asset['name'] = 'other.zip'
        with patch.object(sync, 'fetch', return_value=json.dumps(dict(tag_name=tag, assets=[asset]))):
            with self.assertRaises(sync.Invalid):
                sync.api_asset(item)

    def test_online_export_and_fallback(self):
        out = self.root / 'export'
        sequence = [OSError('offline'), b'corrupt', self.raw]
        sequence.extend(self.files[item['name']] for item in self.old['entries'])
        with patch.object(sync, 'fetch', side_effect=sequence) as fetch:
            data = sync.export(out, 'auto')
            self.assertEqual([call[0][0] for call in fetch.call_args_list[:3]],
                             [sync.SOURCES[x] for x in ('api', 'github', 'jsdelivr')])
        self.assertEqual((out / 'catalog.bin').read_bytes(), self.raw)
        for item in data['entries']:
            self.assertEqual((out / item['name']).read_bytes(), self.files[item['name']])

    @unittest.skipUnless(os.name == 'posix', 'deployment uses POSIX symlink replacement')
    def test_stop_immediately_after_commit_keeps_live_files(self):
        self.put(self.raw, self.files)
        replace = os.replace

        def commit_then_stop(source, destination):
            replace(source, destination)
            raise sync.Cancelled()

        with patch.object(os, 'replace', side_effect=commit_then_stop):
            with self.assertRaises(sync.Cancelled):
                sync.publish(self.root, self.inbox)
        self.assertEqual((self.root / 'current' / 'catalog.bin').read_bytes(), self.raw)

    @unittest.skipUnless(os.name == 'posix', 'deployment uses POSIX symlink replacement')
    def test_atomic_switch_and_interrupted_refresh(self):
        self.put(self.raw, self.files)
        sync.publish(self.root, self.inbox)
        link = self.root / 'current'
        self.assertTrue(link.is_symlink())
        previous = link.resolve()
        raw, files = fixture(11, (2, 1, 1))
        self.put(raw, files)
        with patch.object(os, 'replace', side_effect=OSError('interrupted')):
            with self.assertRaises(OSError):
                sync.publish(self.root, self.inbox)
        self.assertEqual(link.resolve(), previous)
        self.assertEqual((link / 'catalog.bin').read_bytes(), self.raw)
        sync.publish(self.root, self.inbox)
        self.assertNotEqual(link.resolve(), previous)
        self.assertEqual((link / 'catalog.bin').read_bytes(), raw)
        self.assertEqual((previous / 'catalog.bin').read_bytes(), self.raw)
        self.put(self.raw, self.files)
        with self.assertRaises(sync.Invalid):
            sync.publish(self.root, self.inbox)
        self.assertEqual((link / 'catalog.bin').read_bytes(), raw)


class FetchTest(unittest.TestCase):
    @staticmethod
    def response(status=200, body=b'abc', **headers):
        resp = MagicMock()
        resp.status = status
        resp.read.return_value = body
        resp.getheader.side_effect = headers.get
        return resp

    def call(self, responses, asset):
        with patch.object(sync.http.client, 'HTTPSConnection') as ctor:
            conn = ctor.return_value
            conn.getresponse.return_value.__enter__.side_effect = responses
            url = 'https://github.com/download' if asset else sync.SOURCES['api']
            body = sync.fetch(url, 3, asset)
            if not asset:
                self.assertEqual(conn.request.call_args[1]['headers']['Accept'],
                                 'application/vnd.github.raw+json')
            return body

    def test_restricted_redirect(self):
        origin = 'https://release-assets.githubusercontent.com/github-production-release-asset/123?id=1'
        redirect = self.response(302, Location=origin)
        self.assertEqual(self.call([redirect, self.response()], True), b'abc')
        for url in (origin.replace('https://', 'http://'), origin.replace('.com/', '.com.invalid/'),
                    origin.replace('://', '://user@'), origin.replace('asset/', 'other/'),
                    origin + '#fragment', 'https://127.0.0.1/', '/relative'):
            with self.assertRaises(sync.Invalid):
                self.call([self.response(302, Location=url)], True)
        with self.assertRaises(sync.Invalid):
            self.call([redirect], False)
        with self.assertRaises(sync.Invalid):
            self.call([redirect, redirect], True)

    def test_upstream_response_bounds(self):
        self.assertEqual(self.call([self.response()], False), b'abc')
        for resp in (self.response(206), self.response(body=b'abcd'),
                     self.response(**{'Content-Range': 'bytes 1-3/4'}),
                     self.response(**{'Content-Encoding': 'gzip'}),
                     self.response(**{'Content-Length': '2'}),
                     self.response(**{'Content-Length': '2, 3'})):
            with self.assertRaises(sync.Invalid):
                self.call([resp], False)


if __name__ == '__main__':
    unittest.main()
