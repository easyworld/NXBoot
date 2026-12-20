"""python3 sign9.py manifest.json /secure/path/private.pem output.db [gui/public9.h]"""
import sys,struct,json,subprocess as sp,tempfile
from pathlib import Path
m=json.loads(Path(sys.argv[1]).read_text())
def v(s):
 a,b,c=map(int,s.split('.'));return int.from_bytes(bytes([a,b,c,0]),'big')
rows=m['builds'];rules=m['components']
assert len(rows)<=96 and len(rules)<=128 and 0<m['revision']<2**31
p=struct.pack('<4sIII',b'NXD1',m['revision'],len(rows),len(rules))
for d,lo,hi in rows:
 assert len(d)==8 and d.isdigit() and v(lo)<=v(hi)
 p+=struct.pack('<8sII',d.encode(),v(lo),v(hi))
for name,version,low,high in rules:
 p+=struct.pack('<IIII',['Atmosphere','Hekate'].index(name),v(version),v(low),v(high))
with tempfile.TemporaryDirectory() as tmp:
 f=Path(tmp)/'manifest';f.write_bytes(p)
 sig=sp.check_output(['openssl','pkeyutl','-sign','-rawin','-inkey',sys.argv[2],'-in',str(f)])
 assert len(sig)==64
 Path(sys.argv[3]).write_bytes(p+sig)
 if len(sys.argv)>4:
  pub=sp.check_output(['openssl','pkey','-in',sys.argv[2],'-pubout','-outform','DER'])[-32:]
  def c(name,b):return 'static const unsigned char '+name+'[]={'+','.join(map(str,b))+'};\n'
  Path(sys.argv[4]).write_text(c('publisher9',pub)+c('fallback9',p))
