"""Loopback-only test server with generated media and dummy login values."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import json,re,subprocess,threading,time
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from PIL import Image
from pathlib import Path
from urllib.parse import urlparse,parse_qs
from tempfile import TemporaryDirectory
def pictures():
    """Red above blue in all common formats, plus files that must be refused."""
    im=Image.new('RGB',(60,80),(200,30,40));im.paste((20,40,190),(0,40,60,80))
    out={}
    def add(name,image,kind,**options):
        f=BytesIO();image.save(f,kind,**options);out[name]=f.getvalue()
    add('rgb.png',im,'PNG');add('rgba.png',im.convert('RGBA'),'PNG')
    add('palette.png',im.convert('P',palette=Image.ADAPTIVE,colors=200),'PNG',bits=8)
    add('palette2.png',im.convert('P',palette=Image.ADAPTIVE,colors=2),'PNG',bits=1)
    add('gray.png',Image.new('L',(50,50),90),'PNG');add('gray.jpg',Image.new('L',(50,50),90),'JPEG')
    add('420.jpg',im,'JPEG',quality=92);add('444.jpg',im,'JPEG',quality=92,subsampling=0)
    add('progressive.jpg',im,'JPEG',quality=92,progressive=True)
    add('lossy.webp',im,'WEBP',quality=92);add('lossless.webp',im,'WEBP',lossless=True)
    add('alpha.webp',im.convert('RGBA'),'WEBP',quality=92,exact=True)
    logo=Image.new('RGBA',(300,300),(0,0,0,0));logo.paste((250,200,0,255),(30,30,270,270));add('logo.png',logo,'PNG')
    import struct,zlib
    def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    def png(depth,color,rows,parts=1,lace=0):
        z=zlib.compress(rows,9);cut=[z[i*len(z)//parts:(i+1)*len(z)//parts] for i in range(parts)]
        return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',60,80,depth,color,0,0,lace))+b''.join(chunk(b'IDAT',x) for x in cut)+chunk(b'IEND',b'')
    red,blue=(200,30,40),(20,40,190)
    out['deep.png']=png(16,2,b''.join(b'\0'+b''.join(bytes((c,7)) for c in (red if y<40 else blue))*60 for y in range(80)))
    plain=b''.join(b'\0'+bytes(red if y<40 else blue)*60 for y in range(80))
    out['split.png']=png(8,2,plain,parts=9);out['interlaced.png']=png(8,2,plain,lace=1)
    out['text.png']=b'<html>not a picture, but long enough to look like one</html>'
    return out
def playlist(base):
    rows=['#EXTM3U','#EXTINF:-1 tvg-id="a" tvg-logo="'+base+'/pic/logo.png" group-title="News, local",Channel One',base+'/live/1.ts']
    kinds=['rgb.png','420.jpg','lossy.webp','alpha.webp','text.png','nothing.png','progressive.jpg']
    for i in range(25):
        rows+=['#EXTINF:-1 tvg-logo="'+base+'/pic/'+kinds[i%7]+'?'+str(i)+'" group-title="'+('Films' if i<20 else 'Classics')+'",Film number '+str(i+1),base+'/movie/'+str(i)+'.mp4']
    show='#EXTINF:-1 tvg-logo="'+base+'/pic/444.jpg" group-title="Series",'
    for name in ('Harbour Lights S01 E02','Harbour Lights S01 E01 - Arrival','Harbour Lights S01E10','Harbour Lights - S02 E01','Harbour Lights S02 E02','Standalone','Other Show S1 E1','Other Show S1 E2'):
        rows+=[show+name,base+'/series/'+str(len(rows))+'.mp4']
    rows+=[show.replace('Series','Kids')+x for x in ('Harbour Lights S01 E01',)]+[base+'/series/900.mp4']
    rows+=['#EXTINF:-1,Radio',base+'/radio/1']
    return '\n'.join(rows).encode()
def big(base,count):
    return ('#EXTM3U\n'+''.join('#EXTINF:-1 tvg-logo="http://pictures.example/%d.png" group-title="Group %d",Entry %d S01 E%02d\n%s/%s/user/password/%d.mkv\n'%(i,i//200,i//10,i%10+1,base,'series' if i>50000 else 'movie',i) for i in range(count))).encode()
def read_qr(size,cells):
    """Independent reader: format bits, mask, zigzag, checksum and text."""
    m=[[int(cells[y*size+x]) for x in range(size)] for y in range(size)]
    exp=[1]
    for _ in range(254):v=exp[-1]*2;exp.append(v^0x11d if v>255 else v)
    log={v:i for i,v in enumerate(exp)}
    times=lambda a,b:0 if not a or not b else exp[(log[a]+log[b])%255]
    finder=['1111111','1000001','1011101','1011101','1011101','1000001','1111111']
    for x0,y0 in ((0,0),(size-7,0),(0,size-7)):
        assert [''.join(map(str,m[y0+j][x0:x0+7])) for j in range(7)]==finder
    first=[m[8][0],m[8][1],m[8][2],m[8][3],m[8][4],m[8][5],m[8][7],m[8][8],m[7][8],m[5][8],m[4][8],m[3][8],m[2][8],m[1][8],m[0][8]]
    second=[m[size-1-i][8] for i in range(7)]+[m[8][size-8+i] for i in range(8)]
    assert first==second and m[size-8][8]==1
    value=int(''.join(map(str,first)),2)^0b101010000010010
    rest=value
    for i in range(14,9,-1):
        if rest>>i&1:rest^=0b10100110111<<(i-10)
    assert rest==0 and value>>13==1                              # valid, level L
    mask=value>>10&7;version=(size-17)//4
    flip=[lambda i,j:(i+j)%2==0,lambda i,j:i%2==0,lambda i,j:j%3==0,lambda i,j:(i+j)%3==0,lambda i,j:(i//2+j//3)%2==0,
          lambda i,j:i*j%2+i*j%3==0,lambda i,j:(i*j%2+i*j%3)%2==0,lambda i,j:((i+j)%2+i*j%3)%2==0][mask]
    def reserved(i,j):
        return i==6 or j==6 or (i<9 and (j<9 or j>=size-8)) or (i>=size-8 and j<9) or (version>1 and abs(i-(size-7))<3 and abs(j-(size-7))<3)
    bits=[];up=True;col=size-1
    while col>0:
        if col==6:col-=1
        for i in (range(size-1,-1,-1) if up else range(size)):
            for j in (col,col-1):
                if not reserved(i,j):bits.append(m[i][j]^int(flip(i,j)))
        up=not up;col-=2
    total,check=[(26,7),(44,10),(70,15),(100,20),(134,26)][version-1]
    words=[int(''.join(map(str,bits[8*k:8*k+8])),2) for k in range(total)]
    for k in range(check):
        s=0
        for w in words:s=times(s,exp[k])^w
        assert s==0
    stream=''.join(format(w,'08b') for w in words)
    assert stream[:4]=='0100';n=int(stream[4:12],2)
    return bytes(int(stream[12+8*k:20+8*k],2) for k in range(n)).decode()
def xtream(base,params):
    """Answers of an Xtream server, with the oddities of real ones."""
    user,password,action=(params.get(k,[''])[0] for k in ('username','password','action'))
    if password!='x&y':return {'user_info':{'auth':0}}
    if not action:
        if user=='closed':return {'user_info':{'auth':1,'status':'Expired'}}
        return {'user_info':{'username':user,'auth':'1' if user=='many' else 1,'status':'Active','allowed_output_formats':['ts']},'server_info':{'url':'x'}}
    if user=='slow' and action=='get_live_streams':time.sleep(9)
    if user=='partly' and action=='get_vod_streams':return None
    many=user=='many'
    if action.endswith('_categories'):
        kind=action[4:-11]
        if many:return [{'category_id':i,'category_name':'%s %d'%(kind,i),'parent_id':0} for i in range(300)]
        return [{'category_id':'1','category_name':{'live':'A,B','vod':'Films','series':'Series'}[kind],'parent_id':0},{'category_id':'2','category_name':'Kids \u00fc'}]
    if action=='get_live_streams':
        if many:return [{'num':i,'name':'Channel %d'%i,'stream_type':'live','stream_id':i+1,'stream_icon':'http://pictures.example/%d.png'%i,'category_id':str(i%300)} for i in range(6000)]
        return [{'num':1,'name':'Local HD','stream_type':'live','stream_id':7,'stream_icon':base+'/pic/logo.png','epg_channel_id':None,'category_id':'1','category_ids':[1,2]},
                {'num':2,'name':'Radio "\u00dcber" \\ /','stream_type':'radio_streams','stream_id':'8','stream_icon':'','category_id':None},
                {'num':3,'name':'Bad','stream_id':'../x','category_id':'9'}]
    if action=='get_vod_streams':
        if many:return [{'num':i,'name':'Film number %d'%i,'stream_id':100000+i,'stream_icon':'http://pictures.example/w300/%d.jpg'%i,'rating':'7.1','plot':'A long text. '*60,'cast':'Someone, '*20,'category_id':str(i%300),'container_extension':'mkv'} for i in range(90000)]
        return [{'name':'Emoji \U0001f600 film','title':'Emoji (2020)','stream_id':41,'stream_icon':base+'/pic/420.jpg','category_id':1,'container_extension':'mp4'},
                {'name':'Wrong format','stream_id':42,'stream_icon':None,'category_id':'2','container_extension':'avi'}]
    if action=='get_series':
        if many:return [{'num':i,'name':'Show %d'%i,'series_id':i+1,'cover':'http://pictures.example/s%d.jpg'%i,'plot':'Text '*200,'backdrop_path':['http://a','http://b'],'category_id':str(i%300)} for i in range(25000)]
        return {'0':{'name':'Harbour Lights','series_id':5,'cover':base+'/pic/444.jpg','category_id':'1','backdrop_path':['a']},'3':{'name':'Other Show','series_id':6,'cover':'','category_id':'2'}}
    if action=='get_series_info':
        def part(n,group,title,**more):return {'id':str(n),'episode_num':n%100,'title':title,'container_extension':'mp4','info':{'movie_image':base+'/pic/rgb.png','video':{'index':0,'title':'no','disposition':{'id':9}}},**more}
        series=params['series_id'][0]
        if series=='5':return {'seasons':[{'id':1,'name':'Season 1'}],'info':{'name':'Harbour Lights','cover':'x'},'episodes':{'1':[part(502,1,'Harbour Lights - S01E02 - Storm'),part(501,1,'Harbour Lights - S01E01 - Arrival',season=1)],'2':[part(601,2,'')]}}
        if series=='6':return {'episodes':[[part(701,1,'First',season=1)],[part(801,2,'Second',season='2')]]}
        return {'seasons':[],'info':[],'episodes':[]}
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def handle(self):
        try:super().handle()
        except (BrokenPipeError,ConnectionResetError):pass
    def do_GET(self):
        url=urlparse(self.path)
        self.server.calls.append(url.path)
        base='http://127.0.0.1:'+str(self.server.server_port)
        content_type='application/vnd.apple.mpegurl'
        if url.path=='/get.php':
            params=parse_qs(url.query)
            if params!={'username':['old'],'password':['x&y'],'type':['m3u_plus'],'output':['ts']}:
                self.send_error(403);return
            data=('#EXTM3U\r\n#EXTINF:-1 group-title="A,B",Local HD\r\n'+base+'/clip.ts\r\n').encode()
        elif url.path=='/player_api.php':
            params=parse_qs(url.query)
            if params['username']==['old']:self.send_error(404);return
            data=xtream(base,params)
            if data is None:self.send_error(500);return
            data=json.dumps(data).replace('/','\\/').encode();content_type='application/json'
        elif url.path.startswith(('/live/bob/x%26y/7.ts','/movie/bob/x%26y/42.','/series/bob/x%26y/')) or url.path=='/movie/bob/x%26y/41.mp4':
            if url.path.endswith('.avi'):self.send_error(400);return
            data=(media/'clip.ts').read_bytes()
        elif url.path=='/list':
            data=('#EXTM3U\n#EXTINF:-1,Skip\nfile:///forbidden\n#EXTINF:-1,HLS TV\n'+base+'/live.m3u8\n').encode()
        elif url.path in ('/clip.ts','/live.m3u8','/live0.ts','/live1.ts','/live2.ts','/live3.ts','/audio.mp3','/full.ts','/damaged.ts','/wide.ts','/deep.ts','/blue709.ts','/blue601.ts','/tracks.mkv','/sync.mkv'):
            data=(media/url.path[1:]).read_bytes()
            if url.path.endswith('.ts'):content_type='video/mp2t'
            if url.path.endswith('.mp3'):content_type='audio/mpeg'
        elif url.path=='/vod':data=playlist(base)
        elif url.path in ('/big','/toobig'):data=big(base,210000 if url.path=='/toobig' else 100000)
        elif url.path[:5]=='/pic/' and url.path[5:] in images:data=images[url.path[5:]];content_type='application/octet-stream'
        elif url.path[:8]=='/series/' or url.path[:7]=='/movie/':data=(media/'clip.ts').read_bytes()
        elif url.path=='/empty':data=b'#EXTM3U\n#EXTINF:-1,Empty\nfile:///abc\n'
        else:self.send_error(403);return
        wanted=re.match(r'bytes=(\d+)-(\d*)',self.headers.get('Range',''))
        if wanted:                                                # needed for jumps within a film
            size=len(data);begin=int(wanted[1]);end=min(int(wanted[2] or size-1),size-1)
            if begin>=size:self.send_error(416);return
            self.send_response(206);self.send_header('Content-Range','bytes %d-%d/%d'%(begin,end,size));data=data[begin:end+1]
        else:self.send_response(200)
        self.send_header('Content-type',content_type);self.send_header('Accept-Ranges','bytes')
        self.send_header('Content-Length',str(len(data)));self.end_headers()
        try:self.wfile.write(data)
        except (BrokenPipeError,ConnectionResetError):pass
images=pictures()
with TemporaryDirectory() as work:
    media=Path(work)
    def ff(*args):subprocess.run(['ffmpeg','-v','error',*args],cwd=media,check=True)
    ff('-f','lavfi','-i','testsrc2=size=1280x720:rate=25','-f','lavfi','-i','sine=frequency=650:sample_rate=44100','-t','4','-g','25','-c:v','libx264','-preset','veryfast','-threads','2','-pix_fmt','yuv420p','-c:a','aac','-f','mpegts','clip.ts')
    ff('-i','clip.ts','-c','copy','-f','hls','-hls_time','1','live.m3u8')
    ff('-f','lavfi','-i','sine=frequency=550:sample_rate=44100','-t','1','audio.mp3')
    pool=ThreadPoolExecutor(10);jobs=[]
    def clip(name,source,*extra,pixel='yuv420p',seconds='2'):
        jobs.append(pool.submit(ff,'-f','lavfi','-i',source,'-t',seconds,'-g','25','-c:v','libx264','-preset','veryfast','-threads','2',*extra,'-pix_fmt',pixel,'-f','mpegts',name))
    clip('full.ts','testsrc2=size=1920x1080:rate=25')
    clip('wide.ts','testsrc2=size=720x576:rate=25','-vf','setsar=64/45')
    clip('deep.ts','testsrc2=size=1280x720:rate=25',pixel='yuv420p10le')
    for name,size,matrix in (('blue709.ts','1280x720','bt709'),('blue601.ts','640x480','smpte170m')):
        clip(name,'color=c=0x2060c0:size='+size+':rate=25','-vf','format=gbrp,scale=out_color_matrix='+matrix+':out_range=tv','-colorspace',matrix,seconds='1')
    # Two languages with subtitles, and a flash with a beep every second.
    def stamp(t):return '00:00:%02d,000'%t
    for name,word in (('de.srt','Zeile'),('en.srt','Line')):
        (media/name).write_text(''.join('%d\n%s --> %s\n<i>%s %d</i>\nand more\n\n'%(i+1,stamp(3*i),stamp(3*i+3),word,i+1) for i in range(4)))
    jobs.append(pool.submit(ff,'-f','lavfi','-i','testsrc2=size=1280x720:rate=25','-f','lavfi','-i','sine=frequency=440:sample_rate=48000','-f','lavfi','-i','sine=frequency=1500:sample_rate=44100','-i','de.srt','-i','en.srt',
        *(x for i in range(5) for x in ('-map',str(i))),'-t','12','-g','50','-c:v','libx264','-preset','veryfast','-threads','2','-pix_fmt','yuv420p','-c:a:0','ac3','-ac','2','-c:a:1','aac','-c:s','srt',
        '-metadata:s:a:0','language=ger','-metadata:s:a:1','language=eng','-metadata:s:s:0','language=ger','-metadata:s:s:1','language=eng','tracks.mkv'))
    jobs.append(pool.submit(ff,'-f','lavfi','-i','color=c=black:size=1280x720:rate=50,drawbox=c=white:t=fill:enable=\'lt(mod(t,1),0.1)\'','-f','lavfi','-i','aevalsrc=\'0.8*sin(2*PI*1000*t)*lt(mod(t,1),0.1)\':s=48000',
        '-t','6','-g','50','-c:v','libx264','-preset','veryfast','-threads','2','-pix_fmt','yuv420p','-c:a','aac','sync.mkv'))
    # Join a stream in the middle of a group of pictures and lose some packets.
    whole=(media/'clip.ts').read_bytes()
    packets=[whole[i:i+188] for i in range(0,len(whole),188)]
    begin=len(packets)//8
    (media/'damaged.ts').write_bytes(b''.join(packets[:3]+[x for i,x in enumerate(packets[begin:]) if i%97 not in (5,6)]))
    for job in jobs:job.result()
    def run(*program):
        """Each program gets its own server and list of requests."""
        server=ThreadingHTTPServer(('127.0.0.1',0),Handler);server.calls=[]
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:subprocess.run([program[0],'http://127.0.0.1:'+str(server.server_port),*program[1:]],check=True,timeout=190)
        finally:server.shutdown();server.server_close()
        return set(server.calls)
    # Timing is measured first, without anything else running.
    calls=run('./qa','sync')
    runs=[pool.submit(run,'./checks')]+[pool.submit(run,'./qa',case) for case in ('streams','player','login','hls','phone','local','quit')]
    for one in runs:calls|=one.result()
lines=Path('qr.txt').read_text().splitlines()
assert len(lines)==212
for text,code in zip(lines[::2],lines[1::2]):assert read_qr(int(code.split()[0]),code.split()[1])==text
print('QR code: 106 texts read back.')
print(sorted(calls))
assert {'/player_api.php','/live/bob/x%26y/7.ts','/movie/bob/x%26y/42.avi','/movie/bob/x%26y/42.mkv','/live.m3u8','/get.php','/live0.ts','/list','/empty','/denied','/audio.mp3','/vod','/pic/420.jpg','/pic/logo.png','/pic/444.jpg'}<=calls
