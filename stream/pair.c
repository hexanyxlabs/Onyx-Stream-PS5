// SPDX-License-Identifier: GPL-3.0-or-later
// A small page for typing the login on a phone in the same network. It is only
// reachable while the login screen is open and only with the random code that
// is part of the QR address. All sockets are polled without blocking the UI.
#include "pair.h"
#include "store.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
extern unsigned long sceKernelGetProcessTime(void);
enum {CLIENTS=4,REQUEST=16384};
static int server=-1;
static unsigned long retry;
static char address[64],code[9];
static struct {int fd,used;unsigned long until;char text[REQUEST+1];} client[CLIENTS];
extern int sceNetCtlInit(void),sceNetCtlGetInfo(int,void *);
// Note each new reason once, so that a missing QR code can be explained.
static const char *failed(int step){
    static int last;
    int e=errno,now=step*1000+e;
    if(now!=last){last=now;store_log("phone page step",step);store_log("phone page errno",e);}
    return NULL;
}
static int system_address(unsigned char out[4]){
    static int ready;
    static char info[1024];
    if(!ready){sceNetCtlInit();ready=1;}
    memset(info,0,sizeof info);
    int rc=sceNetCtlGetInfo(14,info);                // the IPv4 address as text
    if(rc)errno=rc&0xff;
    return !rc&&inet_pton(AF_INET,info,out)==1&&out[0]&&out[0]!=127;
}
static int local_address(unsigned char out[4]){
    // Connecting a datagram socket sends nothing, but selects the interface.
    struct sockaddr_in to,me;socklen_t size=sizeof me;
    memset(&to,0,sizeof to);memset(&me,0,sizeof me);
#ifndef __linux__
    to.sin_len=sizeof to;
#endif
    to.sin_family=AF_INET;to.sin_port=htons(53);to.sin_addr.s_addr=htonl(0x01010101);
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0){failed(1);return 0;}
    int ok=!connect(fd,(struct sockaddr*)&to,sizeof to)&&!getsockname(fd,(struct sockaddr*)&me,&size);
    if(!ok)failed(2);
    close(fd);
    memcpy(out,&me.sin_addr.s_addr,4);
    return ok&&out[0]&&out[0]!=127;
}
#ifdef __linux__
static int unblocked(int fd){return fcntl(fd,F_SETFL,fcntl(fd,F_GETFL,0)|O_NONBLOCK)>=0;}
#else
extern int onyx_unblock(int,int);
static int unblocked(int fd){return !onyx_unblock(fd,1);}
#endif
static void drop(int i){
    if(client[i].fd>=0)close(client[i].fd);
    memset(&client[i],0,sizeof client[i]);client[i].fd=-1;
}
void pair_close(void){
    if(server<0)return;
    for(int i=0;i<CLIENTS;i++)drop(i);
    close(server);server=-1;address[0]=0;retry=0;
    memset(code,0,sizeof code);
}
const char *pair_open(void){
    if(server>=0)return address;
    unsigned long now=sceKernelGetProcessTime();
    if(now<retry)return NULL;
    retry=now+3000000;
    unsigned char ip[4],noise[8];
    if(!local_address(ip)&&!system_address(ip))return failed(3);
    if(!random_bytes(noise,sizeof noise))return failed(4);
    static const char letters[]="abcdefghjkmnpqrstuvwxyz23456789-";
    for(int i=0;i<8;i++)code[i]=letters[noise[i]&31];
    int fd=socket(AF_INET,SOCK_STREAM,0),port=0,yes=1;
    if(fd<0)return failed(5);
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    struct sockaddr_in me;
    memset(&me,0,sizeof me);
#ifndef __linux__
    me.sin_len=sizeof me;
#endif
    me.sin_family=AF_INET;
    for(int i=8787;i<8797&&!port;i++){
        me.sin_port=htons(i);
        if(!bind(fd,(struct sockaddr*)&me,sizeof me))port=i;
    }
    int step=!port?6:listen(fd,CLIENTS)?7:!unblocked(fd)?8:0;
    if(step){failed(step);close(fd);return NULL;}
    for(int i=0;i<CLIENTS;i++)client[i].fd=-1;
    snprintf(address,sizeof address,"http://%d.%d.%d.%d:%d/%s",ip[0],ip[1],ip[2],ip[3],port,code);
    server=fd;
    return address;
}
static void answer(int i,const char *status,const char *body){
    static char out[8192];
    int n=snprintf(out,sizeof out,"HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n"
        "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; form-action 'self'\r\n"
        "Connection: close\r\n\r\n%s",status,(int)strlen(body),body);
    if(n>0&&n<(int)sizeof out)send(client[i].fd,out,n,MSG_NOSIGNAL);
    shutdown(client[i].fd,SHUT_WR);
}
static const char head[]="<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><title>Onyx Stream</title><style>"
    "body{margin:0;padding:24px;background:#0b0b0d;color:#f3f7fa;font:17px system-ui,sans-serif}main{max-width:460px;margin:auto}"
    "form{background:#141416;border:1px solid #3a3324;border-radius:16px;padding:18px;margin:18px 0}h1{font-size:24px}h2{font-size:18px;margin:0 0 6px;color:#e8c867}"
    "label{display:block;margin-top:12px;color:#a9b8ca}input{box-sizing:border-box;width:100%;padding:13px;margin-top:5px;border:1px solid #33415a;border-radius:10px;background:#0d1422;color:#fff;font-size:16px}"
    "button{width:100%;margin-top:18px;padding:15px;border:0;border-radius:12px;background:#e8c867;color:#111;font-weight:700;font-size:17px}</style><main><h1>Onyx Stream</h1>";
static void show_page(int i){
    static char page[6000];
    const char *name=pair_label(0),*send=pair_label(5);
    static const char text[]=" autocapitalize=none autocorrect=off autocomplete=off spellcheck=false";
    snprintf(page,sizeof page,"%s<form method=post><h2>Xtream</h2><input type=hidden name=m value=0>"
        "<label>%s<input name=n maxlength=60></label><label>%s<input name=s required inputmode=url placeholder='http://server.example:8080'%s></label>"
        "<label>%s<input name=u required%s></label><label>%s<input name=p type=password required%s></label><button>%s</button></form>"
        "<form method=post><h2>M3U</h2><input type=hidden name=m value=1><label>%s<input name=l required inputmode=url%s></label>"
        "<button>%s</button></form></main>",
        head,name,pair_label(1),text,pair_label(2),text,pair_label(3),text,send,pair_label(4),text,send);
    answer(i,"200 OK",page);
}
static int hex(int c){return c>='0'&&c<='9'?c-'0':(c|32)>='a'&&(c|32)<='f'?(c|32)-'a'+10:-1;}
static int value(const char *body,char name,char *out){
    for(const char *s=body;*s;){
        int here=s[0]==name&&s[1]=='=';
        if(here){
            int n=0;
            for(s+=2;*s&&*s!='&';s++){
                int c=*s=='+'?' ':(unsigned char)*s;
                if(c=='%'){
                    int a=hex((unsigned char)s[1]),b=a<0?-1:hex((unsigned char)s[2]);
                    if(b<0)return 0;
                    c=a*16+b;s+=2;
                }
                if(c<32||c==127||n>=URL-1)return 0;
                out[n++]=c;
            }
            while(n&&out[n-1]==' ')n--;
            out[n]=0;
            // Phones like to add a space in front of pasted text.
            int from=0;while(out[from]==' ')from++;
            memmove(out,out+from,n-from+1);
            return 1;
        }
        while(*s&&*s!='&')s++;
        if(*s)s++;
    }
    return 0;
}
static int receive(int i,char fields[5][URL],int *mode){
    char *text=client[i].text,*end=strstr(text,"\r\n\r\n");
    if(!end)return 0;
    char *slash=strchr(text,' ');
    int post=!strncmp(text,"POST ",5),get=!strncmp(text,"GET ",4);
    if(!slash||(!post&&!get)||slash[1]!='/'||strncmp(slash+2,code,8)||(slash[10]!=' '&&slash[10]!='?')){
        answer(i,"404 Not Found","Not found");return -1;
    }
    if(get){show_page(i);return -1;}
    long size=-1;
    for(char *s=text;s<end;s++)if(*s=='\n'&&!strncasecmp(s+1,"content-length:",15))size=strtol(s+16,NULL,10);
    if(size<0||size>REQUEST-(end+4-text)){answer(i,"413 Too Large","Too large");return -1;}
    if(client[i].used<end+4-text+size)return 0;
    end[4+size]=0;
    static char got[5][URL];
    char kind[URL];
    memset(got,0,sizeof got);
    int ok=value(end+4,'m',kind)&&(!strcmp(kind,"0")||!strcmp(kind,"1"));
    int list=ok&&kind[0]=='1';
    if(ok&&list)ok=value(end+4,'l',got[3])&&got[3][0];
    else if(ok){
        value(end+4,'n',got[4]);
        ok=value(end+4,'s',got[0])&&value(end+4,'u',got[1])&&value(end+4,'p',got[2])&&got[0][0]&&got[1][0]&&got[2][0];
    }
    if(!ok){memset(got,0,sizeof got);answer(i,"400 Bad Request","Bad request");return -1;}
    static char page[2600];
    snprintf(page,sizeof page,"%s<form><h2>%s</h2></form></main>",head,pair_label(6));
    answer(i,"200 OK",page);
    if(list)memcpy(fields[3],got[3],URL);
    else{memcpy(fields[0],got[0],3*URL);memcpy(fields[4],got[4],URL);}
    memset(got,0,sizeof got);
    *mode=list;
    return 1;
}
int pair_poll(char fields[5][URL],int *mode){
    if(server<0)return 0;
    unsigned long now=sceKernelGetProcessTime();
    int fd=accept(server,NULL,NULL);
    if(fd>=0){
        int slot=0;
        for(int i=0;i<CLIENTS;i++){
            if(client[i].fd<0){slot=i;break;}
            if(client[i].until<client[slot].until)slot=i;
        }
        drop(slot);
        if(!unblocked(fd)){failed(9);close(fd);}
        else{client[slot].fd=fd;client[slot].until=now+15000000;}
    }
    int done=0;
    for(int i=0;i<CLIENTS;i++){
        if(client[i].fd<0)continue;
        int room=REQUEST-client[i].used,n=room?recv(client[i].fd,client[i].text+client[i].used,room,0):0;
        if(n>0){
            client[i].used+=n;client[i].text[client[i].used]=0;
            int result=receive(i,fields,mode);
            if(result)drop(i);
            if(result>0)done=1;
        }else if(!n||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)||now>client[i].until)drop(i);
    }
    return done;
}
