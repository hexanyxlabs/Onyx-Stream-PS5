// SPDX-License-Identifier: GPL-3.0-or-later
// File-only player. One decoder per session with an arena reset between tracks.
#ifndef ONYX_HOST
typedef unsigned char uint8_t;
typedef short int16_t;
typedef unsigned short uint16_t;
typedef long int64_t;
typedef unsigned long size_t;
#define NULL ((void*)0)
static int abs(int x){return x<0?-x:x;}
void *memset(void *d,int c,L n){
    uint8_t *p=d;
    while(n--)*p++=(uint8_t)c;
    return d;
}
void *memcpy(void *d,const void *s,L n){
    uint8_t *p=d;const uint8_t *q=s;
    while(n--)*p++=*q++;
    return d;
}
void *memmove(void *d,const void *s,L n){
    if((L)d<=(L)s)return memcpy(d,s,n);
    uint8_t *p=d;const uint8_t *q=s;
    while(n){n--;p[n]=q[n];}
    return d;
}
#endif
static int media_error;
static L used;
static unsigned char pool[9*1024*1024] __attribute__((aligned(64)));
static void *allocate(L size){
    if(size>sizeof(pool)-used)return NULL;
    void *p=pool+used;
    used+=(size+63)&~63UL;
    return p;
}
#define PLM_BUFFER_DEFAULT_SIZE (1024*1024)
#define PLM_NO_STDIO
#define PL_MPEG_IMPLEMENTATION
#define PLM_MALLOC allocate
#define PLM_FREE(ptr) ((void)0)
#include "decoder.h"
// Three fixed packet buffers, decoder state and three aligned YUV frames.
_Static_assert(3*PLM_BUFFER_DEFAULT_SIZE+1280*720*9/2+sizeof(plm_t)+sizeof(plm_video_t)+
    sizeof(plm_audio_t)+sizeof(plm_demux_t)+3*sizeof(plm_buffer_t)+4096<sizeof(pool),"arena too small");
typedef struct {
    int fd,audio,mute,block,changed,frames;
    short samples[2048];
    L length,position;
    plm_t *decoder;
    U width,height;
} Movie;
static Movie film;
#ifndef PIXEL_COUNT
#define PIXEL_COUNT (1280*720)
#endif
static U pixels[PIXEL_COUNT];
static void load_packets(plm_buffer_t *b,void *user){
    Movie *m=user;
    plm_buffer_discard_read_bytes(b);
    L size=b->capacity-b->length;
    if(size>65536)size=65536;
    if(!size||media_error||m->position>=m->length){b->has_ended=1;return;}
    long n=sceKernelRead(m->fd,b->bytes+b->length,size);
    if(n<=0){media_error=1;b->has_ended=1;return;}
    b->length+=n;m->position+=n;
}
static void seek_packets(plm_buffer_t *b,size_t off,void *user){
    Movie *m=user;
    if(off>m->length||sceKernelLseek(m->fd,off,0)!=(long)off)media_error=1;
    else m->position=off;
}
static size_t tell_packets(plm_buffer_t *b,void *user){return ((Movie*)user)->position;}
static void picture(plm_t *plm,plm_frame_t *frame,void *user){
    Movie *m=user;
    if(!frame->width||!frame->height||frame->width>1280||frame->height>720){media_error=1;return;}
    m->width=frame->width;m->height=frame->height;
    plm_frame_to_rgba(frame,(uint8_t*)pixels,m->width*4);
    m->changed=1;m->frames++;
}
static void music(plm_t *plm,plm_samples_t *s,void *user){
    Movie *m=user;
    if(m->mute)return;
    for(U i=0;i<2*s->count;i++){
        float f=s->interleaved[i];
        m->samples[m->block++]=(short)(f>1?32767:f< -1?-32767:f*32767);
        if(m->block==2048){
            m->block=0;
            if(sceAudioOutOutput(m->audio,m->samples)<0){m->mute=1;return;}
        }
    }
}
static void finish_movie(int eof){
    if(film.decoder){
        if(!film.mute){
            if(eof&&film.block){
                while(film.block<2048)film.samples[film.block++]=0;
                sceAudioOutOutput(film.audio,film.samples);
            }
            sceAudioOutOutput(film.audio,0);
        }
        plm_destroy(film.decoder);
        sceKernelClose(film.fd);
        film.decoder=NULL;
    }
}
static void path_for(char *path,int n){
    path[12]='0'+n/10;
    path[13]='0'+n%10;
}
static int start_movie(int n,int audio){
    char path[]="/app0/media/00.mpg";
    path_for(path,n);
    used=0;media_error=0;
    memset(&film,0,sizeof film);
    film.fd=sceKernelOpen(path,0,0);
    if(film.fd<0)return 0;
    long len=sceKernelLseek(film.fd,0,2);
    if(len<32||sceKernelLseek(film.fd,0,0)!=0){sceKernelClose(film.fd);return 0;}
    film.length=len;film.audio=audio;film.mute=audio<=0;
    plm_buffer_t *b=plm_buffer_create_with_callbacks(load_packets,seek_packets,tell_packets,len,&film);
    film.decoder=plm_create_with_buffer(b,1);
    plm_t *p=film.decoder;
    if(!plm_has_headers(p)||media_error||!plm_get_width(p)||plm_get_framerate(p)<=0||
       (plm_get_num_audio_streams(p)&&plm_get_samplerate(p)!=48000)){
        finish_movie(0);return 0;
    }
    plm_set_video_decode_callback(p,picture,&film);
    plm_set_audio_decode_callback(p,music,&film);
    return 1;
}
static void paint_movie(U *dst){
    if(!film.width){rect(dst,0,0,W,H,0xff000000);return;}
    U w=W,h=H;
    if(film.width*H>film.height*W)h=W*film.height/film.width;
    else w=H*film.width/film.height;
    if(!w||!h){media_error=1;return;}
    U x0=(W-w)/2,y0=(H-h)/2;
    if(w<W||h<H)rect(dst,0,0,W,H,0xff000000);
    U cols[W];
    for(U x=0;x<w;x++)cols[x]=x*film.width/w;
    for(U y=0;y<h;y++){
        U *row=pixels+(y*film.height/h)*film.width;
        for(U x=0;x<w;x++)dst[offset(x+x0,y+y0)]=row[cols[x]]|0xff000000;
    }
}
