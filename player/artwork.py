from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import subprocess
def font(size,bold=True):
    return ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans'+('-Bold' if bold else '')+'.ttf',size)
mint='#56e2cc'
im=Image.new('RGB',(512,512),'#0c1425')
d=ImageDraw.Draw(im)
d.rounded_rectangle((56,56,456,456),radius=110,outline=mint,width=24)
d.polygon([(227,112),(227,201),(303,157)],fill=mint)
d.text((256,264),'ONYX',anchor='mm',font=font(92),fill='white')
d.text((256,348),'L O C A L',anchor='mm',font=font(31),fill=mint)
im.save('icon0.png')
with open('art.h','w') as f:
    def label(name,s,size,bold=True):
        face=font(size,bold)
        x,y,x1,y1=face.getbbox(s)
        im=Image.new('1',(x1-x,46 if name[2:].isdigit() else y1-y))
        ImageDraw.Draw(im).text((-x,0 if name[2:].isdigit() else -y),s,font=face,fill=1)
        if name[2:].isdigit(): assert im.width<42
        print(f'static const unsigned char p_{name}[]={{'+','.join(map(str,im.tobytes()))+'};',file=f)
        print(f'static const Label {name}={{{im.width},{im.height},p_{name}}};',file=f)
    for n,s,z in [('brand','ONYX    /    LOCAL     0.1',32),('head','Your videos',76),
                  ('guide','D-pad or left stick to select     /     X to play     /     Square to mark a favourite',32),
                  ('hint','L1 / R1  Pages       X  Pause or resume       Left / Right  Skip 10s       Circle  Back',29),
                  ('missing','No files found. Add media/01.mpg to the title folder.',32),
                  ('bad','Playback failed. Use MPEG-1 video and 48 kHz MP2 audio.',32),
                  ('mute','Audio unavailable. Playing video only.',28),
                  ('pauseLabel','Paused     /     X to resume     /     Circle to return',30),
                  ('quit','Close Onyx?',66),('choice','X   Close          Circle   Resume',38),
                  ('empty','Empty',26),('lost','Controller disconnected',32)]:
        label(n,s,z)
    for i in range(32,127):label('ch'+str(i),chr(i),34)
    print('static const Label *glyphs[]={'+','.join('&ch'+str(i) for i in range(32,127))+'};',file=f)
media=Path('out/ONYX01777/media')
(media/'titles.txt').write_text('Orbit  /  Onyx short film\n')
# Original short with an animated orbit and an eight-note stereo motif.
import math
cmd=['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','640x360','-r','25','-i','-',
     '-f','lavfi','-i','aevalsrc=0.075*sin(2*PI*(220+55*mod(floor(t*2)\\,4))*t)*sin(2*PI*t)^2:s=48000:d=12',
     '-c:v','mpeg1video','-q:v','3','-g','12','-bf','0','-pix_fmt','yuv420p','-threads','1',
     '-c:a','mp2','-b:a','192k','-ac','2','-ar','48000','-f','mpeg',str(media/'01.mpg')]
proc=subprocess.Popen(cmd,stdin=subprocess.PIPE)
face=font(28)
for i in range(300):
    im=Image.new('RGB',(640,360),'#0c1425')
    d=ImageDraw.Draw(im)
    for k in range(65):
        x,y=(k*251-i//3)%640,(k*83)%360
        d.point((x,y),fill='#95aab8')
    for j in range(3):
        a=2*math.pi*i/300*(j+1)+j*2
        r=72+j*37
        d.ellipse((320-r,180-r,320+r,180+r),outline='#314158',width=1)
        x,y=320+r*math.cos(a),180+r*math.sin(a)
        d.ellipse((x-8,y-8,x+8,y+8),fill=[mint,'#ffc460','#a998ff'][j])
    d.text((320,180),'ONYX',anchor='mm',font=face,fill='white')
    proc.stdin.write(im.tobytes())
proc.stdin.close()
assert proc.wait()==0
