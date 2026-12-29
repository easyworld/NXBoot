"""Build the two NX Boot release ZIPs from an explicit allowlist of SD files."""
from hashlib import sha256
from pathlib import Path
import ast
import re
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / 'dist'
REPO = 'easyworld/NXBoot'
GUI = 'nxboot/gui.bin'
SD = ['bootloader/payloads/NXBoot.bin', GUI, 'nxboot/compat.db', 'nxboot/config.example.ini']


def release_version():
    code = (ROOT / 'hw/gui/launcher.c').read_text(encoding='utf-8')
    version, = re.findall(r'NX Boot +/ +(\d+\.\d+\.\d+)"', code)
    number, = re.findall(r'#define SELFVER 0x([0-9a-f]+)u', code)
    if bytes(map(int, version.split('.'))) + b'\0' != int(number, 16).to_bytes(4, 'big'):
        raise ValueError('Launcher version does not match the updater')
    tree = ast.parse((ROOT / 'deploy/mirror/sync.py').read_text(encoding='utf-8'))
    repos, = [ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
              and any(isinstance(t, ast.Name) and t.id == 'REPOS' for t in n.targets)]
    urls = re.findall(r'"https://github.com/(easyworld/[^/]+)/releases/download/"',
                      (ROOT / 'download.c').read_text(encoding='utf-8'))
    if urls != ['easyworld/hekate', REPO] or list(repos[1:]) != urls:
        raise ValueError('Client and mirror must use the official release repository')
    return version


def package(suffix, names):
    dest = DIST / ('NXBoot-' + release_version() + '-' + suffix + '.zip')
    with ZipFile(dest, 'w') as archive:
        for name in names:
            data = (DIST / name).read_bytes()
            if not data:
                raise ValueError('Empty build artifact: ' + name)
            info = ZipInfo(name)
            info.create_system = 0  # FAT, independent of the build host
            archive.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=6)
    with ZipFile(dest) as archive:
        if archive.namelist() != names or archive.testzip():
            raise ValueError('Invalid release ZIP')
    print(sha256(dest.read_bytes()).hexdigest(), dest.name)


if __name__ == '__main__':
    for src, dst in [('database/compat.db', SD[2]), ('config.example.ini', SD[3])]:
        if (ROOT / src).read_bytes() != (DIST / dst).read_bytes():
            raise ValueError('Use the public build inputs for ' + dst)
    gui = (DIST / GUI).read_bytes()
    if gui[20:24] != b'NX23' or gui[24:28][::-1] != bytes(map(int, release_version().split('.'))) + b'\0':
        raise ValueError('Unexpected GUI header or version')
    package('SD', SD)
    package('GUI', [GUI])
    revision, = re.findall(rb'\r\ncommit=([0-9a-f]{12}(?:-dirty)?|unknown)\r\n', gui)
    files = [*SD, *('NXBoot-' + release_version() + '-' + t + '.zip' for t in ('GUI', 'SD'))]
    lines = ['# commit=' + revision.decode('ascii'), '# gui_bytes=' + str(len(gui))]
    lines.extend(sha256((DIST / n).read_bytes()).hexdigest() + '  ' + n for n in files)
    (DIST / 'SHA256SUMS.txt').write_bytes(('\n'.join(lines)+'\n').encode('ascii'))
