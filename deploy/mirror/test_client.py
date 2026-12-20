import configparser
import contextlib
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import client


class ClientTest(unittest.TestCase):
    def test_generate_and_refuse_overwrite(self):
        with tempfile.TemporaryDirectory() as base:
            folder = Path(base) / 'private'
            client.generate('Mirror.Example.org', folder)
            cfg = configparser.ConfigParser()
            cfg.read(str(folder / 'config.ini'))
            section = cfg['update']
            self.assertEqual(section['custom_url'], 'https://mirror.example.org/nxboot/')
            self.assertEqual(section['source'], 'custom')
            self.assertEqual(section['fallback_github'], '1')
            digest = hashlib.sha256(section['token'].encode('ascii')).hexdigest()
            self.assertEqual(digest, (folder / 'download.sha256').read_text().strip())
            with self.assertRaises(FileExistsError):
                client.generate('mirror.example.org', folder)

    def test_endpoint_restrictions(self):
        for host in ['192.0.2.1', 'localhost', 'mirror.example.org:443', 'a..org', 'a.b/p',
                     'https://mirror.example.org/', 'u@mirror.example.org', 'a.github.com',
                     'raw.githubusercontent.com', 'example.org\nkey=wrong']:
            with self.assertRaises(ValueError):
                client.hostname(host)

    def test_check_uses_signed_file_paths_and_resumes(self):
        fixture = Path(__file__).resolve().parent / 'fixtures/catalog-v10.bin'
        signed = fixture.read_bytes()
        entries = client.sync.decode(signed)['entries']
        with tempfile.TemporaryDirectory() as base:
            folder = Path(base) / 'private'
            client.generate('mirror.example.org', folder)
            replies = [b'', signed, signed[904:-64]]
            for _ in entries:
                replies.extend([bytes(1024), bytes(1024)])
            with patch.object(client, 'request', side_effect=replies) as call, \
                    patch.object(client.sync, 'valid', return_value=True), \
                    contextlib.redirect_stdout(io.StringIO()):
                client.check(folder / 'config.ini')
            self.assertEqual(len(call.call_args_list), 9)
            self.assertIsNone(call.call_args_list[0][0][2])
            for index, entry in enumerate(entries):
                resume = call.call_args_list[4 + index * 2][0]
                self.assertEqual(resume[1], entry['path'])
                self.assertEqual(resume[-1], entry['size'] - 1024)


if __name__ == '__main__':
    unittest.main()
