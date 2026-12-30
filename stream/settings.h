// SPDX-License-Identifier: GPL-3.0-or-later
// The settings, one per row. Left and right change a value.
enum {
    S_SKIP,S_NEXT,S_SLEEP,S_TEXT,S_TEXT_SIZE,S_TEXT_COLOR,S_TEXT_BACK,S_TEXT_PLACE,
    S_TILES,S_KEYS,S_DESIGN,S_LANGUAGE,S_ADULT,S_RELOAD,S_FORGET,S_ROWS
};
static const int setting_name[]={T_S_SKIP,T_S_NEXT,T_S_SLEEP,T_S_TEXT,T_S_TEXT_SIZE,T_S_TEXT_COLOR,T_S_TEXT_BACK,T_S_TEXT_PLACE,
    T_S_TILES,T_S_KEYS,T_S_DESIGN,T_S_LANGUAGE,T_S_ADULT,T_S_RELOAD,T_S_FORGET};
_Static_assert(sizeof setting_name/sizeof setting_name[0]==S_ROWS,"one name per row");
static int sure;
static const int skips[]={5,10,15,20,30,60},sleeps[]={0,15,30,45,60,90,120},zooms[]={100,125,150,200};
static Box setting(int i){return (Box){48,190+52*i,1120,47};}
static int turn(int *value,const int *list,int n,int step){
    int i=0;
    while(i<n-1&&list[i]!=*value)i++;
    return *value=list[(i+step+n)%n];
}
static int turn_index(int *value,int n,int step){return *value=(*value+step+n)%n;}
static void change(int step,L now){
    if(row==S_SKIP)turn(&skip,skips,6,step);
    else if(row==S_NEXT)save.no_next=!save.no_next;
    else if(row==S_SLEEP){turn(&sleep_minutes,sleeps,7,step);sleep_at=sleep_minutes?now+sleep_minutes*60000000UL:0;return;}
    else if(row==S_TEXT)save.text_on=!save.text_on;
    else if(row==S_TEXT_SIZE)turn_index(&save.text_size,5,step);
    else if(row==S_TEXT_COLOR)turn_index(&save.text_color,3,step);
    else if(row==S_TEXT_BACK)turn_index(&save.text_back,3,step);
    else if(row==S_TEXT_PLACE)turn_index(&save.text_place,4,step);
    else if(row==S_TILES){turn_index(&save.tiles,3,step);filter();}
    else if(row==S_KEYS)turn(&zoom,zooms,4,step);
    else if(row==S_DESIGN){turn_index(&theme,4,step);accent=colors[theme];}
    else if(row==S_ADULT){save.hide_adult=!save.hide_adult;filter();}
    else return;
    remember(0);
}
static void settings_input(Pointer *p,Pad *data,U edge,L now,int *dirty){
    if(aim(p,data,edge,setting(row)))*dirty=1;
    if(p->visible){
        int i=0;while(i<S_ROWS&&!contains(setting(i),*p))i++;
        if(i==S_ROWS)edge&=~CROSS;else row=i;
    }
    if(edge&~CROSS)sure=0;
    if(edge&PAD_DOWN)row=row+1<S_ROWS?row+1:0;
    if(edge&PAD_UP)row=row?row-1:S_ROWS-1;
    if(edge&PAD_LEFT)change(-1,now);
    if(edge&PAD_RIGHT)change(1,now);
    if(edge&(CIRCLE|PAD_OPTIONS)){view=LIBRARY;page=0;nav=-1;p->focus=p->visible=0;if(!count)nav=tab;return;}
    if(!(edge&CROSS))return;
    if(row==S_LANGUAGE){from_settings=1;view=HOME;row=language;p->visible=0;}
    else if(row==S_RELOAD){if(remote){error=0;view=OPEN_LIST;load_step=0;p->visible=0;}}
    else if(row==S_FORGET){
        if(!sure){sure=1;return;}
        sure=0;clear_private();to_form(p);remember(-1);
    }else change(1,now);
}
static const char *const languages[]={"Deutsch","Türkçe","English","Русский","Polski","Română","Français","Español","Italiano"};
static const char *setting_value(int i){
    static char text[200];
    int n;
    switch(i){
    case S_SKIP:n=join_number(text,0,skip);n=join(text,n," ");join(text,n,tr(T_SECONDS));return text;
    case S_NEXT:return tr(save.no_next?T_OFF:T_ON);
    case S_SLEEP:if(!sleep_minutes)return tr(T_OFF);n=join_number(text,0,sleep_minutes);n=join(text,n," ");join(text,n,tr(T_MINUTES));return text;
    case S_TEXT:return tr(save.text_on?T_ON:T_OFF);
    case S_TEXT_SIZE:return tr(T_SIZE_S+save.text_size);
    case S_TEXT_COLOR:return tr(T_WHITE+save.text_color);
    case S_TEXT_BACK:return tr(save.text_back==2?T_BACK_OFF:save.text_back?T_BACK_SOLID:T_BACK_SOFT);
    case S_TEXT_PLACE:return tr(T_PLACE_BOTTOM+save.text_place);
    case S_TILES:return tr(T_SMALL+save.tiles);
    case S_KEYS:n=join_number(text,0,zoom);join(text,n," %");return text;
    case S_ADULT:return tr(save.hide_adult?T_ON:T_OFF);
    case S_LANGUAGE:return languages[language];
    default:return "";
    }
}
static void show_settings(U *out){
    show_top(out);
    line(out,48,140,tr(T_SETTINGS),white,1100,font24);
    for(int i=0;i<S_ROWS;i++){
        Box b=setting(i);int focus=i==row;
        panel(out,b,focus?0xff3a322b:0xff1a1717,focus?accent:0xff24333a);
        const char *value=setting_value(i);
        int w=measure(value,font18),y=b.y+b.h/2,middle=b.x+b.w-190;
        fit(out,b.x+22,y,tr(i==S_FORGET&&sure?T_SURE:setting_name[i]),i==S_FORGET&&sure?0xff6f6cff:focus?white:dim,740,font18);
        if(i<S_LANGUAGE||i==S_ADULT){
            icon(out,b.x+b.w-355,y,9,'<',focus?accent:0xff6a6060);icon(out,b.x+b.w-25,y,9,'>',focus?accent:0xff6a6060);
            if(i==S_DESIGN)for(int k=0;k<4;k++){
                if(k==theme)icon(out,middle-90+60*k,y,17,'.',white);
                icon(out,middle-90+60*k,y,13,'.',colors[k]);
            }
            else line(out,middle-w/2,y,value,focus?accent:white,W,font18);
        }else if(i==S_LANGUAGE)line(out,middle-w/2,y,value,focus?accent:white,W,font18);
    }
    // How subtitles will look.
    Box tv={1210,190,662,372};
    panel(out,tv,0xff4a3a2c,0xff3a5058);
    U *whole=keyboard_base;keyboard_background_ready=0;    // not needed at the same time
    for(int y=0;y<H;y++)rect(whole,0,y,W,1,blend(0xff6b5138,0xff241c18,255*y/H));
    caption_out=whole;caption_bottom=caption_place();
    draw_text(whole,tr(T_PREVIEW),save.text_size);
    for(int y=0;y<360;y++)for(int x=0;x<638;x++){           // a third of the size, averaged
        U sum[3]={0};
        for(int k=0;k<9;k++){U c=whole[offset(x*3+k%3+3,y*3+k/3)];for(int m=0;m<3;m++)sum[m]+=c>>8*m&255;}
        out[offset(tv.x+12+x,tv.y+6+y)]=0xff000000|sum[0]/9|sum[1]/9<<8|sum[2]/9<<16;
    }
    rect(out,0,1000,W,80,0xff191514);
    int x=50;
    x=key_hint(out,x,1037,"d",tr(T_K_CHANGE),dim,1760);x=key_hint(out,x,1037,"x",tr(T_K_OK),dim,1760);
    key_hint(out,x,1037,"o",tr(T_K_BACK),dim,1760);
}
