// SPDX-License-Identifier: GPL-3.0-or-later
// Posters and channel logos: JPEG and WebP through FFmpeg, PNG in this file
// because FFmpeg would need zlib for it.
#include "picture.h"
#include "online.h"
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char Byte;
enum {FILE_LIMIT=4*1024*1024,SIDE=6000,AREA=6*1000*1000};
typedef struct {int w,h;Byte *px;} Image;      // R G B A
typedef struct {const Byte *in,*end;Byte *out;size_t n,cap;unsigned hold;int count,bad;} Flate;
typedef struct {unsigned short count[16],symbol[288];} Code;
static int bits(Flate *z,int n){
    while(z->count<n){
        if(z->in>=z->end){z->bad=1;return 0;}
        z->hold|=(unsigned)*z->in++<<z->count;z->count+=8;
    }
    int v=z->hold&((1u<<n)-1);
    z->hold>>=n;z->count-=n;
    return v;
}
static int build(Code *c,const Byte *len,int n){
    unsigned short at[16];int left=1;
    memset(c->count,0,sizeof c->count);
    for(int i=0;i<n;i++)c->count[len[i]]++;
    for(int i=1;i<16;i++){left=2*left-c->count[i];if(left<0)return 0;}
    at[1]=0;
    for(int i=1;i<15;i++)at[i+1]=at[i]+c->count[i];
    for(int i=0;i<n;i++)if(len[i])c->symbol[at[len[i]]++]=i;
    c->count[0]=0;
    return 1;
}
static int decode(Flate *z,const Code *c){
    int code=0,first=0,index=0;
    for(int len=1;len<16;len++){
        code|=bits(z,1);
        if(z->bad)return -1;
        int n=c->count[len];
        if(code-n<first)return c->symbol[index+code-first];
        index+=n;first=(first+n)<<1;code<<=1;
    }
    z->bad=1;return -1;
}
static int codes(Flate *z,const Code *l,const Code *d){
    static const short base[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const short extra[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const short far[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    for(;;){
        int s=decode(z,l);
        if(z->bad)return 0;
        if(s==256)return 1;
        if(s<256){if(z->n>=z->cap)return 1;z->out[z->n++]=s;continue;}
        s-=257;if(s>=29)return 0;
        int len=base[s]+bits(z,extra[s]),t=decode(z,d);
        if(z->bad||t>=30)return 0;
        size_t back=far[t]+bits(z,t<4?0:t/2-1);
        if(z->bad||back>z->n)return 0;
        while(len--&&z->n<z->cap){z->out[z->n]=z->out[z->n-back];z->n++;}
    }
}
static int inflate(const Byte *in,size_t size,Byte *out,size_t cap){
    if(size<6||(in[0]&15)!=8||(in[0]*256+in[1])%31||(in[1]&32))return 0;
    Flate z={in+2,in+size,out,0,cap,0,0,0};
    int last=0;
    while(!last&&!z.bad&&z.n<cap){
        last=bits(&z,1);
        int type=bits(&z,2);
        Code l,d;Byte len[320];
        if(type==0){
            z.hold=0;z.count=0;
            if(z.end-z.in<4)return 0;
            size_t n=z.in[0]|z.in[1]<<8;
            if((n^0xffff)!=(size_t)(z.in[2]|z.in[3]<<8))return 0;
            z.in+=4;
            if((size_t)(z.end-z.in)<n)return 0;
            size_t take=n<cap-z.n?n:cap-z.n;
            memcpy(out+z.n,z.in,take);z.n+=take;z.in+=n;
            continue;
        }
        if(type==1){
            for(int i=0;i<288;i++)len[i]=i<144?8:i<256?9:i<280?7:8;
            build(&l,len,288);
            memset(len,5,30);build(&d,len,30);
        }else if(type==2){
            static const Byte order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            int nl=bits(&z,5)+257,nd=bits(&z,5)+1,nc=bits(&z,4)+4;
            if(z.bad||nl>286||nd>30)return 0;
            memset(len,0,sizeof len);
            for(int i=0;i<nc;i++)len[order[i]]=bits(&z,3);
            if(!build(&l,len,19))return 0;
            memset(len,0,sizeof len);
            for(int i=0;i<nl+nd;){
                int s=decode(&z,&l),old=0,n=1;
                if(z.bad)return 0;
                if(s<16){len[i++]=s;continue;}
                if(s==16){if(!i)return 0;old=len[i-1];n=3+bits(&z,2);}
                else n=s==17?3+bits(&z,3):11+bits(&z,7);
                if(z.bad||i+n>nl+nd)return 0;
                while(n--)len[i++]=old;
            }
            if(!len[256]||!build(&l,len,nl)||!build(&d,len+nl,nd))return 0;
        }else return 0;
        if(!codes(&z,&l,&d))return 0;
    }
    return z.n==cap;
}
static unsigned word(const Byte *p){return (unsigned)p[0]<<24|p[1]<<16|p[2]<<8|p[3];}
static int png(Byte *file,int size,Image *im){
    if(size<45||memcmp(file+12,"IHDR",4)||word(file+8)!=13)return 0;
    unsigned w=word(file+16),h=word(file+20);
    int depth=file[24],type=file[25];
    if(!w||!h||w>SIDE||h>SIDE||(size_t)w*h>AREA||file[26]||file[27]||file[28])return 0;
    int channels=type==0||type==3?1:type==2?3:type==4?2:type==6?4:0;
    if(!channels||(depth!=8&&depth!=16&&!(channels==1&&(depth==1||depth==2||depth==4)))||(type==3&&depth==16))return 0;
    Byte palette[256][4];
    for(int i=0;i<256;i++){palette[i][0]=palette[i][1]=palette[i][2]=0;palette[i][3]=255;}
    size_t packed=0;
    // Image data may be split into many chunks. Join them at the start of the file.
    for(int at=33;at+12<=size;){
        unsigned n=word(file+at);const Byte *name=file+at+4;Byte *body=file+at+8;
        if(n>(unsigned)(size-at-12))break;
        if(!memcmp(name,"PLTE",4))for(unsigned i=0;i<n/3&&i<256;i++)memcpy(palette[i],body+3*i,3);
        else if(!memcmp(name,"tRNS",4)&&type==3)for(unsigned i=0;i<n&&i<256;i++)palette[i][3]=body[i];
        else if(!memcmp(name,"IDAT",4)){memmove(file+packed,body,n);packed+=n;}
        else if(!memcmp(name,"IEND",4))break;
        at+=12+n;
    }
    size_t row=((size_t)w*channels*depth+7)/8,step=(channels*depth+7)/8;
    Byte *raw=malloc((row+1)*h);
    im->px=malloc((size_t)w*h*4);im->w=w;im->h=h;
    int ok=raw&&im->px&&inflate(file,packed,raw,(row+1)*h);
    for(unsigned y=0;ok&&y<h;y++){
        Byte *line=raw+y*(row+1)+1,*up=y?line-row-1:NULL;
        int filter=line[-1];
        if(filter>4){ok=0;break;}
        for(size_t i=0;filter&&i<row;i++){
            int a=i>=step?line[i-step]:0,b=up?up[i]:0,c=up&&i>=step?up[i-step]:0,add=a;
            if(filter==2)add=b;
            else if(filter==3)add=(a+b)/2;
            else if(filter==4){
                int p=a+b-c,pa=abs(p-a),pb=abs(p-b),pc=abs(p-c);
                add=pa<=pb&&pa<=pc?a:pb<=pc?b:c;
            }
            line[i]+=add;
        }
        Byte *to=im->px+(size_t)y*w*4;
        for(unsigned x=0;x<w;x++,to+=4){
            if(depth<8){
                int v=line[x*depth/8]>>(8-depth-x*depth%8)&((1<<depth)-1);
                if(type==3)memcpy(to,palette[v],4);
                else{to[0]=to[1]=to[2]=v*255/((1<<depth)-1);to[3]=255;}
                continue;
            }
            const Byte *s=line+(size_t)x*step;int k=depth/8;      // high byte of 16 bit samples
            if(type==3)memcpy(to,palette[s[0]],4);
            else if(channels<3){to[0]=to[1]=to[2]=s[0];to[3]=channels==2?s[k]:255;}
            else{to[0]=s[0];to[1]=s[k];to[2]=s[2*k];to[3]=channels==4?s[3*k]:255;}
        }
    }
    free(raw);
    return ok;
}
static Byte clamp(int v){return v<0?0:v>255?255:v;}
static int from_frame(const AVFrame *f,Image *im){
    const AVPixFmtDescriptor *d=av_pix_fmt_desc_get(f->format);
    if(!d||f->width<1||f->height<1||f->width>SIDE||f->height>SIDE||(size_t)f->width*f->height>AREA)return 0;
    if(d->comp[0].depth!=8||(d->flags&(AV_PIX_FMT_FLAG_PAL|AV_PIX_FMT_FLAG_BITSTREAM|AV_PIX_FMT_FLAG_HWACCEL)))return 0;
    im->w=f->width;im->h=f->height;im->px=malloc((size_t)im->w*im->h*4);
    if(!im->px)return 0;
    int rgb=d->flags&AV_PIX_FMT_FLAG_RGB,alpha=d->flags&AV_PIX_FMT_FLAG_ALPHA,n=d->nb_components;
    int full=f->color_range==AVCOL_RANGE_JPEG||f->format==AV_PIX_FMT_YUVJ420P||f->format==AV_PIX_FMT_YUVJ422P||
        f->format==AV_PIX_FMT_YUVJ444P||f->format==AV_PIX_FMT_YUVJ440P||n<3;
    for(int y=0;y<im->h;y++){
        const Byte *row[4]={0};
        for(int c=0;c<n;c++){
            int chroma=!rgb&&n>2&&(c==1||c==2);
            row[c]=f->data[d->comp[c].plane]+(chroma?y>>d->log2_chroma_h:y)*f->linesize[d->comp[c].plane]+d->comp[c].offset;
        }
        Byte *to=im->px+(size_t)y*im->w*4;
        for(int x=0;x<im->w;x++,to+=4){
            int v[4]={0,0,0,255};
            for(int c=0;c<n;c++){
                int chroma=!rgb&&n>2&&(c==1||c==2);
                v[c]=row[c][(chroma?x>>d->log2_chroma_w:x)*d->comp[c].step];
            }
            if(n<3){to[0]=to[1]=to[2]=v[0];to[3]=n==2?v[1]:255;continue;}
            if(rgb){to[0]=v[0];to[1]=v[1];to[2]=v[2];}
            else{
                int l=full?256*v[0]:298*(v[0]-16),b=v[1]-128,r=v[2]-128;
                to[0]=clamp((l+(full?359:409)*r+128)>>8);
                to[1]=clamp((l-(full?88:100)*b-(full?183:208)*r+128)>>8);
                to[2]=clamp((l+(full?454:516)*b+128)>>8);
            }
            to[3]=alpha?v[3]:255;
        }
    }
    return 1;
}
static int coded(Byte *file,int size,enum AVCodecID id,Image *im){
    const AVCodec *codec=avcodec_find_decoder(id);
    AVCodecContext *ctx=codec?avcodec_alloc_context3(codec):NULL;
    AVPacket *pkt=av_packet_alloc();AVFrame *frame=av_frame_alloc();
    int ok=0;
    if(ctx&&pkt&&frame){
        ctx->thread_count=1;ctx->max_pixels=AREA;
        // The buffer has room for the padding that decoders read past the end.
        memset(file+size,0,AV_INPUT_BUFFER_PADDING_SIZE);
        pkt->data=file;pkt->size=size;
        if(avcodec_open2(ctx,codec,NULL)>=0&&avcodec_send_packet(ctx,pkt)>=0){
            int rc=avcodec_receive_frame(ctx,frame);
            if(rc==AVERROR(EAGAIN)&&avcodec_send_packet(ctx,NULL)>=0)rc=avcodec_receive_frame(ctx,frame);
            ok=rc>=0&&from_frame(frame,im);
        }
    }
    av_frame_free(&frame);av_packet_free(&pkt);avcodec_free_context(&ctx);
    return ok;
}
// Average all source pixels of each target pixel. Logos keep their shape and
// transparency, posters fill the card.
static void shrink(const Image *im,unsigned *out,int w,int h,int cover,unsigned back){
    long tw=w,th=(long)im->h*w/im->w;
    if(cover?th<h:th>h){th=h;tw=(long)im->w*h/im->h;}
    if(tw<1)tw=1;
    if(th<1)th=1;
    long left=(w-tw)/2,top=(h-th)/2;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        unsigned *to=&out[y*w+x];
        long u=x-left,v=y-top;
        *to=back;
        if(u<0||v<0||u>=tw||v>=th)continue;
        long x0=u*im->w/tw,x1=(u+1)*im->w/tw,y0=v*im->h/th,y1=(v+1)*im->h/th;
        if(x1<=x0)x1=x0+1;
        if(y1<=y0)y1=y0+1;
        long sx=(x1-x0+7)/8,sy=(y1-y0+7)/8;              // at most 64 samples
        unsigned long r=0,g=0,b=0,a=0,n=0;
        for(long j=y0;j<y1;j+=sy)for(long i=x0;i<x1;i+=sx){
            const Byte *p=im->px+(j*im->w+i)*4;
            r+=p[0]*p[3];g+=p[1]*p[3];b+=p[2]*p[3];a+=p[3];n++;
        }
        unsigned long rest=255*n-a;
        *to=0xff000000|(unsigned)((r+(back&255)*rest)/(255*n))|(unsigned)((g+(back>>8&255)*rest)/(255*n))<<8|
            (unsigned)((b+(back>>16&255)*rest)/(255*n))<<16;
    }
}
static int load_picture(Byte *file,const char *url,unsigned *out,int w,int h,int cover,unsigned back,int (*halt)(void)){
    static const Byte sign[]={0x89,'P','N','G',13,10,26,10};
    int size=download(url,file,FILE_LIMIT,halt);
    if(size<=0)return size;
    Image im={0};int ok=0;
    if(size>12&&!memcmp(file,sign,8))ok=png(file,size,&im);
    else if(size>12&&file[0]==0xff&&file[1]==0xd8)ok=coded(file,size,AV_CODEC_ID_MJPEG,&im);
    else if(size>12&&!memcmp(file,"RIFF",4)&&!memcmp(file+8,"WEBP",4))ok=coded(file,size,AV_CODEC_ID_WEBP,&im);
    if(ok)shrink(&im,out,w,h,cover,back);
    free(im.px);
    return ok?1:-1;
}

// Several pictures are loaded at the same time, while the main loop goes on.
#ifdef ONYX_SIM
#define onyx_thread pthread_create
#else
extern int onyx_thread(pthread_t *,const pthread_attr_t *,void *(*)(void *),void *);
#endif
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work=PTHREAD_COND_INITIALIZER,idle=PTHREAD_COND_INITIALIZER;
static Thumb *wanted[THUMBS];
static int count,active,halted,threads,finished;
static int halt(void){return __atomic_load_n(&halted,__ATOMIC_RELAXED);}
static void *loader(void *ignored){
    Byte *file=malloc(FILE_LIMIT+AV_INPUT_BUFFER_PADDING_SIZE);
    pthread_mutex_lock(&lock);
    for(;;){
        Thumb *t=NULL;
        for(int i=0;i<count&&!t&&!halted;i++)if(wanted[i]->state==WANTED)t=wanted[i];
        if(!t||!file){pthread_cond_wait(&work,&lock);continue;}
        t->state=LOADING;active++;
        pthread_mutex_unlock(&lock);
        int got=load_picture(file,t->url,t->px,t->w,t->h,t->cover,t->back,halt);
        pthread_mutex_lock(&lock);
        t->state=got>0?READY:got<0?BROKEN:NOTHING;
        finished++;
        if(!--active)pthread_cond_broadcast(&idle);
    }
    return NULL;
}
void pictures_want(Thumb **list,int n){
    pthread_mutex_lock(&lock);
    // What is no longer visible does not need to be loaded.
    for(int i=0;i<count;i++)if(wanted[i]->state==WANTED)wanted[i]->state=NOTHING;
    halted=0;count=n;
    for(int i=0;i<n;i++){wanted[i]=list[i];if(list[i]->state==NOTHING)list[i]->state=WANTED;}
    while(threads<LOADERS){
        pthread_t id;
        if(onyx_thread(&id,NULL,loader,NULL))break;
        pthread_detach(id);threads++;
    }
    pthread_cond_broadcast(&work);
    pthread_mutex_unlock(&lock);
}
void pictures_stop(void){
    pthread_mutex_lock(&lock);
    __atomic_store_n(&halted,1,__ATOMIC_RELAXED);
    for(int i=0;i<count;i++)if(wanted[i]->state==WANTED)wanted[i]->state=NOTHING;
    count=0;
    while(active)pthread_cond_wait(&idle,&lock);
    pthread_mutex_unlock(&lock);
}
int pictures_finished(void){
    pthread_mutex_lock(&lock);int n=finished;pthread_mutex_unlock(&lock);
    return n;
}
#ifdef ONYX_SIM
static int never(void){return 0;}
int load_image(const char *url,unsigned *out,int w,int h,int cover,unsigned back){
    static Byte file[FILE_LIMIT+AV_INPUT_BUFFER_PADDING_SIZE];
    return load_picture(file,url,out,w,h,cover,back,never);
}
#endif