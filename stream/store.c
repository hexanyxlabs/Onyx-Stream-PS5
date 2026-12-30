// SPDX-License-Identifier: GPL-3.0-or-later
// Settings, the saved login and a diagnostic log. The login is stored without
// encryption: a key inside the same title would not protect it.
#include "store.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
extern int sceKernelOpen(const char *,int,int),sceKernelClose(int),sceKernelMkdir(const char *,int);
extern int sceKernelRename(const char *,const char *),sceKernelChmod(const char *,int);
extern long sceKernelRead(int,void*,unsigned long),sceKernelWrite(int,const void*,unsigned long);
enum {READ=0,CREATE=0x1|0x200|0x400};    // FreeBSD open flags
#ifndef ONYX_DATA
#define ONYX_DATA "/data/onyx"
#endif
static const char *const places[]={ONYX_DATA,"/download0","/app0/save"};
enum {PLACES=sizeof places/sizeof places[0]};
static int place=-1,log_fd=-1;
static const char *path(int i,const char *name){
    static char text[2][64];static int turn;
    turn=!turn;
    snprintf(text[turn],sizeof text[turn],"%s/%s",places[i],name);
    return text[turn];
}
// The folder is readable so that file managers can fetch the log. The login in
// onyx.dat stays private to this title.
static void folder(int i){
    sceKernelMkdir(places[i],0755);
    if(!i)sceKernelChmod(places[i],0755);            // 0.4.0 created it closed
}
static int write_all(int fd,const void *data,unsigned long size){
    for(unsigned long n=0;n<size;){
        long got=sceKernelWrite(fd,(const char*)data+n,size-n);
        if(got<=0)return 0;
        n+=got;
    }
    return 1;
}
unsigned long store_hash(const char *s){
    unsigned long h=14695981039346656037UL;
    while(*s)h=(h^(unsigned char)*s++)*1099511628211UL;
    return h;
}
// The file of 0.4.
typedef struct {unsigned long hash;int resume;unsigned char star,seen,spare[2];} OldMark;
typedef struct {
    char magic[8];
    int size,language,theme,zoom,skip,mode,login,http,marks;
    unsigned sum;
    char fields[5][URL];
    OldMark mark[MAX_MARKS];
} OldSave;
static unsigned sum(const void *rest,unsigned long bytes,const int *v,int n){
    unsigned h=2166136261u;
    const unsigned char *p=rest;
    for(unsigned long i=0;i<bytes;i++)h=(h^p[i])*16777619u;
    for(int i=0;i<n;i++)h=(h^(unsigned)v[i])*16777619u;
    return h;
}
static unsigned save_sum(const Save *s){
    return sum(s->fields,sizeof *s-((const char*)s->fields-(const char*)s),&s->size,(int)((const int*)&s->sum-&s->size));
}
static int common(int language,int theme,int skip,int mode,int marks){
    return language>=0&&language<9&&theme>=0&&theme<4&&skip>=5&&skip<=60&&skip%5==0&&(mode==0||mode==1)&&marks>=0&&marks<=MAX_MARKS;
}
static int accept(Save *s,unsigned long n){
    static OldSave old;
    if(n==sizeof *s&&!memcmp(s->magic,"ONYXSV2",8)&&s->size==(int)sizeof *s&&s->sum==save_sum(s)&&
       common(s->language,s->theme,s->skip,s->mode,s->marks)&&s->zoom>=100&&s->zoom<=200&&s->tiles>=0&&s->tiles<3&&
       s->text_size>=0&&s->text_size<5&&s->text_color>=0&&s->text_color<3&&s->text_back>=0&&s->text_back<3&&
       s->text_place>=0&&s->text_place<4)return 1;
    if(n!=sizeof old||memcmp(s->magic,"ONYXSV1",8))return 0;
    memcpy(&old,s,sizeof old);
    if(old.size!=(int)sizeof old||!common(old.language,old.theme,old.skip,old.mode,old.marks)||
       old.sum!=sum(old.fields,sizeof old-((const char*)old.fields-(const char*)&old),&old.size,9))return 0;
    store_defaults(s);
    s->language=old.language;s->theme=old.theme;s->zoom=old.zoom==2?200:100;s->skip=old.skip==5?10:old.skip;
    s->mode=old.mode;s->login=old.login;s->http=old.http;s->marks=old.marks;s->clock=old.marks;
    memcpy(s->fields,old.fields,sizeof old.fields);
    for(int i=0;i<old.marks;i++)
        s->mark[i]=(Mark){.hash=old.mark[i].hash,.resume=old.mark[i].resume,.star=old.mark[i].star,.seen=old.mark[i].seen,.when=old.mark[i].seen?i+1:0};
    memset(&old,0,sizeof old);
    return 1;
}
void store_defaults(Save *s){memset(s,0,sizeof *s);s->zoom=100;s->skip=10;s->tiles=1;s->text_size=1;s->text_place=1;}
int store_load(Save *s){
    // The copy is one step older. It is there when the file is damaged or missing.
    for(int k=0;k<2*PLACES;k++){
        int i=k/2,fd=sceKernelOpen(path(i,k%2?"onyx.bak":"onyx.dat"),READ,0);
        if(fd<0)continue;
        unsigned long n=0;
        while(n<sizeof *s){
            long got=sceKernelRead(fd,(char*)s+n,sizeof *s-n);
            if(got<=0)break;
            n+=got;
        }
        sceKernelClose(fd);
        if(accept(s,n)){
            for(int j=0;j<5;j++)s->fields[j][URL-1]=0;
            place=i;return k%2?2:1;
        }
    }
    store_defaults(s);
    return 0;
}
static int save_at(int i,const Save *s){
    folder(i);
    int fd=sceKernelOpen(path(i,"onyx.new"),CREATE,0600);
    if(fd<0)return 0;
    int ok=write_all(fd,s,sizeof *s);
    if(sceKernelClose(fd)<0)ok=0;
    // Replace the old file only after the new one is complete, and keep it.
    if(ok)sceKernelRename(path(i,"onyx.dat"),path(i,"onyx.bak"));
    return ok&&sceKernelRename(path(i,"onyx.new"),path(i,"onyx.dat"))>=0;
}
int store_save(Save *s){
    memcpy(s->magic,"ONYXSV2",8);
    s->size=sizeof *s;s->sum=save_sum(s);
    if(place>=0&&save_at(place,s))return 1;
    for(int i=0;i<PLACES;i++)if(save_at(i,s)){place=i;return 1;}
    return 0;
}
static void number(char *out,unsigned long n){
    char digits[20];int k=0;
    do{digits[k++]='0'+n%10;n/=10;}while(n);
    while(k)*out++=digits[--k];
    *out=0;
}
void store_log(const char *what,int value){
    if(log_fd<0)return;
    char text[24]=" ";
    number(text+1+(value<0),value<0?-(long)value:value);
    if(value<0)text[1]='-';
    write_all(log_fd,what,strlen(what));
    write_all(log_fd,text,strlen(text));
    write_all(log_fd,"\n",1);
}
// Only take a note. The handler is removed when it is called, so the same fault
// happens again and the system reports the real address. A title must never call
// _exit itself: the console answers that with SIGSYS and an error message.
static void caught(int signal){store_log("signal",signal);}
void store_log_open(const char *version){
    for(int i=0;i<PLACES&&log_fd<0;i++){
        folder(i);
        // Keep the previous run: that is the one that crashed.
        sceKernelRename(path(i,"log.txt"),path(i,"log-previous.txt"));
        log_fd=sceKernelOpen(path(i,"log.txt"),CREATE,0644);
    }
    if(log_fd<0)return;
    write_all(log_fd,"Onyx ",5);write_all(log_fd,version,strlen(version));write_all(log_fd,"\n",1);
#ifndef ONYX_SIM
    static const int watched[]={SIGSEGV,SIGBUS,SIGILL,SIGFPE,SIGABRT,SIGSYS};
    for(unsigned i=0;i<sizeof watched/sizeof watched[0];i++){
        struct sigaction action;
        memset(&action,0,sizeof action);
        action.sa_handler=caught;
        action.sa_flags=SA_RESETHAND;
        if(sigaction(watched[i],&action,NULL))store_log("not watched",watched[i]);
    }
#else
    (void)caught;
#endif
}
void store_log_close(void){if(log_fd>=0)sceKernelClose(log_fd);log_fd=-1;}
