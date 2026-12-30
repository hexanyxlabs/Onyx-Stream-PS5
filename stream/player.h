// SPDX-License-Identifier: GPL-3.0-or-later
// What is drawn over a film or channel, and the buttons while it plays.
static L bar_until,seek_at,sleep_at,started_at,kept_at;
static int seek_to=-1,sleep_minutes,restarts;
static int play_position(void){return remote?position():film.decoder?(int)plm_get_time(film.decoder):0;}
static int play_length(void){return remote?length_seconds():film.decoder?(int)plm_get_duration(film.decoder):0;}

// Subtitles. The lowest line is at caption_bottom, the next caption goes above.
static U *caption_out;
static int caption_bottom,captions_drawn;
static void draw_text(U *out,const char *s,int size){
    static const int percent[]={75,100,135,175,225};
    static const U colors[]={0xffffffff,0xff4de1ff,0xffe2d8d2};
    int px=40*percent[size]/100,step=px*13/10,n=0;
    static char part[12][200];
    while(*s&&n<12){                                      // lines of the text, broken at spaces
        int len=0,cut=0;
        const char *at=s;
        while(*at&&*at!='\n'&&at-s<190){
            if(*at==' ')cut=at-s;
            letter(&at);len=at-s;
            memcpy(part[n],s,len);part[n][len]=0;
            if(big_width(part[n],px)>1640&&cut){len=cut;break;}
        }
        memcpy(part[n],s,len);part[n][len]=0;
        s+=len;while(*s==' '||*s=='\n')s++;
        if(len)n++;
    }
    int y=caption_bottom-step/2;
    for(int i=n-1;i>=0;i--,y-=step){
        int w=big_width(part[i],px),x=(W-w)/2;
        if(y<step)break;
        if(save.text_back<2)                               // stored as 0 soft, 1 solid, 2 none
            pill(out,(Box){x-px/3,y-step/2,w+px*2/3,step},px/5,0xff000000,save.text_back?240:153);
        else for(int k=0;k<4;k++)big_text(out,x+(k&1?3:-2),y+(k&2?3:-2),part[i],px,0xff000000,W);
        big_text(out,x,y,part[i],px,colors[save.text_color],W);
    }
    caption_bottom=y+step/2-px/4;
}
static void draw_picture(U *out,const Caption *c){
    int w=c->w*W/c->width,h=c->h*H/c->height,x0=c->x*W/c->width,y0=c->y*H/c->height;
    if(y0+h>caption_bottom)y0=caption_bottom-h;            // above the time line
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        U px=c->px[y*c->h/h*c->w+x*c->w/w],a=px>>24;
        if(!a||x0+x<0||x0+x>=W||y0+y<0||y0+y>=H)continue;
        U *to=&out[offset(x0+x,y0+y)];
        *to=blend(*to,px,a);
    }
}
static void draw_caption(const Caption *c){
    captions_drawn++;
    if(c->px)draw_picture(caption_out,c);else draw_text(caption_out,c->text,save.text_size);
}
static void count_caption(const Caption *c){captions_drawn++;}
static int caption_place(void){
    static const int up[]={36,86,200,310};
    return H-up[save.text_place];
}

static int time_text(char *to,int n,int t){
    if(t>=3600){n=join_number(to,n,t/3600);n=join(to,n,":");if(t%3600<600)n=join(to,n,"0");}
    n=join_number(to,n,t/60%60);n=join(to,n,":");
    if(t%60<10)n=join(to,n,"0");
    return join_number(to,n,t%60);
}
static int bar_visible(L now){return paused||pop||seek_to>=0||now<bar_until;}
static void show_bar(U *out){
    const Item *it=&items[selected];
    char text[200];
    for(int y=0;y<250;y++){                                // darker towards the lower edge
        U k=y<130?256-y*200/130:56;
        for(int x=0;x<W;x+=4){
            U *to=&out[offset(x,H-250+y)];
            for(int i=0;i<4;i++)to[i]=0xff000000|((to[i]&0xff00ff)*k>>8&0xff00ff)|((to[i]&0xff00)*k>>8&0xff00);
        }
    }
    int len=play_length(),t=seek_to>=0?seek_to:play_position(),y=948,left=110,width=1700;
    fit(out,left,H-212,it->title,white,1500,font24);
    if(it->group>=0&&remote)fit(out,left,H-178,group_name(it->group),dim,1200,font18);
    if(len>0){
        if(t>len)t=len;
        int part=(int)((L)width*t/len);
        pill(out,(Box){left,y-4,width,8},4,0xff6a6060,255);
        if(part>8)pill(out,(Box){left,y-4,part,8},4,accent,255);
        icon(out,left+part,y,seek_to>=0?15:11,'.',seek_to>=0?white:accent);
        time_text(text,0,t);big_text(out,left,y+34,text,24,white,W);
        time_text(text,0,len);big_text(out,left+width-big_width(text,24),y+34,text,24,dim,W);
        int n=join(text,0,"-");time_text(text,n,len-t);
        big_text(out,left+width/2-big_width(text,20)/2,y+34,text,20,dim,W);
        if(seek_to>=0){                                    // the target above the line
            time_text(text,0,t);
            int w=big_width(text,38),x=left+part-w/2;
            if(x<left)x=left;
            if(x>left+width-w)x=left+width-w;
            pill(out,(Box){x-14,y-76,w+28,50},12,0xff000000,200);
            big_text(out,x,y-51,text,38,white,W);
        }
    }else if(it->kind==8){
        pill(out,(Box){left,y-16,84,32},8,0xff3030d8,255);
        centered(out,(Box){left,y-16,84,32},"LIVE",20,white);
    }
    icon(out,1790,H-212,20,paused?'>':'|',white);
    int x=left,end=left+width;y=H-46;
    x=key_hint(out,x,y,"x",tr(paused?T_K_PLAY:T_K_PAUSE),dim,end);
    if(len>0)x=key_hint(out,x,y,"dj",tr(T_K_SKIP),dim,end);
    if(remote){
        if(track_count(TEXT_TRACK))x=key_hint(out,x,y,"t",tr(T_S_TEXT),dim,end);
        if(track_count(AUDIO_TRACK)>1)x=key_hint(out,x,y,"s",tr(T_AUDIO),dim,end);
        if(it->kind==8||it->kind==5)x=key_hint(out,x,y,"13",tr(T_K_NEXT),dim,end);
    }
    if(len>0)x=key_hint(out,x,y,"p",tr(T_K_RESTART),dim,end);
    key_hint(out,x,y,"o",tr(T_K_BACK),dim,end);
}
// Returns the picture for the screen. Without anything in front of it, that is
// the one from the decoder itself.
static const U *show_movie(U *out,L now,int connected){
    int bar=bar_visible(now),wait=remote&&buffering();
    captions_drawn=0;
    if(remote)captions(count_caption);
    const U *src=remote?shown_picture():0;
    if(src&&!bar&&!wait&&!captions_drawn&&connected)return src;
    if(src)copy_frame(out,src);
    else if(remote)rect(out,0,0,W,H,0xff000000);
    else paint_stream_frame(out);
    caption_out=out;caption_bottom=caption_place();
    if(bar&&caption_bottom>H-262)caption_bottom=H-262;
    if(captions_drawn)captions(draw_caption);
    if(bar)show_bar(out);
    if(wait){
        int w=big_width(tr(T_BUFFERING),30);
        pill(out,(Box){(W-w)/2-30,490,w+60,64},18,0xff000000,180);
        big_text(out,(W-w)/2,522,tr(T_BUFFERING),30,white,W);
    }
    if(bar&&(remote?silent():film.mute))line(out,110,H-280,tr(T_SILENT),dim,W,font18);
    if(pop)show_popup(out);
    if(!connected){pill(out,(Box){660,20,600,56},16,0xff241470,255);centered(out,(Box){670,20,580,56},tr(T_LOST),24,white);}
    return out;
}

// Watching begins and ends here, so that positions are never lost.
static void play(int i){
    selected=i;target=OPEN_VIDEO;error=0;
    view=remote&&plain(items[i].url)&&!http_ok?WARNING:OPEN_VIDEO;
}
static void note_start(void){
    Item *it=&items[selected],*all=&items[it->show];
    seek_to=-1;
    if(it->kind==8)return;
    all->when=++save.clock;
    if(all->series&&all!=it){all->season=it->season;all->episode=it->episode;}
    it->when=++save.clock;it->seen=1;
    if(!it->resume)it->resume=1;
    remember(0);
}
static void note_position(int ended){
    Item *it=&items[selected],*all=&items[it->show];
    int t=play_position(),len=play_length();
    if(it->kind==8)return;
    if(len>0)it->length=len;
    int done=ended||(len>0&&t>len-len/20);
    it->resume=done?0:t>0?t:it->resume>0?it->resume:1;
    if(done){
        int next=beside(selected,1);
        if(next<0)it->when=all->when=0;                    // nothing left to continue
        else if(all->series){all->season=items[next].season;all->episode=items[next].episode;}
    }
    remember(0);
}
static void end_playback(int ended){
    note_position(ended);
    pop=0;seek_to=-1;
    if(remote)stop();else finish_movie(ended);
    view=LIBRARY;
}
static void refresh_library(Pointer *p){
    int keep_page=page;
    if(tab==4&&open_show<0){filter();p->focus=reveal(selected);if(!count)nav=4;}
    else if(open_show>=0&&items[selected].show==open_show){
        if(season!=items[selected].season){season=items[selected].season;filter();}
        p->focus=reveal(selected);
    }else if(items[selected].kind==8)p->focus=reveal(selected);
    else page=keep_page;
}
static void set_pause(int on){paused=on;if(remote)pause_stream(on);}
static void jump(int t,int audio){
    if(remote)seek(t);
    else{
        film.block=0;
        if(!film.mute)sceAudioOutOutput(audio,0);
        if(!plm_seek(film.decoder,t,0))media_error=1;
    }
}
static void movie_input(Pointer *p,Pad *data,U edge,L now,int audio,int *dirty){
    if(edge)bar_until=now+4000000;
    if(pop){popup_input(p,data,edge,dirty);return;}
    int len=play_length();
    if(edge&CIRCLE){
        if(seek_to>=0){seek_to=-1;return;}                 // take the jump back
        end_playback(0);refresh_library(p);return;
    }
    if(edge&CROSS){
        if(seek_to>=0)seek_at=now;                         // at once
        else set_pause(!paused);
    }
    if((edge&(PAD_LEFT|PAD_RIGHT))&&len>0){
        int t=seek_to>=0?seek_to:play_position();
        t+=edge&PAD_RIGHT?skip:-skip;
        seek_to=t<0?0:t>len-2?len-2:t;
        seek_at=now+600000;
    }
    if((edge&PAD_OPTIONS)&&len>0){seek_to=0;seek_at=now;}
    if((edge&TRIANGLE)&&remote&&track_count(TEXT_TRACK))open_popup(POP_TEXT);
    if((edge&SQUARE)&&remote&&track_count(AUDIO_TRACK)>1)open_popup(POP_AUDIO);
    if((edge&PAD_SHOULDERS)&&remote){
        int next=beside(selected,edge&PAD_R1?1:-1);
        if(next>=0){end_playback(0);restarts=0;play(next);}
    }
}
