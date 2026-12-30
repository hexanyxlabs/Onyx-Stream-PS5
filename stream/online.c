// SPDX-License-Identifier: GPL-3.0-or-later
#include "net.h"
#include "store.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
extern unsigned long sceKernelGetProcessTime(void);
static unsigned long deadline;
static int aborted;
static int interrupt(void *ignored){
    if(cancelled())aborted=1;
    return aborted||sceKernelGetProcessTime()>=deadline;
}
static void reset(int sec){deadline=sceKernelGetProcessTime()+(unsigned long)sec*1000000;aborted=0;}
int plain(const char *s){return s&&!strncmp(s,"http://",7);}
int valid(const char *url){
    if(!url||(!plain(url)&&strncmp(url,"https://",8))||strlen(url)>=URL)return 0;
    const char *host=url+(plain(url)?7:8);
    if(!*host||*host=='/'||*host=='?'||*host==':')return 0;
    int auth=1;
    for(const unsigned char *p=(const unsigned char*)host;*p;p++){
        if(*p<=32||*p>=127||*p=='\\'||*p=='#')return 0;
        if(*p=='/'||*p=='?')auth=0;
        if(auth&&*p=='@')return 0;
    }
    return 1;
}
static int add(char *dst,const char *src,int escape){
    size_t n=strlen(dst);
    static const char digits[]="0123456789ABCDEF";
    for(const unsigned char *s=(const unsigned char*)src;*s;s++){
        int c=*s;
        int quote=escape&&!((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||strchr("-_.~",c));
        if(n+(quote?3:1)>=URL)return 0;
        if(quote){dst[n++]='%';dst[n++]=digits[c>>4];dst[n++]=digits[c&15];}
        else dst[n++]=c;
        dst[n]=0;
    }
    return 1;
}
// The address of a server without a trailing slash. "http://" may be missing.
static int server(char *dst,const char *base){
    size_t n=strlen(base);
    if(!n||n+8>=URL||strchr(base,'?'))return 0;
    strcpy(dst,strstr(base,"://")?"":"http://");strcat(dst,base);
    n=strlen(dst);
    while(n&&dst[n-1]=='/')dst[--n]=0;
    static const char *const page[]={"/player_api.php","/get.php"};
    for(int i=0;i<2;i++){
        size_t k=strlen(page[i]);
        if(n>k&&!strcmp(dst+n-k,page[i]))dst[n-=k]=0;
    }
    while(n&&dst[n-1]=='/')dst[--n]=0;
    return valid(dst);
}
int source(char *dst,const char *base,const char *user,const char *pass){
    if(!user){
        if(strlen(base)+8>=URL)return 0;
        strcpy(dst,!*base||strstr(base,"://")?"":"http://");strcat(dst,base);
        return valid(dst);
    }
    if(!*user||!*pass||!server(dst,base))return 0;
    return add(dst,"/get.php?username=",0)&&add(dst,user,1)&&add(dst,"&password=",0)&&
        add(dst,pass,1)&&add(dst,"&type=m3u_plus&output=ts",0);
}
// Servers may need long to put a list together, but a stream must react soon.
void opts(AVDictionary **d,const char *url,int slow){
    av_log_set_callback(NULL);
    av_dict_set(d,"protocol_whitelist",plain(url)?"http,https,tcp,tls":"https,tcp,tls",0);
    av_dict_set(d,"rw_timeout",slow?"60000000":"8000000",0);
    if(slow)av_dict_set(d,"timeout","20000000",0);     // for connecting
    av_dict_set(d,"tls_verify","1",0);
    av_dict_set(d,"user_agent","Onyx/0.5.0",0);
}
int code(int err,int stopped){
    if(stopped)return CANCEL;
    store_log("connection code",err);
    if(err==AVERROR_HTTP_UNAUTHORIZED||err==AVERROR_HTTP_FORBIDDEN)return DENIED;
    return err==AVERROR(ETIMEDOUT)||err==AVERROR_EXIT?TIMEOUT:FAILED;
}
#include "catalog.h"
// For posters, on the threads that load them.
typedef struct {unsigned long until;int (*stop)(void);int stopped;} Patience;
static int impatient(void *user){
    Patience *w=user;
    if(w->stop())w->stopped=1;
    return w->stopped||sceKernelGetProcessTime()>=w->until;
}
int download(const char *url,unsigned char *out,int max,int (*halt)(void)){
    if(!valid(url))return -1;
    Patience wait={sceKernelGetProcessTime()+6000000,halt,0};
    AVIOInterruptCB cb={impatient,&wait};
    AVIOContext *io=NULL;AVDictionary *d=NULL;
    int n=-1;
    opts(&d,url,0);
    if(avio_open2(&io,url,AVIO_FLAG_READ,&cb,&d)>=0){
        for(n=0;n<max;){
            int got=avio_read_partial(io,out+n,FFMIN(65536,max-n));
            if(got==AVERROR_EOF||!got)break;
            if(got<0){n=-1;break;}
            n+=got;
        }
        if(n==max)n=-1;
        avio_closep(&io);
    }
    av_dict_free(&d);
    return wait.stopped?0:n>0?n:-1;
}