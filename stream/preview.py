"""Decode the tiled buffers produced by the simulator."""
from pathlib import Path
from PIL import Image
import numpy as np
y,x=np.ogrid[:1080,:1920]
a=x%512;b=y%128
s=(y//128)*128*1920+(x//512)*65536+((a&3)|((b&7)<<2)|((a&4)<<3)|(((a^b)&24)<<3)|(((a>>6^b>>5)&1)<<8)|(((a>>5^b>>6)&1)<<9)|((b&8)<<7)|((a&16)<<7)|((b&64)<<6)|((a&448)<<7))
for f in Path('.').glob('qa-*.raw'):
    im=Image.fromarray(np.fromfile(f,'u1').reshape(-1,4)[s]).convert('RGB')
    im.save('Onyx-'+f.stem[3:]+'.png')
