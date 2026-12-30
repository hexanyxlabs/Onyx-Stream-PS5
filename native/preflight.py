"""Check basic local archive structure only."""
import sys,json,zipfile,re
from pathlib import Path
from PIL import Image
def require(ok,why):
 if not ok: raise SystemExit(why)
meta=json.loads(Path(sys.argv[2] if len(sys.argv)>2 else 'sce_sys/param.json').read_text())
title=meta['titleId']
require(re.fullmatch('[A-Z]{4}[0-9]{5}',title) and not title.startswith(('CUSA','NPXS')),'Title ID')
require(re.fullmatch(r'\d{2}\.\d{3}\.\d{3}',meta['contentVersion']),'Version')
with zipfile.ZipFile(sys.argv[1]) as z:
 names=z.namelist()
 require(len(names)==len(set(names)) and all(n.startswith(title+'/') and '..' not in n.split('/') and '\\' not in n for n in names),'Unexpected archive structure')
 for name in ('eboot.bin','sce_sys/param.json','sce_sys/icon0.png'):
  require(title+'/'+name in names and z.getinfo(title+'/'+name).file_size>0,name)
 data=json.loads(z.read(title+'/sce_sys/param.json'))
 require(all(data.get(k)==meta[k] for k in ('titleId','contentVersion')),'Metadata mismatch')
 icon=z.getinfo(title+'/sce_sys/icon0.png')
 require(icon.file_size<=2097152,'Icon too large')
 with Image.open(z.open(icon)) as img:
  require(img.format=='PNG' and img.size==(512,512),'Icon')
  img.verify()
 print('Archive layout passed. Execution, licensing and store eligibility are unverified.')
