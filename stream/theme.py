from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import json,struct
layers=json.loads(Path("layout.json").read_text())
assert len(layers)==46
# Pack the scene table in front of the artwork. See load_ui in theme.h.
art=Path('ui.bin').read_bytes()
RECORD=4*(7+48*4)
data=24+RECORD*len(layers)
table=b''
end=0
for off,n,x,y,w,h,count,boxes in layers:
    assert off==end and x+w<=1920 and y+h<=1080 and 0<count<=48 and n<=750000 and len(boxes)==count
    end=off+4*n
    for a,b,c,d in boxes:assert 0<=a<a+c<=1920 and 0<=b<b+d<=1080
    flat=[v for box in boxes for v in box]
    table+=struct.pack('<199i',data+off,n,x,y,w,h,count,*flat,*[0]*(192-len(flat)))
assert end==len(art) and len(table)==RECORD*len(layers)
Path('ui2.bin').write_bytes(struct.pack('<8s4I',b'ONYXUI2',len(layers),RECORD,data,data+len(art))+table+art)
with open('layout.h','w') as f:
    print('enum { UI_SCENES=%d };'%len(layers),file=f)
    # Inter matches the artwork. DejaVu Sans is the fallback.
    def font_file(name,fallback):
        found=sorted(p for p in Path('/usr/share/fonts').rglob('Inter-'+name+'.*') if p.suffix in ('.otf','.ttf'))
        return str(found[0] if found else '/usr/share/fonts/truetype/dejavu/'+fallback+'.ttf')
    for size in (13,18,24):
        name=font_file('Medium','DejaVuSans') if size==18 else font_file('Bold','DejaVuSans-Bold')
        print('font',size,name)
        face=ImageFont.truetype(name,size,layout_engine=ImageFont.Layout.BASIC)
        print('static const Letter font%d[]={'%size,file=f)
        for i in list(range(32,384))+list(range(1024,1120)):
            char='?' if 127<=i<160 else chr(i)
            w=min(32,max(face.getbbox(char)[2],round(face.getlength(char))))
            im=Image.new('L',(w,32))
            ImageDraw.Draw(im).text((1,16),char,font=face,fill=255,anchor='lm')
            print('{%d,{'%w+','.join(map(str,im.tobytes()))+'}},',file=f)
        print('};',file=f)
    # One large size for subtitles and headings, scaled when it is drawn. Two pixels per byte.
    face=ImageFont.truetype(font_file('Bold','DejaVuSans-Bold'),56,layout_engine=ImageFont.Layout.BASIC)
    print('static const BigLetter big_font[]={',file=f)
    for i in list(range(32,384))+list(range(1024,1120)):
        char='?' if 127<=i<160 else chr(i)
        w=min(64,max(1,round(face.getlength(char))))
        im=Image.new('L',(64,72))
        ImageDraw.Draw(im).text((0,36),char,font=face,fill=255,anchor='lm')
        v=[(x+8)//17 for x in im.tobytes()]
        print('{%d,{'%w+','.join(str(v[k]|v[k+1]<<4) for k in range(0,len(v),2))+'}},',file=f)
    print('};',file=f)
