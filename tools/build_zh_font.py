"""Run in hw/gui with Pillow and a copy of NotoSansCJKsc-Medium.otf."""
import sys,re
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
files=[Path(name+'.c') for name in ['launcher','gui_theme','gui_wifi','db9','update7']]
files.extend(Path('.').glob('*23*.[ch]'))
letters=sorted({c for name in files for c in name.read_text(encoding='utf-8') if '\u3000'<=c<='\uffef'})
out=['#include "gui_fonts.h"','static const uint32_t codes[]={'+','.join(str(ord(c)) for c in letters)+',0};']
for px,h in [(20,25),(25,32),(30,38)]:
 font=ImageFont.truetype(sys.argv[1],px)
 data=bytearray()
 desc=[]
 for c in letters:
  w=px+px%2
  im=Image.new('L',(w,h))
  ImageDraw.Draw(im).text((w//2,(h-px)//2+int(px*.86)),c,font=font,anchor="ms",fill=255)
  assert im.getbbox(),c
  desc.append('{.w_px=%d,.glyph_index=%d}'%(w,len(data)))
  b=im.tobytes()
  data.extend((b[i]&240)|(b[i+1]>>4) for i in range(0,len(b),2))
 out+=['static const uint8_t pix%d[]={'%px]
 out.extend(','.join(map(str,data[i:i+64]))+',' for i in range(0,len(data),64))
 out+=['};','static const lv_font_glyph_dsc_t d%d[]={'%px+',\n'.join(desc)+'};',
 f'''static lv_font_t zh{px}={{
  .unicode_first=0x3000,.unicode_last=0xffef,.h_px={h},
  .glyph_bitmap=pix{px},.glyph_dsc=d{px},.glyph_cnt={len(letters)},
  .unicode_list=codes,.get_bitmap=lv_font_get_bitmap_sparse,
  .get_width=lv_font_get_width_sparse,.bpp=4
 }};''']
out+=['void nx_cjk_init(void){']+['lv_font_add(&zh%d,&gui_font_%d);'%(i,i) for i in [20,25,30]]+['}']
Path('zh11.c').write_text('\n'.join(out)+'\n',encoding='ascii',newline='\n')
print('Noto CJK subset',len(letters))
