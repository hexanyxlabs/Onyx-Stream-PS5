// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the linked player's main object on Linux with simulated console services.
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
typedef unsigned int U;
typedef unsigned long L;
#include "platform.h"
extern int player_main(void);
static L clock_us;
static int files,playing,peak,paused_at,track,distinct;
static U hash;
static int tick, flips, audioChunks, issue, openHandles, released;
static Buffer buf[2];
int sceKernelOpen(const char *path,int flags,int mode){
    assert(!flags&&!mode&&!strncmp(path,"/app0/media/",12));
    char name[256];
    snprintf(name,sizeof name,"out/ONYX01777%s",path+5);
    int fd=open(name,O_RDONLY);
    if(fd>=0)files++;
    return fd;
}
long sceKernelRead(int fd,void *b,L n){
    if(n>8192)playing=1;
    return read(fd,b,n);
}
long sceKernelLseek(int fd,long off,int whence){
    if(whence==2)track++;
    return lseek(fd,off,whence);
}
int sceKernelClose(int fd){files--;playing=0;return close(fd);}
L sceKernelGetProcessTime(void){return clock_us;}
int sceVideoOutOpen(int a,int b,int c,const void *d){openHandles++;return 1;}
void sceVideoOutClose(int v){openHandles--;}
int sceKernelAllocateMainDirectMemory(L n,L a,int t,long *p){*p=0;return 0;}
int sceKernelMapDirectMemory(void**p,L n,int a,int b,long c,L d){*p=calloc(1,n);return *p?0:-1;}
int sceKernelMunmap(void*p,L n){free(p);return 0;}
int sceKernelReleaseDirectMemory(long a,L n){released++;return 0;}
int sceKernelCreateEqueue(void**p,const char*n){*p=&tick;openHandles++;return 0;}
int sceKernelDeleteEqueue(void*p){openHandles--;return 0;}
int sceVideoOutAddFlipEvent(void*p,int v,void*q){return 0;}
int sceVideoOutDeleteFlipEvent(void*p,int v){return 0;}
int sceVideoOutSetFlipRate(int a,int b){return 0;}
void sceVideoOutSetBufferAttribute2(void*p,L a,U b,U w,U h,L c,U d,L e){assert(w==1920&&h==1080);}
int sceVideoOutRegisterBuffers2(int a,int b,int c,Buffer*p,int n,void*d,int e,void*f){memcpy(buf,p,sizeof buf);return issue==3?-1:0;}
int sceVideoOutSubmitFlip(int a,int slot,U b,long id){
    assert(slot==flips%2&&id==flips);flips++;
    U *screen=buf[slot].base,s=1;
    for(int i=0;i<1920*1080;i+=173)s=s*31+screen[i];
    if(playing&&s!=hash)distinct++;
    hash=s;
    if(!issue&&(flips==1||flips==34)){
        FILE *f=fopen(flips==1?"library.raw":"film.raw","wb");
        assert(f&&fwrite(screen,1,0x2000000,f)==0x2000000);
        fclose(f);
    }
    return 0;
}
int sceKernelWaitEqueue(void*p,void*e,int a,int*n,U*t){*n=1;return issue==4?-1:0;}
int sceSystemServiceHideSplashScreen(void){return 0;}
int sceKernelUsleep(U n){tick++;clock_us+=n;return 0;}
int scePadInit(void){return 0;}
int sceUserServiceInitialize(void*p){return 0;}
int sceUserServiceGetInitialUser(int*p){*p=1;return 0;}
int scePadOpen(int a,int b,int c,void*d){openHandles++;return 1;}
int scePadClose(int a){openHandles--;return 0;}
int scePadReadState(int h,Pad*p){
    assert(tick<9000);
    p->lx=p->ly=128;p->connected=1;p->buttons=0;
    if(issue==0){
        if(tick==1)p->buttons=0x8000;
        if(tick==3||tick==120||tick==145||tick==6105)p->buttons=0x4000;
        if(tick==121)paused_at=audioChunks;
        if(tick==144)assert(audioChunks==paused_at&&paused_at>0);
        if(tick==6102){assert(!files);p->buttons=0x2000;}
    }else if(issue==2){
        // Search for "a", clear, cancel edits, play slot two and return.
        if(tick==1||tick==10)p->buttons=0x1000;
        if(tick==3||tick==16||tick==90)p->buttons=0x4000;
        if(tick==5)p->buttons=0x8000;
        if(tick==7)p->buttons=0x800;
        if(tick==12||tick==80||tick==82||tick==84||tick==87)p->buttons=0x2000;
        if(tick==14)p->buttons=32;
    }else if(issue==6){
        if(tick==1||tick==360)p->buttons=0x4000;
        if(tick==64)p->buttons=32;
        if(tick==150)p->buttons=128;
        if(tick==300||tick==325)p->buttons=0x2000;
        if(tick==290)assert(files==1);
    }else if(issue==5){
        if(tick==1)p->buttons=64;
        if(tick==3||tick==9)p->buttons=0x4000;
        if(tick==5)p->buttons=0x2000;
    }else{
        if(tick==1||tick==110)p->buttons=0x4000;
        if(tick==100||tick==105)p->buttons=0x2000;
    }
    return 0;
}
int sceAudioOutInit(void){return issue==1?-1:0;}
int sceAudioOutOpen(int a,int b,int c,U n,U f,U fmt){assert(n==1024&&f==48000&&fmt==1);openHandles++;return 2;}
int sceAudioOutClose(int h){openHandles--;return 0;}
int sceAudioOutOutput(int h,const void*p){
    if(p){audioChunks++;const short *s=p;for(int i=0;i<2048;i++)if(abs(s[i])>peak)peak=abs(s[i]);}
    return 0;
}
int main(void){
    for(issue=0;issue<=6;issue++){
        tick=clock_us=flips=audioChunks=released=track=distinct=peak=0;
        int result=player_main();
        printf("case %d: rc=%d frames=%d changing frames=%d audio=%d peak=%d tracks=%d ticks=%d\n",
               issue,result,flips,distinct,audioChunks,peak,track,tick);
        fflush(stdout);
        assert(result==(issue==3||issue==4?issue:0));
        assert(openHandles==0&&released==1&&files==0);
        if(!issue)assert(audioChunks>=555&&audioChunks<=570&&peak>100&&distinct>270&&track==1);
        if(issue==6)assert(track==1&&tick==360&&audioChunks>12&&distinct>8);
        if(issue==5)assert(track==1&&!audioChunks&&tick==9);
        if(issue==1)assert(audioChunks==0&&distinct>=4);
        if(issue==2)assert(track==1&&audioChunks>0&&distinct>2&&tick==90);
    }
}
