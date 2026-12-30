// SPDX-License-Identifier: GPL-3.0-or-later
#define ONYX_LOCAL
#include "../ps5/display.h"
#include "platform.h"
#include "media.h"
enum { LIBRARY, MOVIE, CONFIRM, SEARCH };
enum { CROSS=0x4000,CIRCLE=0x2000,TRIANGLE=0x1000,SQUARE=0x8000 };
static const U ink=0xff25140c, mint=0xffcce256, white=0xfffaf7f3, dim=0xffcab8a9, panel=0xff453124;
typedef struct {char title[64];int id,star;} Item;
static Item items[100];
static int order[100],count,total,page,view,paused,error,key,caps,symbols,caret;
static char query[32],draft[32];
static int length(const char *s){int i=0;while(s[i])i++;return i;}
static int lower(int ch){return ch>='A'&&ch<='Z'?ch+32:ch;}
static int match(const char *s){
    if(!query[0])return 1;
    for(;*s;s++){
        int i=0;
        while(query[i]&&lower(s[i])==lower(query[i]))i++;
        if(!query[i])return 1;
    }
    return 0;
}
static void filter(void){
    count=0;page=0;
    for(int i=0;i<total;i++)if(match(items[i].title))order[count++]=i;
}
static void scan(void){
    char titles[8192]={0};
    int fd=sceKernelOpen("/app0/media/titles.txt",0,0);
    if(fd>=0){sceKernelRead(fd,titles,sizeof(titles)-1);sceKernelClose(fd);}
    char *s=titles;
    total=0;
    for(int i=1;i<=99;i++){
        char path[]="/app0/media/00.mpg";
        path_for(path,i);
        fd=sceKernelOpen(path,0,0);
        char *start=s;
        while(*s&&*s!='\n')s++;
        if(fd>=0){
            sceKernelClose(fd);
            Item *it=&items[total++];
            it->id=i;it->star=0;
            int n=0;
            while(start<s&&n<63){
                unsigned char c=*start++;
                if(c>=32&&c<=126)it->title[n++]=c;
            }
            if(!n){memcpy(it->title,"Video 00",8);it->title[6]=path[12];it->title[7]=path[13];n=8;}
            it->title[n]=0;
        }
        if(*s)s++;
    }
    filter();
}
static void string(U *out,U x,U y,const char *s,U color,U limit){
    while(*s){
        unsigned char ch=*s++;
        Label glyph=*glyphs[ch<32||ch>126?0:ch-32];
        if(x+glyph.w>limit)break;
        text(out,x,y,glyph,color);x+=glyph.w+1;
    }
}
static const char *keys(void){
    if(symbols)return "1234567890!@#$%&*()-+=/.,:;?_[]{}<>|";
    return caps?"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":"abcdefghijklmnopqrstuvwxyz0123456789";
}
static void keyboard(U edge){
    if(edge&CIRCLE){view=LIBRARY;return;}
    if(edge&0x800){memcpy(query,draft,sizeof query);filter();view=LIBRARY;return;}
    if(edge&16)key=key>=9?key-9:key;
    if(edge&64)key=key<27?key+9:key;
    if(edge&32)key=key%9<8?key+1:key;
    if(edge&128)key=key%9?key-1:key;
    if(edge&0x400)caps=!caps;
    if(edge&4)symbols=!symbols;
    int n=length(draft);
    if((edge&0x100)&&caret)caret--;
    if((edge&0x200)&&caret<n)caret++;
    if((edge&SQUARE)&&caret){
        memmove(draft+caret-1,draft+caret,n-caret+1);caret--;
    }else if((edge&(CROSS|TRIANGLE))&&n<31){
        memmove(draft+caret+1,draft+caret,n-caret+1);
        draft[caret++]=(edge&TRIANGLE)?' ':keys()[key];
    }
}
static void menu(U *out,Pointer p,int connected){
    rect(out,0,0,W,H,ink);
    text(out,156,135,brand,mint);
    if(view==CONFIRM){
        text(out,156,365,quit,white);text(out,156,510,choice,mint);return;
    }
    if(view==SEARCH){
        string(out,156,220,"Search",mint,600);
        string(out,156,283,draft,white,1770);
        U x=156;
        for(int i=0;i<caret;i++)x+=glyphs[draft[i]-32]->w+1;
        rect(out,x,282,3,44,mint);
        for(int i=0;i<36;i++){
            int a=156+i%9*180,b=380+i/9*100;
            rect(out,a,b,162,86,i==key?mint:panel);
            text(out,a+65,b+20,*glyphs[keys()[i]-32],i==key?ink:white);
        }
        string(out,156,824,"X  Type     Square  Delete     Triangle  Space     L1 / R1  Move cursor",dim,1790);
        string(out,156,898,"L2  Case     R3  Symbols     R2  Search     Circle  Cancel",white,1790);return;
    }
    text(out,150,219,head,white);
    text(out,156,340,guide,dim);
    int target=p.visible?hit(p):p.focus;
    for(int i=0;i<4;i++){
        int x=156+(i%2)*815,y=450+(i/2)*125,k=page+i;
        int selected=i==target&&k<count;
        rect(out,x,y,790,108,selected?mint:panel);
        if(k>=count){text(out,x+38,y+42,empty,dim);continue;}
        Item *it=&items[order[k]];
        char num[]="00";num[0]+=it->id/10;num[1]+=it->id%10;
        string(out,x+28,y+32,num,selected?ink:mint,x+100);
        string(out,x+110,y+32,it->title,selected?ink:white,x+730);
        if(it->star)string(out,x+733,y+32,"*",selected?ink:mint,x+790);
    }
    if(!connected)text(out,156,730,lost,white);
    else if(error)text(out,156,730,bad,white);
    else if(!total)text(out,156,730,missing,white);
    else if(query[0]){string(out,156,730,"Search:",mint,325);string(out,330,730,query,white,1750);}
    else string(out,156,730,"Triangle  Search",mint,1750);
    rect(out,156,855,1606,2,panel);text(out,156,909,hint,dim);
    if(p.visible){
        for(int i=0;i<32&&p.y+i<H;i++)
            for(int j=0;j<=i&&i+j<42&&p.x+j<W;j++)
                out[offset(p.x+j,p.y+i)]=j<2||j>=i-1?ink:white;
    }
}
int main(void){
    int video=sceVideoOutOpen(255,0,0,0);
    if(video<0)return 1;
    long physical=0;
    void *base=0,*queue=0;
    int allocated=0,subscribed=0,pad=-1,audio=-1,rc=2;
    L attr[10]={0};
    Buffer frames[2]={0};
    if(sceKernelAllocateMainDirectMemory(BYTES,0x20000,3,&physical))goto done;
    allocated=1;
    if(sceKernelMapDirectMemory(&base,BYTES,0x33,0,physical,0x20000)){base=0;goto done;}
    frames[0].base=base;
    frames[1].base=(unsigned char*)base+BYTES/2;
    rc=3;
    if(sceKernelCreateEqueue(&queue,"Onyx display"))goto done;
    if(sceVideoOutAddFlipEvent(queue,video,0))goto done;
    subscribed=1;
    if(sceVideoOutSetFlipRate(video,0))goto done;
    sceVideoOutSetBufferAttribute2(attr,0x8000000022000000UL,0,W,H,0,0,0);
    if(sceVideoOutRegisterBuffers2(video,0,0,frames,2,attr,0,0))goto done;
    int us=sceUserServiceInitialize(0),uid=-1;
    int ready=(us==0||(U)us==0x80960003u)&&scePadInit()==0;
    if(!sceAudioOutInit())audio=sceAudioOutOpen(255,0,0,1024,48000,1);
    Pointer cursor={0};
    U last=0,flips=0;
    int connected=0,dirty=1;
    L previous=0;
    view=LIBRARY;query[0]=0;error=0;scan();
    rc=0;
    for(U tick=0;;tick++){
        if(ready&&pad<0&&tick%60==0&&!sceUserServiceGetInitialUser(&uid))
            pad=scePadOpen(uid,0,0,0);
        Pad data={0};
        int ok=pad>=0&&scePadReadState(pad,&data)==0&&data.connected;
        if(!ok&&pad>=0){scePadClose(pad);pad=-1;}
        U pressed=ok?data.buttons:0, edge=connected?pressed&~last:0;
        last=pressed;
        if(ok!=connected){
            connected=ok;dirty=1;
            if(!ok){cursor.visible=0;if(view==MOVIE)paused=1;}
        }
        if(edge)dirty=1;
        L now=sceKernelGetProcessTime();
        if(view==CONFIRM){
            if(edge&CIRCLE)view=LIBRARY;
            else if(edge&CROSS)break;
        }else if(view==SEARCH){
            keyboard(edge);cursor.focus=0;
        }else if(view==MOVIE){
            if(edge&CIRCLE){
                finish_movie(0);view=LIBRARY;
            }else{
                if(edge&CROSS){paused=!paused;previous=now;}
                if(!paused&&(edge&(32|128))){
                    double pos=plm_get_time(film.decoder)+(edge&32?10.0:-10.0);
                    film.block=0;
                    if(!film.mute)sceAudioOutOutput(film.audio,0);
                    if(!plm_seek(film.decoder,pos<0?0:pos,0))media_error=1;
                    previous=now;
                }
                if(!paused&&now-previous>=8000){
                    L dt=now-previous;previous=now;
                    plm_decode(film.decoder,(dt>100000?100000:dt)/1000000.0);
                    if(film.changed){dirty=1;film.changed=0;}
                    if(media_error||plm_has_ended(film.decoder)){
                        error=media_error||!film.frames;
                        finish_movie(!error);view=LIBRARY;dirty=1;
                    }
                }
            }
        }else{
            if(ok&&move(&cursor,pressed,edge,data.lx,data.ly))dirty=1;
            if(edge&CIRCLE){
                if(query[0]){query[0]=0;filter();cursor.focus=0;}
                else view=CONFIRM;
            }else if(edge&TRIANGLE){
                memcpy(draft,query,sizeof draft);caret=length(draft);key=0;
                cursor.visible=0;view=SEARCH;
            }else if(edge&0x300){
                if((edge&0x100)&&page>=4)page-=4;
                else if((edge&0x200)&&page+4<count)page+=4;
                cursor.focus=cursor.visible=0;
            }else{
                int k=cursor.visible?hit(cursor):cursor.focus;
                if(k>=0&&k+page<count){
                    Item *it=&items[order[k+page]];
                    if(edge&SQUARE)it->star=!it->star;
                    if(edge&CROSS){
                        error=!start_movie(it->id,audio);
                        if(!error){view=MOVIE;paused=0;previous=now;cursor.visible=0;cursor.focus=k;}
                    }
                }
            }
        }
        if(dirty){
            U slot=flips%2;
            U *dst=frames[slot].base;
            if(view==MOVIE){
                paint_movie(dst);
                if(paused||film.mute){
                    rect(dst,100,900,1100,95,ink);
                    text(dst,140,935,!connected?lost:paused?pauseLabel:mute,white);
                }
            }else menu(dst,cursor,connected);
            L event[16]={0};int count=0;U timeout=1000000;
            if(sceVideoOutSubmitFlip(video,slot,1,flips)||
               sceKernelWaitEqueue(queue,event,1,&count,&timeout)||count!=1){rc=4;break;}
            if(!flips)sceSystemServiceHideSplashScreen();
            flips++;dirty=0;
        }
        sceKernelUsleep(view==MOVIE&&!paused?2000:16667);
    }
done:
    finish_movie(0);
    if(pad>=0)scePadClose(pad);
    if(audio>0)sceAudioOutClose(audio);
    if(subscribed)sceVideoOutDeleteFlipEvent(queue,video);
    sceVideoOutClose(video);
    if(queue)sceKernelDeleteEqueue(queue);
    if(base)sceKernelMunmap(base,BYTES);
    if(allocated)sceKernelReleaseDirectMemory(physical,BYTES);
    return rc;
}
