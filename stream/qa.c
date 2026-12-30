// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the linked player's main object on Linux with simulated console services.
// The application has the main thread, a second one holds the controller. Each
// case is a program run of its own, so that they can run at the same time.
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include <fcntl.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
typedef unsigned int U;
typedef unsigned long L;
#include "../player/platform.h"
#include "play.h"
#include "pair.h"
#include "store.h"
extern int player_main(void);
extern int verify_video_scaler(U *reference);
extern int sim_convert(const AVFrame *,unsigned *);
extern int plan_move(int,int);
enum {VIEW,ROW,KEY,SYMBOLS,PAUSED,TAB,NAV,SHOW,SEASON,COUNT,PAGE,FOCUS,POP,TARGET,PROBLEM,TILES,ZOOM,SKIP,TOTAL,STATES};
enum {LIBRARY,MOVIE,HOME,SEARCH,FORM,WARNING,OPEN_LIST,OPEN_VIDEO,HELP,SETTINGS,OPEN_SHOW};
enum {UP=16,RIGHT=32,DOWN=64,LEFT=128,L2=0x100,R2=0x200,L1=0x400,R1=0x800,TRIANGLE=0x1000,CIRCLE=0x2000,CROSS=0x4000,SQUARE=0x8000,R3=4,OPTIONS=8};
static char folder[32];
static const char *server_url;

// Console services.
static int openHandles,released,files,exits,flips,distinct,audioChunks,peak,crossings,overlayTicks,overlayFrames;
static volatile U pad_buttons;static volatile int pad_x=128;
static U hash;
static Buffer buf[2];
static L beep_at[64];static int beeps;
static L clock_us(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000UL+t.tv_nsec/1000;}
L sceKernelGetProcessTime(void){return clock_us();}
int sceKernelUsleep(U n){usleep(n);return 0;}
static const char *real(const char *path){
    static char name[2][256];static int turn;
    turn=!turn;snprintf(name[turn],256,"%s%s",folder,path);return name[turn];
}
int sceKernelOpen(const char *path,int flags,int mode){
    int fd;
    if(!strncmp(path,"/data/onyx/",11))fd=open(real(path),flags?O_WRONLY|O_CREAT|O_TRUNC:O_RDONLY,mode);
    else if(!strncmp(path,"/download0/",11)||!strncmp(path,"/app0/save/",11))return -1;
    else{
        assert(!flags&&!mode&&(!strncmp(path,"/app0/media/",12)||!strcmp(path,"/app0/ui2.bin")));
        char name[256];
        snprintf(name,sizeof name,"out/ONYX01777%s",path+5);
        fd=open(name,O_RDONLY);
    }
    if(fd>=0)files++;
    return fd;
}
int sceKernelMkdir(const char *path,int mode){return mkdir(real(path),mode);}
int sceKernelRename(const char *a,const char *b){return rename(real(a),real(b));}
long sceKernelWrite(int fd,const void *b,L n){return write(fd,b,n);}
int sysctl(const int *name,unsigned n,void *p,L *size,const void *a,L b){memset(p,3,*size);return 0;}
int sceKernelAvailableFlexibleMemorySize(L *n){*n=100L<<20;return 0;}
int sceNetCtlInit(void){return 0;}
int sceNetCtlGetInfo(int code,void *out){assert(code==14);strcpy(out,"127.0.0.1");return 0;}
int sceKernelChmod(const char *path,int mode){return 0;}
int sceSystemServiceLoadExec(const char *path,void *arg){assert(!strcmp(path,"exit")&&!arg);exits++;return 0;}
long sceKernelRead(int fd,void *b,L n){return read(fd,b,n);}
long sceKernelLseek(int fd,long off,int whence){return lseek(fd,off,whence);}
int sceKernelClose(int fd){files--;return close(fd);}
int sceVideoOutOpen(int a,int b,int c,const void *d){openHandles++;return 1;}
void sceVideoOutClose(int v){openHandles--;}
int sceKernelAllocateMainDirectMemory(L n,L a,int t,long *p){*p=0;return 0;}
int sceKernelMapDirectMemory(void**p,L n,int a,int b,long c,L d){*p=calloc(1,n);return *p?0:-1;}
int sceKernelMunmap(void*p,L n){free(p);return 0;}
int sceKernelReleaseDirectMemory(long a,L n){released++;return 0;}
int sceKernelCreateEqueue(void**p,const char*n){*p=&flips;openHandles++;return 0;}
int sceKernelDeleteEqueue(void*p){openHandles--;return 0;}
int sceVideoOutAddFlipEvent(void*p,int v,void*q){return 0;}
int sceVideoOutDeleteFlipEvent(void*p,int v){return 0;}
int sceVideoOutSetFlipRate(int a,int b){return 0;}
void sceVideoOutSetBufferAttribute2(void*p,L a,U b,U w,U h,L c,U d,L e){assert(w==1920&&h==1080);}
int sceVideoOutRegisterBuffers2(int a,int b,int c,Buffer*p,int n,void*d,int e,void*f){memcpy(buf,p,sizeof buf);return 0;}
int sceVideoOutSubmitFlip(int a,int slot,U b,long id){
    assert(slot==flips%2&&id==flips);flips++;
    U *screen=buf[slot].base,s=1;
    for(int i=0;i<1920*1080;i+=173)s=s*31+screen[i];
    if(s!=hash)distinct++;
    hash=s;
    return 0;
}
int sceKernelWaitEqueue(void*p,void*e,int a,int*n,U*t){usleep(500);*n=1;return 0;}
int sceSystemServiceHideSplashScreen(void){return 0;}
int scePadInit(void){return 0;}
int sceUserServiceInitialize(void*p){return 0;}
int sceUserServiceGetInitialUser(int*p){*p=1;return 0;}
int scePadOpen(int a,int b,int c,void*d){openHandles++;return 1;}
int scePadClose(int a){openHandles--;return 0;}
int sceAudioOutInit(void){return 0;}
int sceAudioOutOpen(int a,int b,int c,U n,U f,U fmt){assert(n==1024&&f==48000&&fmt==1);openHandles++;return 2;}
int sceAudioOutClose(int h){openHandles--;return 0;}
// Returns when the block before has been played, like the console does.
int sceAudioOutOutput(int h,const void*p){
    static L free_at;static int quiet_blocks;
    L now=clock_us();
    if(now<free_at){usleep(free_at-now);now=free_at;}
    if(!p)return 0;
    free_at=now+21333;audioChunks++;
    const short *s=p;int first=-1;
    for(int i=0;i<2048;i++){
        int v=abs(s[i]);
        if(v>peak)peak=v;
        if(v>2000&&first<0)first=i/2;
        if(i>1&&!(i&1)&&(s[i]>0)!=(s[i-2]>0))crossings++;
    }
    if(first>=0){if(quiet_blocks>5&&beeps<64)beep_at[beeps++]=now+first*1000000L/48000;quiet_blocks=0;}
    else quiet_blocks++;
    return 0;
}
int sceNetInit(void){return 0;}
int sceSystemServiceGetStatus(void *s){
    memset(s,0,256);
    if(overlayTicks>0){assert(flips==overlayFrames);overlayTicks--;((unsigned char*)s)[4]=1;}
    return 0;
}
int scePadReadState(int h,Pad*p){
    p->lx=pad_x;p->ly=128;p->connected=1;p->buttons=pad_buttons;
    return 0;
}

// The hand on the controller.
static volatile int state[STATES],ticks,finish,want_overlay;
static const char *volatile want_shot;
int end_session(const int *now){                    // called once per turn of the main loop
    for(int i=0;i<STATES;i++)state[i]=now[i];
    if(want_overlay&&flips){overlayFrames=flips;overlayTicks=want_overlay;want_overlay=0;}
    if(want_shot){
        FILE *f=fopen(want_shot,"wb");
        assert(f&&fwrite(buf[(flips+1)%2].base,1,1920*1152*4,f)==1920*1152*4);
        fclose(f);want_shot=NULL;
    }
    __atomic_add_fetch(&ticks,1,__ATOMIC_SEQ_CST);
    return finish;
}
static int line_now;
#define AT line_now=__LINE__;
static void fail(const char *what){
    fprintf(stderr,"%s failed: %s near line %d (",folder,what,line_now);
    for(int i=0;i<STATES;i++)fprintf(stderr,"%d ",state[i]);
    fprintf(stderr,")\n");abort();
}
#define NEED(x) do{line_now=__LINE__;if(!(x))fail(#x);}while(0)
static void turns(int n){
    L until=clock_us()+20000000;int to=ticks+n;
    while(ticks<to){if(clock_us()>until)fail("the main loop stands still");usleep(300);}
}
static void tap(U button){pad_buttons=button;turns(2);pad_buttons=0;turns(2);}
static void taps(U button,int n){while(n--)tap(button);}
#define UNTIL(x) do{line_now=__LINE__;L until=clock_us()+25000000;while(!(x)){if(clock_us()>until)fail(#x);usleep(500);}turns(2);}while(0)
static void shot(const char *name){static char path[2][80];static int k;k=!k;snprintf(path[k],80,"%s-%s.raw",folder,name);want_shot=path[k];UNTIL(!want_shot);}
static void type_text(const char *text){
    const char *layout[]={"1234567890qwertyuiopasdfghjkl zxcvbnm.-_:/@","1234567890!@#$%^&*()+-=[]{}|~ ?<>;,'\".-_:/@"};
    int which=0,key=10;
    for(;*text;text++){
        if(*text==32){tap(TRIANGLE);continue;}
        if(!strchr(layout[which],*text)){tap(R3);which=!which;}
        const char *ch=strchr(layout[which],*text);assert(ch);
        int target=ch-layout[which],at[48],q[48],way[48],n=1;
        memset(at,-1,sizeof at);q[0]=key;at[key]=key;
        for(int j=0;j<n;j++){
            for(int d=16;d<=128;d*=2){
                int r=plan_move(q[j],d);assert(r>=0&&r<48);
                if(at[r]<0){at[r]=q[j];way[r]=d;q[n++]=r;}
            }
        }
        assert(at[target]>=0);n=0;
        for(int j=target;j!=key;j=at[j])q[n++]=way[j];
        while(n)tap(q[--n]);
        key=target;tap(CROSS);
    }
    tap(R2);
}
static void phone_send(const char *body){
    const char *link=pair_open();
    char text[700];
    assert(link);
    struct sockaddr_in to={.sin_family=AF_INET,.sin_port=htons(atoi(strrchr(link,':')+1))};
    to.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int phone=socket(AF_INET,SOCK_STREAM,0);
    assert(!connect(phone,(struct sockaddr*)&to,sizeof to));
    int n=snprintf(text,sizeof text,"POST %s HTTP/1.1\r\nContent-Length: %d\r\n\r\n%s",strrchr(link,'/'),(int)strlen(body),body);
    assert(write(phone,text,n)==n);
}
static void wait_playlist(void){
    for(L until=clock_us()+25000000;state[VIEW]!=LIBRARY;){
        if(state[VIEW]==WARNING)tap(CROSS);
        if(clock_us()>until||state[VIEW]==FORM)fail("no playlist");
        usleep(500);
    }
    turns(2);
}
// Start a film from the focused entry and wait until it runs.
static void watch(void){
    tap(CROSS);
    UNTIL(state[VIEW]==MOVIE);
    int from=distinct;UNTIL(distinct>from+15);
}
static void quit_app(void){                         // from the first tab
    tap(CIRCLE);NEED(state[VIEW]==HELP);tap(CIRCLE);NEED(state[VIEW]==LIBRARY&&state[TAB]==4);
    tap(CIRCLE);NEED(state[VIEW]==HELP);pad_buttons=CROSS;
}

static void first_steps(void){                      // Xtream login with the keyboard, then everything once
    UNTIL(state[VIEW]==HOME);shot("language");
    tap(CROSS);UNTIL(state[VIEW]==FORM);shot("login");
    tap(CROSS);UNTIL(state[VIEW]==SEARCH);
    tap(OPTIONS);NEED(state[ZOOM]==125);taps(OPTIONS,2);NEED(state[ZOOM]==200);shot("keyboard");tap(OPTIONS);NEED(state[ZOOM]==100);
    type_text("living room");NEED(state[VIEW]==FORM&&state[ROW]==5);
    tap(CROSS);type_text(server_url);tap(CROSS);type_text("bob");tap(CROSS);type_text("x&y");NEED(state[ROW]==8);
    tap(CROSS);wait_playlist();
    // Starts at the empty first tab. Five tabs, no radio station anywhere.
    NEED(state[TAB]==4&&state[NAV]==4&&!state[COUNT]&&state[TOTAL]==5);shot("empty");
    const int size[]={2,2,0,1};
    for(int i=0;i<4;i++){tap(RIGHT);NEED(state[TAB]==5+i&&state[NAV]==5+i&&state[COUNT]==size[i]);}
    tap(RIGHT);NEED(state[TAB]==8);taps(LEFT,3);NEED(state[TAB]==5);
    // Series: the button for seasons opens a list.
    tap(DOWN);NEED(state[NAV]==9);tap(DOWN);NEED(state[NAV]==-1);
    tap(CROSS);UNTIL(state[VIEW]==LIBRARY&&state[SHOW]>=0);
    NEED(state[SEASON]==1&&state[COUNT]==2);shot("episodes");
    tap(UP);NEED(state[NAV]==9);tap(CROSS);NEED(state[POP]==1);shot("seasons");
    tap(CIRCLE);NEED(!state[POP]&&state[SEASON]==1);tap(CROSS);NEED(state[POP]==1);
    tap(DOWN);tap(CROSS);NEED(!state[POP]&&state[SEASON]==2&&state[COUNT]==1&&state[NAV]==-1);
    tap(L2);NEED(state[SEASON]==1);tap(R2);NEED(state[SEASON]==2);tap(R2);NEED(state[SEASON]==1);
    watch();tap(CROSS);NEED(state[PAUSED]);shot("paused");tap(CROSS);NEED(!state[PAUSED]);
    // The next episode starts by itself, in the next season as well.
    tap(R1);UNTIL(state[VIEW]==MOVIE);
    UNTIL(state[VIEW]==LIBRARY);NEED(state[SHOW]>=0&&state[SEASON]==2);
    tap(SQUARE);tap(CIRCLE);NEED(state[SHOW]<0&&state[TAB]==5&&state[NAV]==-1);
    // Films, search in everything, categories.
    tap(R1);tap(UP);NEED(state[NAV]==9);tap(UP);NEED(state[NAV]==5);tap(RIGHT);NEED(state[TAB]==6);taps(DOWN,2);
    tap(SQUARE);watch();tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);
    tap(TRIANGLE);type_text("local");NEED(state[VIEW]==LIBRARY&&state[COUNT]==1);watch();
    tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);
    tap(CIRCLE);NEED(state[TAB]==4&&state[COUNT]==1&&state[NAV]==-1);                 // the film, not the series that is over
    // Settings: each value can be changed.
    tap(OPTIONS);NEED(state[VIEW]==SETTINGS);shot("settings");
    tap(RIGHT);NEED(state[SKIP]==15);
    for(int i=1;i<11;i++){tap(DOWN);NEED(state[ROW]==i);tap(i==9?CROSS:RIGHT);}
    NEED(state[ZOOM]==125&&state[TILES]==2);
    taps(DOWN,2);tap(LEFT);tap(DOWN);tap(CROSS);wait_playlist();                      // load again
    NEED(state[TAB]==4&&state[TOTAL]==5&&state[COUNT]==1);
    quit_app();
}
static void second_start(void){                      // straight to the saved playlist, and on with the film
    wait_playlist();
    NEED(state[TAB]==4&&state[COUNT]==1&&state[NAV]==-1&&state[TILES]==2&&state[ZOOM]==125&&state[SKIP]==15);
    shot("saved");
    taps(UP,1);NEED(state[NAV]==4);taps(RIGHT,3);NEED(state[TAB]==7&&state[COUNT]==1);
    taps(LEFT,2);NEED(state[TAB]==5);taps(DOWN,2);
    tap(CROSS);UNTIL(state[VIEW]==LIBRARY&&state[SHOW]>=0);NEED(state[SEASON]==2);     // where it was
    tap(CIRCLE);tap(CIRCLE);tap(CROSS);UNTIL(state[VIEW]==MOVIE);
    want_overlay=5;UNTIL(!want_overlay&&!overlayTicks);NEED(state[PAUSED]);tap(CROSS);
    tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);
    // Forgetting the login needs two presses.
    tap(OPTIONS);tap(UP);NEED(state[ROW]==14);tap(CROSS);NEED(state[VIEW]==SETTINGS);tap(CROSS);UNTIL(state[VIEW]==FORM);
    NEED(!state[TOTAL]);finish=1;
}
static void playlist_hls(void){                      // M3U with an HLS channel, which ends
    UNTIL(state[VIEW]==HOME);tap(DOWN);tap(CROSS);tap(R1);tap(CROSS);
    char url[300];snprintf(url,sizeof url,"%s/list",server_url);type_text(url);tap(CROSS);wait_playlist();
    taps(RIGHT,4);NEED(state[TAB]==8&&state[COUNT]==1);taps(DOWN,2);
    tap(CROSS);UNTIL(state[VIEW]==MOVIE);UNTIL(state[VIEW]==LIBRARY);NEED(!state[PROBLEM]);
    tap(TRIANGLE);tap(CIRCLE);NEED(state[VIEW]==LIBRARY);
    tap(CIRCLE);quit_app();
}
static void phone_playlist(void){
    char body[300];
    UNTIL(state[VIEW]==HOME);tap(CROSS);UNTIL(state[VIEW]==FORM);usleep(300000);shot("phone");
    snprintf(body,sizeof body,"m=1&l=%s/vod",server_url);phone_send(body);
    UNTIL(state[VIEW]!=FORM);wait_playlist();
    taps(RIGHT,2);NEED(state[TAB]==6&&state[COUNT]==25);usleep(1500000);shot("movies");
    tap(DOWN);tap(CROSS);NEED(state[POP]==2);shot("categories");taps(DOWN,2);tap(CROSS);NEED(state[COUNT]==5);
    tap(R2);NEED(state[COUNT]==25);tap(CIRCLE);tap(LEFT);
    if(state[TAB]!=4)fail("circle leads to the first tab");
    tap(RIGHT);NEED(state[TAB]==5&&state[COUNT]==4);usleep(500000);shot("series");taps(DOWN,2);
    tap(CROSS);NEED(state[SHOW]>=0&&state[SEASON]==1&&state[COUNT]==3);shot("season1");
    tap(R2);NEED(state[SEASON]==2&&state[COUNT]==2);watch();
    pad_x=255;usleep(300000);pad_x=128;usleep(800000);                                              // the stick must not disturb here
    tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);tap(SQUARE);tap(CIRCLE);tap(CIRCLE);
    NEED(state[TAB]==4&&state[COUNT]==1);tap(CROSS);UNTIL(state[VIEW]==MOVIE);        // continues at once
    tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);NEED(state[SHOW]>=0&&state[SEASON]==2);
    finish=1;
}
static void local_video(void){
    UNTIL(state[VIEW]==HOME);tap(RIGHT);tap(CROSS);tap(LEFT);tap(CROSS);
    UNTIL(state[VIEW]==LIBRARY);NEED(state[COUNT]==1);
    tap(SQUARE);watch();tap(RIGHT);usleep(900000);tap(CROSS);NEED(state[PAUSED]);tap(CROSS);
    want_overlay=5;UNTIL(!want_overlay&&!overlayTicks);NEED(state[PAUSED]);tap(CROSS);
    int from=distinct;UNTIL(distinct>from+15);
    tap(CIRCLE);UNTIL(state[VIEW]==LIBRARY);tap(CIRCLE);UNTIL(state[VIEW]==FORM);finish=1;
}
static void quit_at_once(void){UNTIL(state[VIEW]==HOME);tap(CIRCLE);NEED(state[VIEW]==HELP);tap(CIRCLE);NEED(state[VIEW]==HOME);tap(CIRCLE);pad_buttons=CROSS;}
static void *hand(void *script){((void(*)(void))script)();return NULL;}
static void run(void (*script)(void)){
    pthread_t id;
    openHandles=released=exits=flips=distinct=ticks=finish=peak=audioChunks=0;pad_buttons=0;
    for(int i=0;i<STATES;i++)state[i]=-9;
    assert(!pthread_create(&id,NULL,hand,script));
    int rc=player_main();
    pthread_join(id,NULL);
    printf("%s: rc=%d frames=%d pictures=%d audio=%d peak=%d\n",folder,rc,flips,distinct,audioChunks,peak);
    assert(!rc&&!openHandles&&released==1&&!files&&exits==1);
    char text[200];
    snprintf(text,sizeof text,"grep -rqE 'bob|x&y|http' %s/data/onyx/log.txt",folder);assert(system(text));   // no private data
}

// The player without the application.
static int offset(int x,int y){
    int a=x%512,b=y%128;
    return (y/128)*128*1920+(x/512)*65536+((a&3)|((b&7)<<2)|((a&4)<<3)|(((a^b)&24)<<3)|(((a>>6^b>>5)&1)<<8)|(((a>>5^b>>6)&1)<<9)|
        ((b&8)<<7)|((a&16)<<7)|((b&64)<<6)|((a&448)<<7));
}
static U at(int x,int y){return shown_picture()[offset(x,y)];}
static int near(U pixel,int r,int g,int b){
    return abs((int)(pixel&255)-r)<=5&&abs((int)(pixel>>8&255)-g)<=5&&abs((int)(pixel>>16&255)-b)<=5;
}
static char last_caption[700];
static void note_caption(const Caption *c){snprintf(last_caption,sizeof last_caption,"%s",c->text);}
static void open_clip(const char *name,int audio){
    char url[URL];
    snprintf(url,sizeof url,"%s/%s",server_url,name);
    int status=start(url,audio);
    if(status){fprintf(stderr,"%s: %d\n",name,status);abort();}
}
// Plays for some time, or to the end. Returns the last status.
static int run_clip(double seconds,int step,int *shown){
    L until=clock_us()+(L)(seconds*1000000);int status=0;
    while(status>=0&&clock_us()<until){
        status=pump();
        if(status==1&&shown)++*shown;
        captions(note_caption);
        usleep(step);
    }
    return status;
}
static int whole_clip(const char *name,int step){
    int n=0;
    open_clip(name,0);
    int status=run_clip(20,step,&n);
    if(status!=-2){fprintf(stderr,"%s ended with %d after %d pictures\n",name,status,n);abort();}
    return n;
}
static void check_streams(void){
    int all=whole_clip("full.ts",1000);stop();assert(all>=48);
    int some=whole_clip("full.ts",150000);stop();assert(some>5&&some<all);
    int damaged=whole_clip("damaged.ts",1000);stop();assert(damaged>20);
    assert(whole_clip("wide.ts",1000)>20&&at(0,0)!=0xff000000&&at(1919,1079)!=0xff000000);stop();   // 16:9 fills the screen
    assert(whole_clip("deep.ts",1000)>20);stop();
    assert(whole_clip("blue709.ts",1000)>5&&near(at(960,540),0x20,0x60,0xc0));stop();
    assert(whole_clip("blue601.ts",1000)>5&&near(at(960,540),0x20,0x60,0xc0)&&at(20,540)==0xff000000);stop();   // 4:3 has bars
    printf("Streams: %d pictures, %d when slow, %d from a damaged stream. SD shape, 10 bit and colours match.\n",all,some,damaged);
}
static void check_player(void){
    char url[URL];
    snprintf(url,sizeof url,"%s/audio.mp3",server_url);assert(start(url,2)==UNSUPPORTED);              // radio is gone
    snprintf(url,sizeof url,"%s/movie/bob/x%%26y/42.avi",server_url);
    Item film={.api=1,.kind=6,.url=url};assert(start_item(&film,0)==OK&&position()==0);stop();   // the server has it as mkv
    film.api=0;assert(start_item(&film,0)==FAILED);stop();
    // Tracks, subtitles, jumps and pause.
    prefer("en",1);audioChunks=0;
    open_clip("tracks.mkv",2);
    assert(track_count(AUDIO_TRACK)==2&&track_count(TEXT_TRACK)==2&&track_now(AUDIO_TRACK)==0&&track_now(TEXT_TRACK)==1);
    assert(!strcmp(track_info(AUDIO_TRACK,0)->name,"Deutsch")&&!strcmp(track_info(TEXT_TRACK,1)->name,"English")&&length_seconds()==12);
    run_clip(2.5,1000,NULL);assert(!strcmp(last_caption,"Line 1\nand more")&&!silent()&&audioChunks>60);
    assert(seek(8)&&position()==8);run_clip(1.8,1000,NULL);
    int t=position();assert(t>=8&&t<=10&&!strcmp(last_caption,"Line 4\nand more"));
    pause_stream(1);run_clip(0.1,1000,NULL);t=position();int chunks=audioChunks;run_clip(0.6,1000,NULL);assert(position()==t&&audioChunks<=chunks+1&&!buffering());
    seek(1);run_clip(0.7,1000,NULL);line_now=position();if(line_now!=1){fprintf(stderr,"position %d\n",line_now);abort();}pause_stream(0);            // a jump shows its picture while paused
    track_select(TEXT_TRACK,0);track_select(AUDIO_TRACK,1);run_clip(1.0,1000,NULL);crossings=audioChunks=0;run_clip(1.0,1000,NULL);
    assert(track_now(AUDIO_TRACK)==1&&track_now(TEXT_TRACK)==0&&!strncmp(last_caption,"Zeile",5));
    assert(crossings/audioChunks>50);                                                   // 1500 instead of 440 Hz
    track_select(TEXT_TRACK,-1);run_clip(0.3,1000,NULL);last_caption[0]=0;run_clip(0.5,1000,NULL);assert(!last_caption[0]&&track_now(TEXT_TRACK)==-1);
    for(int i=0;i<25;i++){seek(i*7%11);run_clip(0.03,1000,NULL);}                       // hurried jumps
    for(int i=0;i<30;i++){                                                              // no choice may get lost
        int to=2+i%7;
        seek(to);usleep(i*37%900);track_select(TEXT_TRACK,i%2);usleep(i*53%900);track_select(AUDIO_TRACK,i/2%2);
        run_clip(0.15,1000,NULL);
        if(track_now(TEXT_TRACK)!=i%2||track_now(AUDIO_TRACK)!=i/2%2||abs(position()-to)>1){fprintf(stderr,"choice %d: %d %d %d\n",i,track_now(TEXT_TRACK),track_now(AUDIO_TRACK),position());abort();}
    }
    seek(11);assert(run_clip(6,1000,NULL)==-2);stop();stop();
    printf("Tracks, subtitles, jumps and pause are fine.\n");
}
static void check_sync(void){
    // Flash and beep at the same moment, once per second.
    L flash[64];int flashes=0,dark=1,shown=0;
    beeps=0;open_clip("sync.mkv",2);
    for(L until=clock_us()+9000000;clock_us()<until;){
        int status=pump();
        if(status<0)break;
        if(status==1){
            shown++;
            int bright=(at(960,540)&255)>128;
            if(bright&&dark&&flashes<64)flash[flashes++]=clock_us();
            dark=!bright;
        }
        usleep(1000);
    }
    stop();
    int worst=0,pairs=0;
    for(int i=0;i<flashes;i++)for(int k=0;k<beeps;k++){
        long d=(long)flash[i]-(long)beep_at[k];
        if(labs(d)<400000){pairs++;if(labs(d)>worst)worst=labs(d);}
    }
    printf("Sync: %d pictures, %d flashes and beeps, at most %d ms apart.\n",shown,pairs,worst/1000);
    assert(pairs>=4&&worst<45000&&shown>=290);
}
// The fast conversion against a slow one with the same formula.
static void check_convert(void){
    static U out[1920*1152];
    static const struct {int w,h,format;} size[]={{1920,1080,AV_PIX_FMT_YUV420P},{1280,720,AV_PIX_FMT_YUV420P},{3840,2160,AV_PIX_FMT_YUV420P10LE},{720,576,AV_PIX_FMT_YUV422P},{641,361,AV_PIX_FMT_YUV444P},{480,640,AV_PIX_FMT_YUV420P}};
    int worst=0;
    for(U n=0;n<sizeof size/sizeof size[0];n++){
        AVFrame *f=av_frame_alloc();
        f->width=size[n].w;f->height=size[n].h;f->format=size[n].format;f->colorspace=AVCOL_SPC_BT709;
        assert(!av_frame_get_buffer(f,0));
        int deep=f->format==AV_PIX_FMT_YUV420P10LE,cw=f->format==AV_PIX_FMT_YUV444P?f->width:(f->width+1)/2,ch=f->format==AV_PIX_FMT_YUV420P||deep?(f->height+1)/2:f->height;
        for(int c=0;c<3;c++)for(int y=0;y<(c?ch:f->height);y++)for(int x=0;x<(c?cw:f->width);x++){
            int w=c?cw:f->width,h=c?ch:f->height,v=c==0?40+160*x/w:c==1?60+130*y/h:70+110*(x+y)/(w+h);     // smooth, so that all ways to scale agree
            if(deep)((unsigned short*)(f->data[c]+y*f->linesize[c]))[x]=v*4;else f->data[c][y*f->linesize[c]+x]=v;
        }
        L begun=clock_us();
        assert(sim_convert(f,out));
        L took=clock_us()-begun;
        int w=1920,h=1080;
        if((L)f->width*1080>(L)f->height*1920)h=1920*f->height/f->width;else w=1080*f->width/f->height;
        int x0=(1920-w)/2,y0=(1080-h)/2;
        for(int y=0;y<1080;y++)for(int x=0;x<1920;x++){
            U p=out[offset(x,y)];
            if(x<x0||x>=x0+w||y<y0||y>=y0+h){assert(p==0xff000000);continue;}
            double u=(x-x0+.5)/w,v=(y-y0+.5)/h,Y=(40+160*u-16)*1.164,U_=60+130*v-128,V=70+110*(u*cw+v*ch)/(cw+ch)-128;
            double want[3]={Y+1.793*V,Y-0.213*U_-0.533*V,Y+2.112*U_};
            for(int c=0;c<3;c++){
                double q=want[c]<0?0:want[c]>255?255:want[c];
                int d=abs((int)(p>>8*c&255)-(int)(q+.5));
                if(d>worst)worst=d;
            }
        }
        printf("  %dx%d in %.1f ms\n",f->width,f->height,took/1000.0);
        av_frame_free(&f);
    }
    printf("Conversion: at most %d of 255 away from the exact value.\n",worst);
    assert(worst<=5);
}
int main(int argc,char **argv){
    assert(argc==3);server_url=argv[1];setvbuf(stdout,NULL,_IOLBF,0);
    const char *name=argv[2];
    snprintf(folder,sizeof folder,"qa-%s",name);
    char text[200];
    snprintf(text,sizeof text,"rm -rf %s %s-*.raw && mkdir -p %s/data",folder,folder,folder);assert(!system(text));
    static Save save;
    if(!strcmp(name,"streams"))check_streams();
    else if(!strcmp(name,"player"))check_player();
    else if(!strcmp(name,"sync")){check_convert();check_sync();}
    else if(!strcmp(name,"login")){
        run(first_steps);assert(audioChunks>40&&peak>100&&distinct>20);
        assert(store_load(&save)==1&&save.login&&!strcmp(save.fields[1],"bob")&&!strcmp(save.fields[2],"x&y")&&!save.mode&&save.hide_adult&&save.no_next&&save.text_on);
        run(second_start);
        assert(store_load(&save)==1&&!save.login&&!save.marks&&!*save.fields[1]&&!*save.fields[2]);
        snprintf(text,sizeof text,"grep -rq 'x&y' %s/data",folder);assert(system(text));                 // not in the copy either
    }else if(!strcmp(name,"hls"))run(playlist_hls);
    else if(!strcmp(name,"phone")){
        run(phone_playlist);
        assert(store_load(&save)==1&&save.login&&save.mode==1&&strstr(save.fields[3],"/vod"));
    }else if(!strcmp(name,"local")){
        U *reference=calloc(1,0x2000000);
        assert(reference&&verify_video_scaler(reference));free(reference);
        run(local_video);assert(audioChunks>20&&peak>100&&distinct>20);
    }else if(!strcmp(name,"quit"))run(quit_at_once);
    else assert(!"unknown case");
}
