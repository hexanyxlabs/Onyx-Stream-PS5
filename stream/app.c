// SPDX-License-Identifier: GPL-3.0-or-later
#define ONYX_LOCAL
#include "../ps5/display.h"
#include "../player/platform.h"
// Streams keep up to 1080p. The local player is limited to 720p by its decoder.
#define PIXEL_COUNT (1920*1080)
#include "../player/media.h"
#include "play.h"
#include "store.h"
#include "pair.h"
#include "picture.h"
#include "theme.h"
#include "strings.h"
#include "frames.h"
enum { LIBRARY, MOVIE, HOME, SEARCH, FORM, WARNING, OPEN_LIST, OPEN_VIDEO, HELP, SETTINGS, OPEN_SHOW };
// DualSense masks reported by scePadReadState.
enum {
    PAD_R3=0x4, PAD_OPTIONS=0x8,
    PAD_UP=0x10, PAD_RIGHT=0x20, PAD_DOWN=0x40, PAD_LEFT=0x80,
    PAD_L2=0x100, PAD_R2=0x200, PAD_L1=0x400, PAD_R1=0x800,
    TRIANGLE=0x1000, CIRCLE=0x2000, CROSS=0x4000, SQUARE=0x8000
};
#define PAD_DIRECTIONS (PAD_UP|PAD_RIGHT|PAD_DOWN|PAD_LEFT)
#define PAD_SHOULDERS (PAD_L1|PAD_R1)
#define ONYX_VERSION "0.5.0"
static const U ink=0xff0d0b0b, white=0xfffaf7f3, dim=0xffcab8a9;

static Item items[MAX_ITEMS];
static int order[MAX_ITEMS],count,total,page,view,paused,error,key,caps,symbols,caret;
static char query[32],draft[URL],fields[5][URL],address[URL];
static int mode,row,load_step;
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
#include "library.h"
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
            memset(it,0,sizeof *it);it->id=i;it->kind=6;it->group=-1;it->show=total-1;it->parts=1;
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
#include "interface.h"
#include "navigation.h"
#ifdef ONYX_SIM
int verify_video_scaler(U *reference){
    const U sizes[][2]={{1920,1080},{1280,720},{641,361},{640,480},{480,640}};
    for(U n=0;n<sizeof sizes/sizeof sizes[0];n++){
        film.width=sizes[n][0];film.height=sizes[n][1];
        for(U i=0;i<film.width*film.height;i++)pixels[i]=(i*2747636419u)&0xffffff;
        paint_movie(reference);
        paint_stream_frame(canvas);
        for(U y=0;y<H;y++)for(U x=0;x<W;x++){
            U at=offset(x,y);
            if(reference[at]!=canvas[at])return 0;
        }
    }
    film.width=0;film.height=0;
    return 1;
}
#endif
// Returning from main ends in _exit, which the console reports as a crash. Ask
// the system to end the title and wait for it. Returning is only the fallback.
static int leave(int rc){
    if(!sceSystemServiceLoadExec("exit",0))for(int i=0;i<200;i++)sceKernelUsleep(50000);
    return rc;
}
extern int sceKernelAvailableFlexibleMemorySize(L *);
int main(void){
    int video=sceVideoOutOpen(255,0,0,0);
    if(video<0)return leave(1);
    long physical=0;
    void *base=0,*queue=0;
    int allocated=0,subscribed=0,pad=-1,audio=-1,rc=2,quit=0;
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
    (void)move;
    (void)paint_movie;
    (void)text;
    view=HOME;tab=4;nav=-1;row=error=mode=remote=language=from_settings=pop=0;seek_to=-1;query[0]=0;
    int sleeping=0;
    U repeat_key=0;
    L repeat_at=0;
    store_log_open(ONYX_VERSION);
    store_log("network",sceNetInit());
    store_log("artwork",load_ui());
    unsigned char noise[8];
    store_log("random",random_bytes(noise,sizeof noise));
    L space=0;
    if(!sceKernelAvailableFlexibleMemorySize(&space))store_log("free megabytes",(int)(space>>20));
    view=restore();
    store_log("start view",view);
    L drawn_at=0;int shown_view=-1,bar_shown=0;
    rc=0;
    for(U tick=0;;tick++){
        if(overlay()){
            if(!sleeping&&view==MOVIE){note_position(0);set_pause(1);}
            if(!sleeping)store_log("system menu",view);
            sleeping=1;sceKernelUsleep(50000);continue;
        }
        if(sleeping){sleeping=0;dirty=1;connected=0;}
        if(ready&&pad<0&&tick%60==0&&!sceUserServiceGetInitialUser(&uid))
            pad=scePadOpen(uid,0,0,0);
        Pad data={0};
        int ok=pad>=0&&scePadReadState(pad,&data)==0&&data.connected;
        if(!ok&&pad>=0){scePadClose(pad);pad=-1;}
        active_pad=pad;
        U pressed=ok?data.buttons:0;
        if(ok&&view==MOVIE){                                // the left stick works like the directional buttons
            pressed|=data.lx>210?PAD_RIGHT:data.lx<46?PAD_LEFT:0;
            if(pop)pressed|=data.ly>210?PAD_DOWN:data.ly<46?PAD_UP:0;
        }
        U edge=connected?pressed&~last:0;
        last=pressed;
        if(ok!=connected){
            connected=ok;dirty=1;
            if(!ok){cursor.visible=0;if(view==MOVIE)set_pause(1);}
        }
        L now=sceKernelGetProcessTime();
        U direction=view==SEARCH||view==LIBRARY||view==MOVIE||view==SETTINGS?pressed&PAD_DIRECTIONS:0;
        if(!direction||(direction&(direction-1))){
            repeat_key=0;
        }else if(direction!=repeat_key){
            repeat_key=direction;
            repeat_at=now+(view==SEARCH?290000:400000);
        }else if(now>=repeat_at){
            edge|=direction;
            repeat_at=now+(view==MOVIE?160000:80000);
        }
        if(edge)dirty=1;
        if(view!=shown_view){store_log("view",view);shown_view=view;}
        // The phone page exists only while the login can be edited.
        if(view==FORM||(view==SEARCH&&editing>=0)){
            const char *link=ui_ready?pair_open():0;
            if(link!=pair_link){pair_link=link;dirty=1;store_log("phone page",link!=0);}
            if(link&&pair_poll(fields,&mode)){
                store_log("phone login",mode);
                view=FORM;row=4;error=cursor.visible=0;memset(draft,0,sizeof draft);
                connect();dirty=1;continue;
            }
        }else if(pair_link){pair_close();pair_link=0;}
#ifdef ONYX_SIM
        extern int end_session(const int *);
        if(end_session((const int[]){view,row,key,symbols,paused,tab,nav,open_show,season,count,page,cursor.focus,pop,target,error,save.tiles,zoom,skip,total}))break;
#endif
        if(!ui_ready){
            // Only the explanation in ui_error is shown. Try again now and then.
            if(tick%250==0&&load_ui())dirty=1;
        }else if(view==HOME||view==FORM){
            if(ok)select_source(&cursor,&data,edge,&dirty);
        }else if(view==SETTINGS){
            if(ok)settings_input(&cursor,&data,edge,now,&dirty);
        }else if(view==HELP){
            if(edge&CROSS){quit=1;break;}
            if(edge&CIRCLE)view=help_from;
        }else if(view==WARNING){
            if(edge&CIRCLE)view=target==OPEN_LIST?FORM:LIBRARY;
            else if(edge&CROSS){http_ok=1;view=target;}
        }else if(view==OPEN_LIST||view==OPEN_VIDEO||view==OPEN_SHOW){
            if(!flips);                     // show the message before the first request
            else if(view==OPEN_LIST){
                if(!load_step){drop_thumbs();reset_view();}
                error=load(load_step,address,mode?0:fields[0],fields[1],fields[2],items,&total);
                if(error==MORE){error=0;load_step++;dirty=1;goto draw;}
                load_step=0;
                store_log("playlist error",error);
                if(error){view=FORM;row=4;remote=0;}
                else{
                    store_log("entries",total);
                    remote=1;view=LIBRARY;apply_marks();find_adult();set_tab(4);nav=count?-1:4;cursor.focus=0;remember(1);
                    store_log("saved",saved);
                }
            }else if(view==OPEN_SHOW){
                int left=crowded(items,total);
                if(left){remember(0);drop_thumbs();total=left;apply_marks();}
                error=episodes(items,selected,&total);
                store_log("series error",error);
                view=LIBRARY;
                if(!error){
                    apply_marks();
                    int next=next_up(selected);
                    cursor.focus=enter_show(selected,cursor.focus);nav=-1;
                    if(play_next&&next>=0)play(next);
                }
            }else{
                static const char *const codes[]={"de","tr","en","ru","pl","ro","fr","es","it"};
                Item *it=&items[selected];
                pictures_stop();shown_stamp=-1;
                prefer(codes[language],save.text_on);
                error=remote?start_item(it,audio):start_movie(it->id,audio)?0:UNSUPPORTED;
                store_log("stream error",error);
                if(error){view=LIBRARY;refresh_library(&cursor);}
                else{
                    view=MOVIE;paused=0;
                    if(remote&&it->resume>5)seek(it->resume);
                    else if(!remote&&it->resume>0)plm_seek(film.decoder,it->resume,0);
                    note_start();
                    started_at=kept_at=previous=sceKernelGetProcessTime();
                    bar_until=started_at+4000000;
                }
            }
            dirty=1;connected=0;
        }else if(view==SEARCH){
            if(ok){
                if(delta(data.lx-128)||delta(data.ly-128))dirty=1;
                keyboard(edge,&cursor,&data);cursor.focus=0;
            }
        }else if(view==MOVIE){
            if(ok)movie_input(&cursor,&data,edge,now,audio,&dirty);
            if(view==MOVIE&&seek_to>=0&&now>=seek_at){jump(seek_to,audio);seek_to=-1;previous=now;dirty=1;}
            int status=0,kind=items[selected].kind;
            if(view!=MOVIE);
            else if(remote){
                status=pump();
                if(status==1)dirty=1;
            }else{
                if(paused)previous=now;
                else if(now-previous>=8000){
                    L dt=now-previous;previous=now;
                    plm_decode(film.decoder,(dt>100000?100000:dt)/1000000.0);
                }
                if(film.changed){dirty=1;film.changed=0;}
                if(media_error||plm_has_ended(film.decoder))status=media_error||!film.frames?-1:-2;
            }
            if(status<0){
                int shown,dropped;
                left_out(&shown,&dropped);
                store_log("playback ended",status);
                if(remote&&kind==8&&now-started_at>10000000&&restarts<5){
                    // Channels are cut off now and then. Connect again.
                    restarts=now-started_at>60000000?0:restarts+1;
                    stop();pop=0;view=OPEN_VIDEO;
                }else{
                    int next=status==-2&&kind==5&&!save.no_next?beside(selected,1):-1;
                    end_playback(status==-2);
                    if(next>=0)play(next);
                    else{error=status==-2?0:remote&&shown?FAILED:UNSUPPORTED;refresh_library(&cursor);}
                }
                dirty=1;connected=0;
            }else if(view==MOVIE){
                if(sleep_at&&now>=sleep_at){
                    sleep_at=sleep_minutes=0;end_playback(0);refresh_library(&cursor);dirty=1;
                }else if(!paused&&now-kept_at>60000000){          // in case the console is switched off
                    kept_at=now;
                    if(kind!=8&&play_position()>0){items[selected].resume=play_position();items[selected].length=play_length();remember(0);}
                }
                int bar=bar_visible(now)||(remote&&buffering());
                if(bar!=bar_shown||(bar&&now-drawn_at>250000))dirty=1;
                bar_shown=bar;
            }
        }else{
            if(ok)library_input(&cursor,&data,edge,&dirty);
            if(view==LIBRARY&&remote&&load_pictures())dirty=1;
        }draw:
        if(dirty){
            U slot=flips%2;
            const U *src=canvas;
            if(view==MOVIE)src=show_movie(canvas,now,connected);
            else menu(canvas,cursor,connected);
            drawn_at=now;
            copy_frame(frames[slot].base,src);            L event[16]={0};int count=0;U timeout=1000000;
            if(overlay())continue;
            if(sceVideoOutSubmitFlip(video,slot,1,flips)){
                if(overlay())continue;
                rc=4;break;
            }
            int retries=0;
            for(;;){
                timeout=200000;count=0;
                int wait=sceKernelWaitEqueue(queue,event,1,&count,&timeout);
                if(wait==0&&count==1)break;
                if(overlay()){retries=0;sceKernelUsleep(50000);}
                else if((U)wait!=0x8002003cu||++retries>12){rc=4;break;}
                if(view==MOVIE)set_pause(1);
            }
            if(rc)break;
            if(!flips)sceSystemServiceHideSplashScreen();
            flips++;dirty=0;
        }
        // A submitted frame already waits for VBlank. Avoid an extra sleep
        // after UI redraws and sample idle input at 250 Hz.
        sceKernelUsleep(view==MOVIE&&!paused?2000:4000);
    }
done:
    store_log("closing",rc);
    pair_close();
    if(remote)stop();else finish_movie(0);
    clear_private();
    if(pad>=0)scePadClose(pad);
    if(audio>0)sceAudioOutClose(audio);
    if(subscribed)sceVideoOutDeleteFlipEvent(queue,video);
    sceVideoOutClose(video);
    if(queue)sceKernelDeleteEqueue(queue);
    if(base)sceKernelMunmap(base,BYTES);
    if(allocated)sceKernelReleaseDirectMemory(physical,BYTES);
    store_log("closed",quit);
    store_log_close();
    return leave(rc);
}
