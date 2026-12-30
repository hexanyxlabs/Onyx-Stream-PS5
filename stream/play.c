// SPDX-License-Identifier: GPL-3.0-or-later
// Playback on several threads. One reads the network, one decodes pictures and
// prepares them for the screen with some helpers, one feeds the sound output.
// The main loop only takes finished pictures. The sound is the clock.
#include "net.h"
#include "play.h"
#include "store.h"
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
extern unsigned long sceKernelGetProcessTime(void);
extern int sceAudioOutOutput(int,const void*),sceKernelUsleep(unsigned);
#ifdef ONYX_SIM
#define onyx_thread pthread_create
#else
extern int onyx_thread(pthread_t *,const pthread_attr_t *,void *(*)(void *),void *);
#endif
enum {W=1920,H=1080,FRAME=1920*1152,SLOTS=6,HELPERS=3,STREAMS=64,QUEUE=8192,CAPTIONS=64,BUFFER=40*1024*1024};
#define NONE AV_NOPTS_VALUE
typedef struct {AVPacket *pkt[QUEUE];int head,n;long bytes;} Queue;
static struct {
    AVFormatContext *fmt;
    AVCodecContext *v,*text;
    int vi,ai,si,audio;
    pthread_t thread[3+HELPERS];
    AVStream *st[STREAMS];                      // the array in fmt may move while reading
    int threads,helpers,quit,opening,eof,lost,seekable;
    int vserial,aserial,vdone,adone;
    int ask,ask_audio,ask_text;                 // for the reader
    int64_t ask_time,target,skip,start,length;  // target: a jump the reader is working on
    int64_t origin,paused,waiting;
    int clocked,fresh,frames,dropped,late,head,n;
    int64_t pts[SLOTS],len[SLOTS],at,shown_at;
    unsigned long deadline;
    long converting;int converted;
} p;
static Queue vq,aq;
static unsigned *slot[SLOTS];
static Caption caption[CAPTIONS];
static int caption_next;
static Track track[2][TRACKS];
static int tracks[2];
static char want_language[4];
static int want_text;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static void enter(void){pthread_mutex_lock(&lock);}
static void leave(void){pthread_mutex_unlock(&lock);}
static void wake(void){pthread_cond_broadcast(&changed);}
static void rest(void){pthread_cond_wait(&changed,&lock);}
static int64_t now(void){return sceKernelGetProcessTime();}
static int interrupt(void *ignored){
    return __atomic_load_n(&p.quit,__ATOMIC_RELAXED)||(p.opening&&cancelled())||sceKernelGetProcessTime()>=p.deadline;
}
static void patience(int sec){p.deadline=sceKernelGetProcessTime()+(unsigned long)sec*1000000;}

// Queues between the threads. The lock is held.
static void push(Queue *q,AVPacket *pkt){
    q->pkt[(q->head+q->n++)%QUEUE]=pkt;q->bytes+=pkt->size+200;
}
static AVPacket *pop(Queue *q){
    if(!q->n)return NULL;
    AVPacket *pkt=q->pkt[q->head];
    q->head=(q->head+1)%QUEUE;q->n--;q->bytes-=pkt->size+200;
    return pkt;
}
static void empty(Queue *q){
    for(AVPacket *pkt;(pkt=pop(q));)av_packet_free(&pkt);
}
static int filled(void){
    if(vq.bytes+aq.bytes>BUFFER||vq.n>QUEUE-8||aq.n>QUEUE-8)return 1;
    return vq.n>1500&&(p.ai<0||aq.n>1200);
}
// Where playback is, or where it will go on after a jump. The lock is held.
static int64_t place(void){
    return p.ask_time!=NONE?p.ask_time:p.target!=NONE?p.target:p.fresh&&p.skip!=NONE?p.skip:p.at;
}
static int64_t clock_time(void){return (p.paused?p.paused:now())-p.origin;}
static int64_t media_time(int64_t pts,int stream){
    return pts==NONE?NONE:av_rescale_q(pts,p.st[stream]->time_base,AV_TIME_BASE_Q)-p.start;
}

// Subtitles. Text comes as ASS events, pictures with a palette.
static void drop_captions(void){
    for(int i=0;i<CAPTIONS;i++)free(caption[i].px);
    memset(caption,0,sizeof caption);caption_next=0;
}
static Caption *new_caption(void){
    Caption *c=&caption[caption_next++%CAPTIONS];
    free(c->px);memset(c,0,sizeof *c);
    return c;
}
static void plain_text(char *out,int size,const char *s){
    int n=0;
    for(int skip=8;skip&&*s;s++)if(*s==',')skip--;       // the text is the ninth field
    while(*s&&n<size-4){
        if(*s=='{'){const char *end=strchr(s,'}');if(end){s=end+1;continue;}}
        if(*s=='<'&&(s[1]=='/'||(s[1]|32)=='i'||(s[1]|32)=='b'||(s[1]|32)=='u'||(s[1]|32)=='f')){
            const char *end=strchr(s,'>');if(end){s=end+1;continue;}
        }
        if(*s=='\\'&&(s[1]=='N'||s[1]=='n')){out[n++]='\n';s+=2;continue;}
        if(*s=='\\'&&s[1]=='h'){out[n++]=' ';s+=2;continue;}
        if(*s!='\r')out[n++]=*s;
        s++;
    }
    while(n&&(out[n-1]=='\n'||out[n-1]==' '))n--;
    out[n]=0;
}
static void subtitle(AVPacket *pkt){
    AVSubtitle sub={0};int got=0;
    if(!p.text||avcodec_decode_subtitle2(p.text,&sub,&got,pkt)<0||!got)return;
    int64_t from=media_time(pkt->pts==NONE?pkt->dts:pkt->pts,pkt->stream_index);
    if(from==NONE)from=clock_time();
    from+=sub.start_display_time*1000LL;
    int64_t to=sub.end_display_time&&sub.end_display_time!=UINT32_MAX?from+(sub.end_display_time-sub.start_display_time)*1000LL:0;
    if(pkt->duration>0&&!to)to=from+av_rescale_q(pkt->duration,p.st[pkt->stream_index]->time_base,AV_TIME_BASE_Q);
    enter();
    // Pictures stay until the next event of the stream.
    for(int i=0;i<CAPTIONS;i++)if(caption[i].open&&caption[i].from<from){
        if(caption[i].to>from)caption[i].to=from;
        caption[i].open=0;
    }
    for(unsigned i=0;i<sub.num_rects;i++){
        const AVSubtitleRect *r=sub.rects[i];
        if(r->type==SUBTITLE_BITMAP&&r->w>0&&r->h>0&&r->w<=4096&&r->h<=2304&&r->data[0]&&r->data[1]){
            unsigned *px=malloc((size_t)r->w*r->h*4);
            if(!px)continue;
            const uint32_t *colors=(const uint32_t*)r->data[1];
            for(int y=0;y<r->h;y++)for(int x=0;x<r->w;x++){
                unsigned c=colors[r->data[0][y*r->linesize[0]+x]];    // A R G B
                px[y*r->w+x]=(c&0xff00ff00)|(c>>16&255)|(c&255)<<16;
            }
            Caption *c=new_caption();
            c->from=from;c->to=to?to:from+30000000;c->open=1;c->px=px;
            c->x=r->x;c->y=r->y;c->w=r->w;c->h=r->h;
            c->width=p.text->width>0?p.text->width:p.v&&p.v->width>0?p.v->width:720;
            c->height=p.text->height>0?p.text->height:p.v&&p.v->height>0?p.v->height:576;
        }else if(r->ass){
            char text[sizeof caption[0].text];
            plain_text(text,sizeof text,r->ass);
            if(!*text)continue;
            Caption *c=new_caption();
            c->from=from;c->to=to?to:from+4000000;
            memcpy(c->text,text,sizeof text);
        }
    }
    leave();
    avsubtitle_free(&sub);
}
void captions(void (*draw)(const Caption *)){
    enter();
    int64_t t=p.at;
    if(p.si>=0)for(int i=0;i<CAPTIONS;i++){
        const Caption *c=&caption[(caption_next+i)%CAPTIONS];
        if(c->to>t&&c->from<=t)draw(c);
    }
    leave();
}

static AVCodecContext *decoder(int ix,int threads){
    if(ix<0||ix>=STREAMS||!p.st[ix])return NULL;
    AVStream *st=p.st[ix];
    AVCodecParameters *par=st->codecpar;
    const AVCodec *codec=avcodec_find_decoder(par->codec_id);
    if(!codec)return NULL;
    AVCodecContext *ctx=avcodec_alloc_context3(codec);
    if(!ctx)return NULL;
    ctx->thread_count=threads;ctx->thread_type=FF_THREAD_FRAME|FF_THREAD_SLICE;ctx->max_pixels=4096*2304;
    if(avcodec_parameters_to_context(ctx,par)<0){avcodec_free_context(&ctx);return NULL;}
    ctx->pkt_timebase=st->time_base;
    if(avcodec_open2(ctx,codec,NULL)<0)avcodec_free_context(&ctx);
    return ctx;
}
static void choose_streams(void){
    for(unsigned i=0;i<p.fmt->nb_streams;i++)
        p.fmt->streams[i]->discard=(int)i==p.vi||(int)i==p.ai||(int)i==p.si?AVDISCARD_DEFAULT:AVDISCARD_ALL;
}

// First thread: the network.
static void requests(void){                       // the lock is held
    int64_t to=p.ask_time;int audio=p.ask_audio,text=p.ask_text,seeking=to!=NONE,moved=0;
    p.ask=0;p.ask_time=NONE;p.target=to;
    int other_audio=audio!=p.ai,other_text=text!=p.si;
    leave();
    if(other_text){
        avcodec_free_context(&p.text);
        p.text=decoder(text,1);
    }
    enter();p.si=p.text?text:-1;p.ai=audio;leave();
    choose_streams();
    if(seeking){
        patience(12);
        moved=av_seek_frame(p.fmt,-1,to+p.start,AVSEEK_FLAG_BACKWARD)>=0;
        store_log(moved?"seek":"seek failed",(int)(to/1000000));
    }
    enter();p.target=NONE;
    if(moved){
        empty(&vq);empty(&aq);p.vserial++;p.aserial++;p.n=0;p.eof=p.vdone=p.adone=0;
        p.skip=to;p.clocked=0;p.fresh=1;p.waiting=now();p.lost=0;
        drop_captions();
    }else if(other_audio){empty(&aq);p.aserial++;p.adone=0;}
    if(other_text&&!moved)drop_captions();
    wake();
}
static void *reader(void *ignored){
    int failures=0;
    enter();
    while(!p.quit){
        if(p.ask){requests();failures=0;continue;}
        if(p.eof||filled()){rest();continue;}
        leave();
        AVPacket *pkt=av_packet_alloc();
        patience(15);
        int rc=pkt?av_read_frame(p.fmt,pkt):AVERROR(ENOMEM);
        if(rc>=0&&pkt->stream_index==p.si)subtitle(pkt);
        enter();
        if(rc>=0){
            failures=0;
            if(pkt->stream_index==p.vi)push(&vq,pkt),pkt=NULL;
            else if(pkt->stream_index==p.ai)push(&aq,pkt),pkt=NULL;
        }else if(rc==AVERROR(EAGAIN)||(rc==AVERROR_INVALIDDATA&&++failures<250)){
            leave();sceKernelUsleep(5000);enter();
        }else if(!p.ask&&!p.quit){
            if(rc!=AVERROR_EOF){p.lost=1;store_log("connection code",rc);}
            p.eof=1;
        }
        wake();
        if(pkt){leave();av_packet_free(&pkt);enter();}
    }
    leave();
    return NULL;
}

// Conversion to the screen layout. The rows of a picture are shared between
// the decoder thread and the helpers.
static struct {
    const AVFrame *f;unsigned *out;
    int w,h,x0,y0,fw,fh,cw,ch,deep,field;
    int luma,black,rv,gu,gv,bu,row,busy,turn;
    short lx[W],cx[W];unsigned char lf[W],cf[W];
} job;
static pthread_mutex_t job_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t job_start=PTHREAD_COND_INITIALIZER,job_end=PTHREAD_COND_INITIALIZER;
static unsigned group_x[128],group_y[128];
static void tables(void){
    for(unsigned i=0;i<128;i++){
        unsigned a=4*i,b=i;
        group_x[i]=((a&4)<<3)|((a&24)<<3)|((a>>6&1)<<8)|((a>>5&1)<<9)|((a&16)<<7)|((a&448)<<7);
        group_y[i]=((b&7)<<2)|((b&24)<<3)|((b>>5&1)<<8)|((b>>6&1)<<9)|((b&8)<<7)|((b&64)<<6);
    }
}
static void scale_steps(short *at,unsigned char *part,int from,int to){
    for(int x=0;x<to;x++){
        int pos=(int)(((2*x+1)*(int64_t)from*128)/to)-128;
        if(pos<0)pos=0;
        at[x]=pos>>8;part[x]=(pos&255)>>1;
        if(at[x]>=from-1){at[x]=from-1;part[x]=0;}
    }
}
static int arrange(const AVFrame *f,unsigned *out){
    const AVPixFmtDescriptor *d=av_pix_fmt_desc_get(f->format);
    if(!d||d->nb_components<3||d->flags&(AV_PIX_FMT_FLAG_RGB|AV_PIX_FMT_FLAG_BE|AV_PIX_FMT_FLAG_HWACCEL)||
       !(d->flags&AV_PIX_FMT_FLAG_PLANAR)||d->comp[1].plane!=1||d->comp[1].step>2||d->comp[1].step!=1+(d->comp[0].depth>8))return 0;
    if(f->width<2||f->height<2||f->width>4096||f->height>2304)return 0;
    int64_t sw=f->width,sh=f->height;
    // Anamorphic SD channels store 16:9 pictures in 720x576 or 720x480.
    AVRational sar=f->sample_aspect_ratio;
    if(sar.num<=0||sar.den<=0)sar=p.st[p.vi]->sample_aspect_ratio;
    if(sar.num>0&&sar.den>0&&sar.num<4LL*sar.den&&sar.den<4LL*sar.num)sw=sw*sar.num/sar.den;
    int w=W,h=H;
    if(sw*H>sh*W)h=W*sh/sw;else w=H*sw/sh;
    if(w<2)w=2;
    if(h<2)h=2;
    int cw=AV_CEIL_RSHIFT(f->width,d->log2_chroma_w);
    if(job.w!=w||job.fw!=f->width||job.cw!=cw){scale_steps(job.lx,job.lf,f->width,w);scale_steps(job.cx,job.cf,cw,w);}
    job.f=f;job.out=out;job.w=w;job.h=h;job.x0=(W-w)/2;job.y0=(H-h)/2;job.fw=f->width;job.cw=cw;
    // Two fields of an interlaced picture show different moments. Use one.
    job.field=(f->flags&AV_FRAME_FLAG_INTERLACED)&&f->height>=480;
    job.fh=f->height>>job.field;job.ch=AV_CEIL_RSHIFT(f->height,d->log2_chroma_h)>>job.field;
    job.deep=d->comp[0].depth-8;
    // Red from V, green from U and V, blue from U. Unmarked HD video is BT.709.
    static const int matrix[3][4]={{409,100,208,516},{459,55,136,541},{430,48,167,548}};
    const int *m=matrix[f->colorspace==AVCOL_SPC_BT2020_NCL?2:
        f->colorspace==AVCOL_SPC_BT709||(f->colorspace==AVCOL_SPC_UNSPECIFIED&&f->height>=720)?1:0];
    int full=f->color_range==AVCOL_RANGE_JPEG||f->format==AV_PIX_FMT_YUVJ420P||f->format==AV_PIX_FMT_YUVJ422P||f->format==AV_PIX_FMT_YUVJ444P;
    job.luma=full?256:298;job.black=full?0:16;
    job.rv=m[0];job.gu=m[1];job.gv=m[2];job.bu=m[3];
    if(full){job.rv=job.rv*224/255;job.gu=job.gu*224/255;job.gv=job.gv*224/255;job.bu=job.bu*224/255;}
    return 1;
}
typedef struct {int at[3][2],turn[3];unsigned char data[3][2][W+64];} Rows;
static const unsigned char *source_row(Rows *r,int c,int j){
    const AVFrame *f=job.f;
    const unsigned char *in=f->data[c]+(long)(j<<job.field)*f->linesize[c];
    int from=c?job.cw:job.fw,same=from==job.w;
    if(same&&!job.deep)return in;
    for(int k=0;k<2;k++)if(r->at[c][k]==j+1){r->turn[c]=!k;return r->data[c][k];}
    int k=r->turn[c];
    unsigned char *restrict out=r->data[c][k];
    r->at[c][k]=j+1;r->turn[c]=!k;
    const short *restrict at=c?job.cx:job.lx;const unsigned char *restrict part=c?job.cf:job.lf;
    int n=job.w,shift=job.deep;
    if(shift){
        const uint16_t *restrict in2=(const uint16_t*)in;
        if(same)for(int x=0;x<n;x++)out[x]=in2[x]>>shift;
        else for(int x=0;x<n;x++){int i=at[x],q=part[x];out[x]=(in2[i]*(128-q)+in2[i+(q>0)]*q+64)>>(7+shift);}
    }else for(int x=0;x<n;x++){int i=at[x],q=part[x];out[x]=(in[i]*(128-q)+in[i+(q>0)]*q+64)>>7;}
    return out;
}
static inline int limit(int v){return v<0?0:v>255?255:v;}
__attribute__((target("avx2")))
static void mix_row(unsigned *restrict to,const unsigned char *restrict l0,const unsigned char *restrict l1,
        const unsigned char *restrict u0,const unsigned char *restrict u1,const unsigned char *restrict v0,const unsigned char *restrict v1,
        int lf,int cf,int n){
    int luma=job.luma,add=128-job.black*luma,rv=job.rv,gu=job.gu,gv=job.gv,bu=job.bu,lg=128-lf,cg=128-cf;
    for(int x=0;x<n;x++){
        int y=((l0[x]*lg+l1[x]*lf+64)>>7)*luma+add;
        int u=((u0[x]*cg+u1[x]*cf+64)>>7)-128,v=((v0[x]*cg+v1[x]*cf+64)>>7)-128;
        int r=limit((y+rv*v)>>8),g=limit((y-gu*u-gv*v)>>8),b=limit((y+bu*u)>>8);
        to[x]=0xff000000u|r|g<<8|b<<16;
    }
}
static void convert_rows(int from,int to){
    unsigned line[W] __attribute__((aligned(32)));
    Rows rows;
    memset(rows.at,0,sizeof rows.at);memset(rows.turn,0,sizeof rows.turn);
    for(int y=from;y<to;y++){
        int v=y-job.y0;
        if(v<0||v>=job.h||job.w<W)for(int x=0;x<W;x++)line[x]=0xff000000;
        if(v>=0&&v<job.h){
            int a=(int)(((2*v+1)*(int64_t)job.fh*128)/job.h)-128,b=(int)(((2*v+1)*(int64_t)job.ch*128)/job.h)-128;
            if(a<0)a=0;
            if(b<0)b=0;
            int j=a>>8,k=b>>8,lf=(a&255)>>1,cf=(b&255)>>1;
            if(j>=job.fh-1){j=job.fh-1;lf=0;}
            if(k>=job.ch-1){k=job.ch-1;cf=0;}
            const unsigned char *row[6];
            row[0]=source_row(&rows,0,j);row[1]=lf?source_row(&rows,0,j+1):row[0];
            for(int c=1;c<3;c++){row[2*c]=source_row(&rows,c,k);row[2*c+1]=cf?source_row(&rows,c,k+1):row[2*c];}
            mix_row(line+job.x0,row[0],row[1],row[2],row[3],row[4],row[5],lf,cf,job.w);
        }
        unsigned base=(y/128)*128*W,part=group_y[y&127];
        for(int x=0;x<W;x+=4)memcpy(job.out+base+x/512*65536+(group_x[(x&511)>>2]^part),line+x,16);
    }
}
static void share(void){
    for(;;){
        int from=__atomic_fetch_add(&job.row,24,__ATOMIC_RELAXED);
        if(from>=H)return;
        convert_rows(from,from+24>H?H:from+24);
    }
}
static void *helper(void *ignored){
    int turn=0;
    pthread_mutex_lock(&job_lock);
    for(;;){
        while(job.turn==turn&&!p.quit)pthread_cond_wait(&job_start,&job_lock);
        if(p.quit)break;
        turn=job.turn;
        pthread_mutex_unlock(&job_lock);
        share();
        pthread_mutex_lock(&job_lock);
        if(!--job.busy)pthread_cond_signal(&job_end);
    }
    pthread_mutex_unlock(&job_lock);
    return NULL;
}
static int convert(const AVFrame *f,unsigned *out){
    if(!arrange(f,out))return 0;
    pthread_mutex_lock(&job_lock);
    job.row=0;job.busy=p.helpers;job.turn++;
    pthread_cond_broadcast(&job_start);
    pthread_mutex_unlock(&job_lock);
    share();
    pthread_mutex_lock(&job_lock);
    while(job.busy>0&&!p.quit)pthread_cond_wait(&job_end,&job_lock);
    pthread_mutex_unlock(&job_lock);
    return 1;
}

// Second thread: pictures.
static int show_later(AVFrame *f,int serial,int64_t *last){
    int64_t len=f->duration>0?av_rescale_q(f->duration,p.st[p.vi]->time_base,AV_TIME_BASE_Q):0;
    if(len<8000||len>200000)len=40000;
    int64_t pts=media_time(f->best_effort_timestamp,p.vi);
    if(pts==NONE)pts=*last==NONE?0:*last+len;
    *last=pts;
    enter();
    if(p.skip!=NONE&&pts+len/2<p.skip){
        p.v->skip_frame=p.skip-pts>1500000?AVDISCARD_NONREF:AVDISCARD_DEFAULT;   // on the way to the target
        leave();return 1;
    }
    // Leave out pictures that can no longer be in time, but never too many.
    int64_t behind=p.clocked&&!p.paused&&!p.fresh?clock_time()-pts:0;
    if(behind>60000&&behind<4000000&&!p.n&&p.late<5){
        p.late++;p.dropped++;
        p.v->skip_frame=behind>200000?AVDISCARD_NONREF:AVDISCARD_DEFAULT;
        leave();return 1;
    }
    p.late=0;
    if(behind<=60000)p.v->skip_frame=AVDISCARD_DEFAULT;
    while(p.n>=SLOTS-1&&!p.quit&&serial==p.vserial)rest();
    int k=(p.head+p.n)%SLOTS,go=!p.quit&&serial==p.vserial;
    leave();
    if(!go)return 1;
    int64_t begun=now();
    if(!convert(f,slot[k]))return 0;
    enter();
    p.converting+=now()-begun;p.converted++;
    if(serial==p.vserial&&!p.quit){p.pts[k]=pts;p.len[k]=len;p.n++;wake();}
    leave();
    return 1;
}
static void *pictures(void *ignored){
    AVFrame *f=av_frame_alloc();
    int serial=0,ended=0,bad=0;int64_t last=NONE;
    enter();
    while(!p.quit&&f){
        if(serial!=p.vserial){
            serial=p.vserial;ended=0;last=NONE;bad=0;
            leave();avcodec_flush_buffers(p.v);enter();continue;
        }
        AVPacket *pkt=pop(&vq);
        if(!pkt&&(!p.eof||ended)){rest();continue;}
        wake();leave();
        int rc=avcodec_send_packet(p.v,pkt);
        if(!pkt)ended=1;
        av_packet_free(&pkt);
        // Live channels start between key frames and drop packets. Only give up
        // when nothing decodes for a long run of packets.
        if(rc<0&&rc!=AVERROR_EOF)bad++;
        while((rc=avcodec_receive_frame(p.v,f))>=0){
            bad=0;
            if(!show_later(f,serial,&last))bad=1000;
            av_frame_unref(f);
        }
        enter();
        if(serial==p.vserial&&(ended||bad>250)){if(bad>250){p.lost=p.eof=ended=1;empty(&vq);}p.vdone=1;wake();}
    }
    leave();
    av_frame_free(&f);
    return NULL;
}

// Third thread: sound. The output waits until the previous block has been played.
static struct {AVCodecContext *a;SwrContext *swr;int open,used;double next;short block[2048],pcm[16384];} s;
static void send_block(int serial){
    int64_t begin=now();
    enter();
    // Start together with the first picture.
    while(!p.quit&&serial==p.aserial&&(p.paused||(p.fresh&&p.v&&!p.vdone&&now()-begin<4000000))){
        if(p.paused){rest();begin=now();}
        else{leave();sceKernelUsleep(2000);enter();}
    }
    int go=!p.quit&&serial==p.aserial;
    leave();
    if(!go)return;
    int rc=sceAudioOutOutput(p.audio,s.block);
    enter();
    if(rc<0){p.adone=1;s.open=-2;}
    else if(serial==p.aserial&&!p.paused){
        int64_t origin=now()-(int64_t)s.next,off=origin-p.origin;
        if(!p.clocked||off>70000||off<-70000)p.origin=origin;else p.origin+=off/16;
        p.clocked=1;
    }
    leave();
    s.next+=1024*1000000.0/48000;
}
static void sound(AVFrame *f,int serial){
    if(!s.swr){
        AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
        if(swr_alloc_set_opts2(&s.swr,&stereo,AV_SAMPLE_FMT_S16,48000,&f->ch_layout,f->format,f->sample_rate,0,NULL)<0||
           swr_init(s.swr)<0){swr_free(&s.swr);return;}
    }
    uint8_t *out=(uint8_t*)s.pcm;
    int n=swr_convert(s.swr,&out,8192,(const uint8_t**)f->extended_data,f->nb_samples);
    if(n<=0){if(n<0)swr_free(&s.swr);return;}
    int64_t pts=media_time(f->best_effort_timestamp,p.ai);
    enter();int64_t skip=p.skip;leave();
    if(pts!=NONE){
        if(skip!=NONE&&pts+n*1000000LL/48000<skip){s.used=0;s.next=-1e18;return;}
        double begin=pts-s.used/2*1000000.0/48000,off=begin-s.next;
        if(off>60000||off<-60000){s.next=pts;s.used=0;}else s.next+=off/16;
    }
    for(int i=0;i<2*n;i++){
        s.block[s.used++]=s.pcm[i];
        if(s.used==2048){s.used=0;send_block(serial);}
    }
}
static void *listen_in(void *ignored){
    AVFrame *f=av_frame_alloc();
    int serial=-1,ended=0;
    memset(&s,0,sizeof s);s.open=-1;s.next=-1e18;
    enter();
    while(!p.quit&&f){
        if(serial!=p.aserial){
            int ix=p.ai;
            serial=p.aserial;ended=0;
            leave();
            if(s.open!=ix){avcodec_free_context(&s.a);s.a=decoder(ix,1);s.open=ix;}
            else if(s.a)avcodec_flush_buffers(s.a);
            swr_free(&s.swr);s.used=0;s.next=-1e18;
            enter();
            if(!s.a&&serial==p.aserial){p.adone=1;p.ai=-1;}
            continue;
        }
        AVPacket *pkt=pop(&aq);
        if(!pkt&&(!p.eof||ended)){rest();continue;}
        wake();leave();
        if(s.a&&s.open>=0){
            if(!pkt)ended=1;
            avcodec_send_packet(s.a,pkt);
            while(avcodec_receive_frame(s.a,f)>=0){sound(f,serial);av_frame_unref(f);}
        }else ended=1;
        av_packet_free(&pkt);
        enter();
        if(ended&&serial==p.aserial){p.adone=1;wake();}
    }
    leave();
    av_frame_free(&f);avcodec_free_context(&s.a);swr_free(&s.swr);
    return NULL;
}

// The interface for the main loop.
static const char *language_name(const char *code){
    static const char *const known[][2]={{"deu","Deutsch"},{"ger","Deutsch"},{"de","Deutsch"},{"eng","English"},{"en","English"},{"tur","T\xc3\xbcrk\xc3\xa7""e"},{"tr","T\xc3\xbcrk\xc3\xa7""e"},
        {"rus","\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9"},{"ru","\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9"},{"pol","Polski"},{"pl","Polski"},{"ron","Rom\xc3\xa2n\xc4\x83"},{"rum","Rom\xc3\xa2n\xc4\x83"},{"ro","Rom\xc3\xa2n\xc4\x83"},
        {"fra","Fran\xc3\xa7""ais"},{"fre","Fran\xc3\xa7""ais"},{"fr","Fran\xc3\xa7""ais"},{"spa","Espa\xc3\xb1ol"},{"es","Espa\xc3\xb1ol"},{"ita","Italiano"},{"it","Italiano"},
        {"nld","Nederlands"},{"dut","Nederlands"},{"por","Portugu\xc3\xaas"},{"ara","Arabic"},{"jpn","Japanese"},{"kor","Korean"},{"zho","Chinese"},{"chi","Chinese"},
        {"ukr","Ukrainian"},{"hrv","Hrvatski"},{"srp","Srpski"},{"bos","Bosanski"},{"sqi","Shqip"},{"alb","Shqip"},{"ell","Greek"},{"gre","Greek"},{"kur","Kurd\xc3\xae"},
        {"hun","Magyar"},{"ces","\xc4\x8c""e\xc5\xa1tina"},{"cze","\xc4\x8c""e\xc5\xa1tina"},{"swe","Svenska"},{"dan","Dansk"},{"nor","Norsk"},{"fin","Suomi"}};
    for(unsigned i=0;i<sizeof known/sizeof known[0];i++)if(!strcmp(known[i][0],code))return known[i][1];
    return code;
}
static int same_language(const char *a,const char *b){return *a&&*b&&!strcmp(language_name(a),language_name(b));}
static void list_tracks(void){
    tracks[0]=tracks[1]=0;memset(track,0,sizeof track);
    for(unsigned i=0;i<p.fmt->nb_streams&&i<STREAMS;i++){
        const AVStream *st=p.fmt->streams[i];
        int kind=st->codecpar->codec_type==AVMEDIA_TYPE_AUDIO?0:st->codecpar->codec_type==AVMEDIA_TYPE_SUBTITLE?1:-1;
        if(kind<0||tracks[kind]==TRACKS||!avcodec_find_decoder(st->codecpar->codec_id))continue;
        const AVDictionaryEntry *lang=av_dict_get(st->metadata,"language",NULL,0),*name=av_dict_get(st->metadata,"title",NULL,0);
        Track *t=&track[kind][tracks[kind]++];
        t->stream=i;t->forced=(st->disposition&AV_DISPOSITION_FORCED)!=0;
        snprintf(t->language,sizeof t->language,"%s",lang&&strcmp(lang->value,"und")?lang->value:"");
        const char *shown=*t->language?language_name(t->language):"";
        if(name&&*name->value&&strcmp(name->value,shown))snprintf(t->name,sizeof t->name,"%s%s%.60s",shown,*shown?"  ":"",name->value);
        else snprintf(t->name,sizeof t->name,"%s",shown);
        if(t->forced&&!strstr(t->name,"orced"))strncat(t->name,"  Forced",sizeof t->name-strlen(t->name)-1);
        if(!*t->name)snprintf(t->name,sizeof t->name,"%d",tracks[kind]);
    }
}
void prefer(const char *code,int text){snprintf(want_language,sizeof want_language,"%s",code);want_text=text;}
int track_count(int kind){return tracks[kind];}
const Track *track_info(int kind,int i){return &track[kind][i];}
int track_now(int kind){
    enter();int ix=kind?p.si:p.ai;leave();
    for(int i=0;i<tracks[kind];i++)if(track[kind][i].stream==ix)return i;
    return -1;
}
void track_select(int kind,int i){
    int ix=i<0||i>=tracks[kind]?-1:track[kind][i].stream;
    if(!p.threads||(!kind&&ix<0))return;
    enter();
    // The other one keeps its last choice, which the reader may not have seen yet.
    *(kind?&p.ask_text:&p.ask_audio)=ix;
    // The buffer holds only the old track, so read again from this position.
    if(p.seekable&&p.ask_time==NONE&&ix>=0)p.ask_time=place();
    p.ask=1;wake();leave();
}
void stop(void){
    enter();p.quit=1;wake();leave();
    pthread_mutex_lock(&job_lock);pthread_cond_broadcast(&job_start);pthread_cond_broadcast(&job_end);pthread_mutex_unlock(&job_lock);
    for(int i=0;i<p.threads;i++)pthread_join(p.thread[i],NULL);
    if(p.threads&&p.audio>0)sceAudioOutOutput(p.audio,NULL);
    if(p.frames){store_log("pictures shown",p.frames);store_log("pictures left out",p.dropped);}
    if(p.converted)store_log("microseconds to prepare one",(int)(p.converting/p.converted));
    empty(&vq);empty(&aq);drop_captions();
    avcodec_free_context(&p.v);avcodec_free_context(&p.text);
    if(p.fmt){patience(2);p.quit=0;avformat_close_input(&p.fmt);}
    memset(&p,0,sizeof p);memset(&job,0,sizeof job);
    tracks[0]=tracks[1]=0;
}
int start(const char *url,int audio){
    if(!valid(url))return INVALID;
    stop();
    tables();
    p.vi=p.ai=p.si=-1;p.skip=p.ask_time=p.target=NONE;p.audio=audio;
    for(int i=0;i<SLOTS;i++)if(!slot[i]&&!(slot[i]=av_malloc(FRAME*4)))return LARGE;
    p.fmt=avformat_alloc_context();
    if(!p.fmt)return LARGE;
    p.opening=1;
    p.fmt->interrupt_callback=(AVIOInterruptCB){interrupt,NULL};
    p.fmt->probesize=4*1024*1024;p.fmt->max_analyze_duration=3500000;
    AVDictionary *d=NULL;opts(&d,url,0);patience(25);
    av_dict_set(&d,"http_persistent","0",0);
    av_dict_set(&d,"http_multiple","0",0);
    av_dict_set(&d,"reconnect","1",0);
    av_dict_set(&d,"reconnect_streamed","1",0);
    av_dict_set(&d,"reconnect_delay_max","4",0);
    int rc=avformat_open_input(&p.fmt,url,NULL,&d);
    av_dict_free(&d);
    int err=rc<0?code(rc,0):UNSUPPORTED;
    if(rc<0||avformat_find_stream_info(p.fmt,NULL)<0)goto fail;
    list_tracks();
    for(unsigned i=0;i<p.fmt->nb_streams&&i<STREAMS;i++)p.st[i]=p.fmt->streams[i];
    p.vi=av_find_best_stream(p.fmt,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);
    if(p.vi<0||audio<=0)p.ai=-1;
    else p.ai=av_find_best_stream(p.fmt,AVMEDIA_TYPE_AUDIO,-1,p.vi,NULL,0);
    if(want_text)for(int pass=0;pass<2&&p.si<0;pass++)for(int i=0;i<tracks[1]&&p.si<0;i++)
        if(!track[1][i].forced&&(pass||same_language(track[1][i].language,want_language)))p.si=track[1][i].stream;
    if(p.vi<0||p.vi>=STREAMS||!(p.v=decoder(p.vi,p.st[p.vi]->codecpar->width>1920?10:6)))goto fail;
    p.text=decoder(p.si,1);
    if(!p.text)p.si=-1;
    if(p.ai<0)p.ai=-1;
    p.ask_audio=p.ai;p.ask_text=p.si;
    choose_streams();
    p.start=p.fmt->start_time==NONE?0:p.fmt->start_time;
    p.length=p.fmt->duration>0?p.fmt->duration:0;
    // An HLS film has no single file, but its parts can be reached.
    p.seekable=p.length>0&&((p.fmt->pb&&p.fmt->pb->seekable&AVIO_SEEKABLE_NORMAL)||!strcmp(p.fmt->iformat->name,"hls"));
    p.fresh=1;p.waiting=now();p.opening=0;
    store_log("picture width",p.v->width);store_log("picture height",p.v->height);
    AVRational rate=p.st[p.vi]->avg_frame_rate;
    if(rate.den)store_log("pictures per 100 s",(int)(100LL*rate.num/rate.den));
    if(p.ai<0)p.adone=1;
    void *(*const run[])(void*)={helper,helper,helper,reader,pictures,listen_in};
    for(int i=0;i<3+HELPERS;i++){
        if((rc=onyx_thread(&p.thread[i],NULL,run[i],NULL))){
            store_log("thread",rc);
            err=LARGE;goto fail;
        }
        p.threads++;
        if(i<HELPERS)p.helpers++;
    }
    return OK;
fail:
    if(p.opening&&cancelled())err=CANCEL;
    stop();return err;
}
// Servers often name the wrong format, so try the usual ones as well.
int start_item(const Item *it,int audio){
    static const char *const live[]={"m3u8",NULL},*const film[]={"mkv","mp4","m3u8",NULL};
    int status=start(it->url,audio);
    const char *dot=strrchr(it->url,'.');
    if(!it->api||!dot)return status;
    int first=status,n=dot-it->url+1;
    for(const char *const *f=it->kind>=8?live:film;*f&&(status==FAILED||status==UNSUPPORTED);f++){
        char url[URL];
        if(!strcmp(dot+1,*f)||n+5>=URL)continue;
        memcpy(url,it->url,n);strcpy(url+n,*f);
        store_log("other format",status);
        status=start(url,audio);
    }
    return status==FAILED?first:status;
}
int pump(void){
    int result=0;
    enter();
    int64_t t=now();
    if(p.n){
        int k=p.head,due=0;
        if(p.fresh)due=1;                             // at once, also while paused
        else if(!p.paused){
            // Without sound, or when it does not come, the pictures are the clock.
            if(!p.clocked&&(p.adone||t-p.waiting>2000000)){p.origin=t-p.pts[k];p.clocked=1;}
            if(p.clocked){
                int64_t c=t-p.origin+5000,off=p.pts[k]-c;
                if(off>3000000||off<-3000000){         // a jump in the time stamps
                    due=t-p.shown_at>=p.len[k];
                    if(due&&p.adone)p.origin=t-p.pts[k];
                }else due=off<=0;
                if(due)while(p.n>1&&p.pts[(p.head+1)%SLOTS]<=c&&c-p.pts[(p.head+1)%SLOTS]<3000000){
                    p.head=(p.head+1)%SLOTS;p.n--;p.dropped++;
                }
                if(due&&p.adone&&p.pts[p.head]<c-300000&&off>=-3000000)p.origin=t-p.pts[p.head];
            }
        }
        if(due){
            k=p.head;p.at=p.pts[k];p.shown_at=t;p.frames++;
            if(p.fresh){p.fresh=0;p.waiting=t;}
            p.head=(p.head+1)%SLOTS;p.n--;result=1;wake();
        }
    }else if(p.vdone&&(p.adone||p.lost)&&!p.ask)result=p.frames?p.lost&&p.seekable&&p.at<p.length-20000000?-1:-2:-1;
    leave();
    return result;
}
const unsigned *shown_picture(void){return p.frames?slot[(p.head+SLOTS-1)%SLOTS]:NULL;}
int position(void){
    enter();int64_t t=place();leave();
    return p.seekable&&t>0?(int)((t+50000)/1000000):0;
}
int length_seconds(void){return p.seekable?(int)(p.length/1000000):0;}
int buffering(void){
    enter();
    int empty_now=p.threads&&!p.paused&&!p.eof&&(p.fresh||p.ask||(!p.n&&!vq.n&&now()-p.shown_at>700000));
    leave();
    return empty_now;
}
int silent(void){return p.threads&&p.ai<0;}
void left_out(int *shown,int *dropped){enter();*shown=p.frames;*dropped=p.dropped;leave();}
void pause_stream(int pause){
    enter();
    int64_t t=now();
    if(pause&&!p.paused)p.paused=t;
    if(!pause&&p.paused){p.origin+=t-p.paused;p.waiting+=t-p.paused;p.shown_at+=t-p.paused;p.paused=0;}
    wake();leave();
}
int seek(int seconds){
    if(!p.seekable)return 0;
    int64_t to=(int64_t)seconds*1000000;
    if(to>p.length-2000000)to=p.length-2000000;
    if(to<0)to=0;
    enter();
    p.ask_time=to;p.ask=1;wake();leave();
    return 1;
}
#ifdef ONYX_SIM
// For the tests: convert one picture without a stream.
int sim_convert(const AVFrame *f,unsigned *out){
    static AVStream st;
    tables();p.st[0]=&st;p.vi=0;
    int ok=convert(f,out);
    memset(&p,0,sizeof p);
    return ok;
}
#endif
