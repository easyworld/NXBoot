"""Pack just the GUI glyphs needed before SD access into the RCM payload."""
from pathlib import Path
import re
import sys

labels = {
    'no_card': '未检测到存储卡',
    'mount_failed': '无法打开存储卡',
    'missing': '未找到界面文件',
    'read_failed': '界面文件读取失败',
    'invalid': '界面文件无效',
    'returned': '界面启动失败',
    'card_help': '请检查存储卡后重试',
    'file_help': '请重新安装以下文件',
    'retry': '重试',
    'diagnostics': '硬件检测',
}


def main(font, output):
    source = font.read_text(encoding='utf-8')

    def array(name):
        body = source.split(name + '[]={', 1)[1].split('}', 1)[0]
        return list(map(int, re.findall('[0-9]+', body)))

    codes = array('codes')
    pixels = array('pix25')
    # zh25 has 26 x 32 pixels per glyph, two 4-bit samples per byte.
    if len(pixels) != codes.index(0) * 416:
        raise ValueError('unexpected zh25 font layout')
    chars = sorted(set(''.join(labels.values())))
    if len(chars) >= 255:
        raise ValueError('boot text alphabet is too large')
    lines = ['static const u8 boot_glyphs[][208] = {']
    for ch in chars:
        if ord(ch) not in codes:
            raise ValueError('missing boot glyph ' + ch)
        start = codes.index(ord(ch)) * 416
        # Retain four coverage levels to fit the loader's IRAM budget.
        data = [(a & 0xc0) | ((a & 0x0c) << 2) | ((b & 0xc0) >> 4) | ((b & 0x0c) >> 2)
                for a, b in zip(pixels[start:start+416:2], pixels[start+1:start+416:2])]
        lines.append('{' + ','.join(map(str, data)) + '},')
    lines.append('};')
    for key, label in labels.items():
        indices = [str(chars.index(ch) + 1) for ch in label]
        lines.append('static const u8 text_' + key + '[] = {' + ','.join(indices) + ',0};')
    output.write_text('\n'.join(lines) + '\n', encoding='ascii')


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
