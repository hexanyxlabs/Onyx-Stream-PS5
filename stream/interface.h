// SPDX-License-Identifier: GPL-3.0-or-later
static int editing,selected,target,active_pad=-1,help_from,play_next;
static const char *pair_link;
#include "qr.h"
#include "icons.h"
extern int sceSystemServiceLoadExec(const char *,void *);
extern int sceSystemServiceGetStatus(void *state);
extern int sceNetInit(void);
static int overlay(void){
    struct {int events;unsigned char ui,background,reserved[258];} s={0};
    return sceSystemServiceGetStatus(&s)==0&&(s.ui||s.background);
}
int cancelled(void){
    Pad p={0};
    return overlay()||(active_pad>=0&&scePadReadState(active_pad,&p)==0&&(p.buttons&CIRCLE));
}
const char *pair_label(int i){return tr(T_P_NAME+i);}
// Error codes from online.h are the first entries of the string table.
_Static_assert(T_INVALID==INVALID&&T_FAILED==FAILED&&T_EMPTY==EMPTY&&T_LARGE==LARGE&&
    T_UNSUPPORTED==UNSUPPORTED&&T_CANCEL==CANCEL&&T_DENIED==DENIED&&T_TIMEOUT==TIMEOUT,"error text order");
static const char *message(void){return tr(error);}
static void clear_private(void){
    drop_thumbs();forget();memset(fields,0,sizeof fields);memset(draft,0,sizeof draft);memset(address,0,sizeof address);
    memset(items,0,sizeof items);total=count=0;
}
static void to_form(Pointer *p){
    drop_thumbs();reset_view();forget();total=count=0;
    view=FORM;row=4;error=0;
    p->visible=p->focus=0;remote=0;
}
// Small helpers to put texts together.
static int put(char *s,int n){
    char digits[12];int k=0,len=0;
    do{digits[k++]='0'+n%10;n/=10;}while(n);
    while(k)s[len++]=digits[--k];
    s[len]=0;return len;
}
static int join(char *to,int n,const char *s){
    while(*s&&n<190)to[n++]=*s++;
    to[n]=0;return n;
}
static int join_number(char *to,int n,int value){char s[12];put(s,value<0?0:value);return join(to,n,s);}
// The title without the name of the series in front, or the name alone.
static const char *short_title(const Item *it){
    static char name[128];
    if(is_show(it)){memcpy(name,it->title,it->base);name[it->base]=0;return name;}
    if(open_show>=0&&it->base){
        const char *s=it->title+it->base;
        while(*s&&strange(*s))s++;
        if(*s)return s;
    }
    return it->title;
}
static void dim_screen(U *out){for(U i=0;i<FRAME_WORDS;i++)out[i]=0xff000000|(out[i]>>2&0x3f3f3f);}

static const char *keys(void){
    if(symbols)return "1234567890!@#$%^&*()+-=[]{}|~ ?<>;,'\".-_:/@";
    return caps?"1234567890QWERTYUIOPASDFGHJKL ZXCVBNM.-_:/@":
                "1234567890qwertyuiopasdfghjkl zxcvbnm.-_:/@";
}
static int keyboard_background_ready;
static void begin_edit(int field){
    keyboard_background_ready=0;
    editing=field;
    const char *s=field<0?query:fields[field];
    int n=length(s);memcpy(draft,s,n+1);
    view=SEARCH;key=10;caps=symbols=0;caret=n;
}
#ifdef ONYX_SIM
int plan_move(int i,int edge){load_ui();return neighbor(i,edge,scene(2));}
#endif
static void keyboard(U edge,Pointer *p,Pad *input){
    const Scene *s=scene(2);
    key=neighbor(key,edge,s);
    aim(p,input,edge,scaled(s->box[key]));
    if(p->visible){
        int i=hover(*p,s,1);
        if(i>=0)key=i;else edge&=~CROSS;
    }
    if(edge&PAD_OPTIONS){                                  // 100, 125, 150 and 200 percent
        zoom=zoom<125?125:zoom<150?150:zoom<200?200:100;
        keyboard_background_ready=0;p->visible=0;remember(0);return;
    }
    if(edge&CROSS){
        if(key==29)edge=PAD_L2;
        else if(key==43){draft[0]=0;caret=0;return;}
        else if(key==44)edge=TRIANGLE;
        else if(key==45)edge=SQUARE;
        else if(key==46)edge=CIRCLE;
        else if(key==47)edge=PAD_R2;
    }
    if(edge&(PAD_R2|CIRCLE)){
        if(edge&PAD_R2){
            if(editing<0){leave_show();group=-1;memcpy(query,draft,sizeof query);query[sizeof query-1]=0;filter();nav=count?-1:1;}
            else{memcpy(fields[editing],draft,sizeof draft);row++;}
        }
        view=editing<0?LIBRARY:FORM;
        memset(draft,0,sizeof draft);p->visible=0;return;
    }
    if(edge&PAD_L2)caps=!caps;
    if(edge&PAD_R3)symbols=!symbols;
    int n=length(draft);
    if((edge&PAD_L1)&&caret)caret--;
    if((edge&PAD_R1)&&caret<n)caret++;
    if((edge&SQUARE)&&caret){
        memmove(draft+caret-1,draft+caret,n-caret+1);caret--;
    }else if(((edge&TRIANGLE)||((edge&CROSS)&&key<43))&&n<(editing<0?31:URL-1)){
        memmove(draft+caret+1,draft+caret,n-caret+1);
        draft[caret++]=(edge&TRIANGLE)?' ':keys()[key];
    }
}
static void centered(U *out,Box b,const char *s,int px,U color){
    int w=big_width(s,px);
    if(w>b.w-8){px=px*(b.w-8)/w;w=big_width(s,px);}
    big_text(out,b.x+(b.w-w)/2,b.y+b.h/2,s,px,color,b.x+b.w);
}
static void keyboard_frame(U *out){
    const Scene *s=scene(2);
    Box b=scaled((Box){s->x,s->y,s->w,s->h});
    panel(out,b,0xff171517,0xff24333a);
    rect(out,b.x+15*zoom/100,scaled((Box){0,s->y+40,1,1}).y,b.w-30*zoom/100,2,0xff3a5058);
    for(int i=0;i<48;i++)panel(out,scaled(s->box[i]),0xff211e1e,0xff24333a);
    static const int words[]={T_K_ALL,T_K_SPACE,0,T_K_ABORT,T_K_DONE};
    for(int i=43;i<48;i++)if(i!=45)centered(out,scaled(s->box[i]),tr(words[i-43]),13*zoom/100,white);
    Box shift=scaled(s->box[29]),back=scaled(s->box[45]);
    icon(out,shift.x+shift.w/2,shift.y+shift.h/2,14*zoom/100,'^',white);
    icon(out,back.x+back.w/2,back.y+back.h/2,14*zoom/100,'<',white);
    // What the buttons do, above the keys.
    Box bar={280,b.y-54,1360,42};
    pill(out,bar,12,0xff191514,255);
    int x=bar.x+22,y=bar.y+21,end=bar.x+bar.w;
    x=key_hint(out,x,y,"s",tr(T_K_DELETE),dim,end);x=key_hint(out,x,y,"t",tr(T_K_SPACE),dim,end);
    x=key_hint(out,x,y,"4",tr(T_K_DONE),dim,end);x=key_hint(out,x,y,"o",tr(T_K_BACK),dim,end);
    x=key_hint(out,x,y,"2",tr(T_K_CASE),dim,end);x=key_hint(out,x,y,"5",tr(T_K_SIGNS),dim,end);
    key_hint(out,x,y,"p",tr(T_K_SIZE),dim,end);
}
static void show_keyboard(U *out){
    const Scene *s=scene(2);
    int px=15*zoom/100;
    copy_frame(out,keyboard_base);
    for(int i=0;i<43;i++)if(i!=29){
        char c[]={keys()[i],0};
        centered(out,scaled(s->box[i]),c,px,white);
    }
    if(caps)outline(out,scaled(s->box[29]),accent);
    outline(out,scaled(s->box[key]),white);
    Box b=scaled((Box){s->x+18,s->y+24,s->w-36,2});
    int x=b.x,start=caret,width=0;
    while(start>0){
        char c[]={editing==2?'*':draft[start-1],0};
        width+=big_width(c,px);
        if(width>b.w-2*px)break;
        start--;
    }
    for(int i=start;x<b.x+b.w-px;i++){
        if(i==caret)rect(out,x,b.y-px*2/3,2,px*4/3,accent);
        if(!draft[i])break;
        char c[]={editing==2?'*':draft[i],0};
        x=big_text(out,x,b.y,c,px,white,W);
    }
}
static int form_field(int i){return mode?3:i==4?4:i-5;}
// The left half of the login screen: how to use the phone, and whether the
// login is kept. The space below the box differs between languages.
static void show_phone(U *out){
    int top=0;
    for(int y=280;y<620&&!top;y++){
        U side=out[offset(160,y)];int other=0;
        for(int x=230;x<780;x+=10)other+=out[offset(x,y)]!=side;
        if(other>=54)top=y;                  // upper border of the box
    }
    if(!top||top>470)return;
    for(int y=top-68;y<top-26;y++)for(int x=190;x<830;x++)out[offset(x,y)]=out[offset(160,y)];
    line(out,196,top-46,tr(saved?T_SAVED:T_NOT_SAVED),dim,860,font18);
    int y=top+146;
    if(!pair_link||!qr_make(pair_link)){line(out,196,y+20,tr(T_QR_WAIT),dim,860,font18);return;}
    int cell=(806-y)/(qr_size+8),side=cell*(qr_size+8);
    if(cell>7){cell=7;side=cell*(qr_size+8);}
    rect(out,196,y,side,side,0xffffffff);
    for(int j=0;j<qr_size;j++)for(int i=0;i<qr_size;i++)
        if(qr_cell[j][i])rect(out,196+cell*(i+4),y+cell*(j+4),cell,cell,0xff000000);
    int x=196+side+24;
    line(out,x,y+24,tr(T_QR),accent,862,font24);
    wrapped(out,x,y+66,tr(T_QR_HINT),dim,813-x,font18,(side-66)/30,30);
    line(out,x,y+side-18,pair_link+7,dim,870,font13);
}
static void show_form(U *out){
    const Scene *s=scene(mode);
    render(out,scene_id(mode));
    show_phone(out);
    for(int i=4;i<s->count-1;i++){
        int n=form_field(i);
        if(!fields[n][0])continue;
        Box b=s->box[i];
        rect(out,b.x+9,b.y+6,b.w-18,b.h-12,0xff22140d);
        line(out,b.x+16,b.y+b.h/2,n==2||n==3?"********":fields[n],white,b.x+b.w-15,font18);
    }
    outline(out,s->box[row],accent);
    int x=195;
    x=key_hint(out,x,965,"x",tr(T_K_OK),dim,1750);x=key_hint(out,x,965,"1","Xtream",dim,1750);
    x=key_hint(out,x,965,"3","M3U",dim,1750);x=key_hint(out,x,965,"p",tr(T_K_CLEAR),dim,1750);
    key_hint(out,x,965,"o",tr(T_K_BACK),dim,1750);
    if(error){                                       // in front of everything, so that nobody misses it
        panel(out,(Box){176,990,1568,62},0xff241470,0xff5050ff);
        line(out,206,1022,message(),white,1720,font24);
    }
}

// The row of tabs is drawn here. nav: 0 settings, 1 search, 2 colour, 3 account,
// 4 to 8 the tabs, 9 the button for seasons or categories, -1 the entries.
static const char *tab_name(int i){
    static const int names[]={T_RESUME,T_SERIES,T_MOVIES,T_FAVOURITES,T_LIVE};
    return tr(names[i-4]);
}
static Box nav_box(int i){
    if(i<4)return scene(3)->box[i];
    int x=48;
    for(int k=4;k<i;k++)x+=measure(tab_name(k),font18)+52;
    return (Box){x,108,measure(tab_name(i),font18)+40,46};
}
static const char *choice_text(void){
    static char s[200];
    if(open_show<0)return group<0?tr(T_ALL_CATEGORIES):group_name(group);
    int n=join(s,0,tr(T_SEASON));n=join(s,n," ");
    if(season>=0)join_number(s,n,season);else join(s,n,"-");
    return s;
}
static const char *list_title(void){
    static char s[200];
    if(open_show>=0){memcpy(s,items[open_show].title,items[open_show].base);s[items[open_show].base]=0;return s;}
    if(query[0]){int n=join(s,0,tr(T_K_SEARCH));n=join(s,n,": ");join(s,n,query);return s;}
    return !remote?"Onyx Local":tab_name(tab);
}
static Box choice_box(void){
    int x=measure(list_title(),font24),w=measure(choice_text(),font18);
    return (Box){48+(x>900?900:x)+34,184,(w>520?520:w)+78,48};
}
static Box focus_box(int i){return i==9?choice_box():nav_box(i);}
static void show_top(U *out){
    rect(out,0,0,W,H,ink);
    render(out,scene_id(3));
    const Scene *s=scene(3);
    // Take away the tabs in the artwork. Its background changes slowly.
    int end=s->box[s->count-1].x+s->box[s->count-1].w+24;
    for(int y=100;y<165;y++){
        U a=out[offset(30,y)],b=out[offset(end,y)];
        for(int x=30;x<end;x++)out[offset(x,y)]=blend(a,b,255*(x-30)/(end-30));
    }
    fade(out,s->y+s->h,240,ink);
}
static void star(U *out,int x,int y){
    pill(out,(Box){x-15,y-15,30,30},15,ink,200);
    line(out,x-measure("*",font24)/2,y+4,"*",accent,x+20,font24);
}
static void progress(U *out,const Item *it,int x,int y,int w){
    if(is_show(it)||it->kind==8||!it->seen)return;
    int part=!it->resume?w:it->length>0?(int)((L)w*it->resume/it->length):0;
    if(part>w)part=w;
    rect(out,x,y,w,5,0xff4a4040);
    if(part)rect(out,x,y,part,5,accent);
}
static void show_library(U *out,Pointer p){
    show_top(out);
    const Scene *s=scene(3);
    if(remote)for(int i=4;i<9;i++){
        Box b=nav_box(i);int on=i==tab&&!query[0];
        line(out,b.x+20,b.y+b.h/2,tab_name(i),on||nav==i?white:dim,W,font18);
        if(on)rect(out,b.x+8,b.y+b.h-3,b.w-16,3,accent);
    }
    Box search_box=s->box[1];
    if(query[0]){
        rect(out,search_box.x+38,search_box.y+6,search_box.w-50,search_box.h-12,0xff22140d);
        line(out,search_box.x+46,search_box.y+search_box.h/2,query,
             white,search_box.x+search_box.w-20,font18);
    }
    int each=per_page(),wide=posters();
    fit(out,48,208,list_title(),white,900,font24);
    if(has_choice()){
        Box b=choice_box();
        panel(out,b,0xff2a2522,0xff3a5058);
        fit(out,b.x+20,b.y+b.h/2,choice_text(),accent,b.w-78,font18);
        icon(out,b.x+b.w-30,b.y+b.h/2,13,'_',accent);
    }
    if(nav>=0&&(remote||nav<4))outline(out,focus_box(nav),white);
    char text[200];
    int n=join_number(text,0,count?page/each+1:0);
    n=join(text,n," / ");join_number(text,n,(count+each-1)/each);
    line(out,1868-measure(text,font18),208,text,dim,W,font18);
    for(int i=0;i<each&&i+page<count;i++){
        Box b=card(i);Item *item=&items[order[i+page]];
        int focus=nav<0&&i==p.focus;
        const Thumb *pic=remote?thumb(item):0;
        if(pic&&pic->state!=READY)pic=0;
        const char *label=short_title(item);
        const Letter *face=save.tiles||!wide?font18:font13;
        int step=face==font18?25:19;
        if(wide){
            panel(out,b,0xff1f1712,focus?accent:0xff24333a);
            if(pic)draw_thumb(out,pic,b.x,b.y);
            else wrapped(out,b.x+12,b.y+b.h/2-step,label,dim,b.w-22,face,4,step);
            if(tab==4)progress(out,item,b.x+10,b.y+b.h-14,b.w-20);
            if(item->star)star(out,b.x+b.w-22,b.y+22);
            if(focus)outline(out,b,accent);
            int y=wrapped(out,b.x+2,b.y+b.h+20,label,focus?white:dim,b.w-2,face,tab==4&&item->series?1:2,step);
            if(tab==4&&item->series&&item->episode){            // where it goes on
                n=join(text,0,"S");n=join_number(text,n,item->season);n=join(text,n,"  E");join_number(text,n,item->episode);
                line(out,b.x+2,y,text,accent,b.x+b.w,font13);
            }
            continue;
        }
        panel(out,b,focus?0xff1b2029:0xff161414,0xff24333a);
        if(focus)outline(out,b,accent);
        const Grid *g=grid();
        int left=b.x+24,right=b.x+b.w-(item->star?50:18),margin=(b.h-g->pic_h)/2;
        if(remote){                                             // the same place with and without a picture
            if(pic)draw_thumb(out,pic,b.x+margin,b.y+margin);
            else panel(out,(Box){b.x+margin,b.y+margin,g->pic_w,g->pic_h},0xff1f1b1b,0xff2b2626);
            left=b.x+margin+g->pic_w+18;
        }
        face=save.tiles==2?font24:font18;step=save.tiles==2?32:25;
        int y=wrapped(out,left,b.y+(save.tiles?34:26),label,white,right-left,face,2,step);
        if(open_show>=0){
            n=join(text,0,tr(T_EPISODE));n=join(text,n," ");join_number(text,n,item->episode);
            line(out,left,y+4,text,dim,b.x+b.w-10,save.tiles?font18:font13);
        }else fit(out,left,y+4,item->group>=0&&remote?group_name(item->group):item->kind==5?tr(T_SERIES):item->kind==6?tr(T_MOVIES):tr(T_LIVE),
            dim,b.x+b.w-14-left,save.tiles?font18:font13);
        progress(out,item,left,b.y+b.h-13,b.x+b.w-20-left);
        if(item->star)star(out,b.x+b.w-26,b.y+26);
    }
    if(!count)wrapped(out,56,360,tr(tab==4&&!query[0]&&remote?T_START_HERE:T_NONE),dim,1500,font24,3,40);
    rect(out,0,1000,W,80,0xff191514);
    if(error){panel(out,(Box){48,930,1824,56},0xff241470,0xff5050ff);line(out,72,959,message(),white,1850,font18);}
    int x=50,y=1037,end=1760;
    x=key_hint(out,x,y,"x",tr(nav<0?T_K_PLAY:T_K_OK),dim,end);
    x=key_hint(out,x,y,"o",tr(remote&&open_show<0&&tab==4&&!query[0]?T_K_QUIT:T_K_BACK),dim,end);
    if(remote){
        if(has_choice())x=key_hint(out,x,y,"24",tr(open_show>=0?T_SEASON:T_K_CATEGORY),dim,end);
        x=key_hint(out,x,y,"t",tr(T_K_SEARCH),dim,end);
    }
    x=key_hint(out,x,y,"s",tr(T_K_FAVOURITE),dim,end);
    if(count>each)x=key_hint(out,x,y,"13",tr(T_K_PAGES),dim,end);
    if(remote)key_hint(out,x,y,"p",tr(T_SETTINGS),dim,end);
}
#include "popup.h"
#include "player.h"
#include "settings.h"
static void show_screen(U *out,Pointer p,int base){
    int x=156;
    if(base==HOME){render(out,0);outline(out,scenes[0].box[row],white);}
    else if(base==FORM)show_form(out);
    else if(base==LIBRARY)show_library(out,p);
    else if(base==SETTINGS)show_settings(out);
    else{
        rect(out,0,0,W,H,ink);
        line(out,156,106,"Onyx Stream     " ONYX_VERSION,accent,1760,font24);
        if(view==WARNING){
            line(out,156,300,tr(T_HTTP),white,1760,font24);
            wrapped(out,156,415,tr(T_HTTP_INFO),dim,1600,font24,4,44);
            x=key_hint(out,x,640,"x",tr(T_K_GO_ON),accent,1760);
            key_hint(out,x,640,"o",tr(T_K_BACK),accent,1760);
        }else if(view==HELP){
            line(out,156,420,tr(T_CLOSE),white,1760,font24);
            x=key_hint(out,x,550,"x",tr(T_K_QUIT),accent,1760);
            key_hint(out,x,550,"o",tr(T_K_BACK),accent,1760);
        }else{
            wrapped(out,156,420,view==OPEN_LIST?tr(T_LOADING):items[selected].title,white,1600,font24,2,40);
            if(view!=OPEN_LIST)line(out,156,520,tr(T_OPENING),dim,1760,font24);
            if(view==OPEN_LIST&&load_step){          // a bar for the steps, and the number of entries
                char text[16];
                rect(out,156,490,980,10,0xff24333a);rect(out,156,490,980*load_step/LOAD_STEPS,10,accent);
                put(text,total);line(out,1160,496,text,dim,1760,font18);
            }
            key_hint(out,156,620,"o",tr(T_K_ABORT),accent,1760);
        }
    }
    if(base==HOME||base==FORM||base==LIBRARY||base==SETTINGS){
        // The running version is always visible, so a stale eboot.bin is easy to spot.
        line(out,1800,1037,ONYX_VERSION,dim,1910,font18);
        if(loaded<0)ui_ready=0;
    }
}
static void ui_error(U *out){
    rect(out,0,0,W,H,ink);
    line(out,144,300,"Onyx Stream     " ONYX_VERSION,accent,1810,font24);
    line(out,144,430,"ui2.bin fehlt, ist unvollständig oder gehört zu einer anderen Version.",white,1810,font24);
    line(out,144,480,"Bitte Onyx beenden, den Ordner ONYX01777 löschen und komplett neu übertragen.",dim,1810,font24);
    line(out,144,620,"ui2.bin is missing, incomplete or from another version.",white,1810,font24);
    line(out,144,670,"Close Onyx, delete the ONYX01777 folder and copy the complete folder again.",dim,1810,font24);
}
static void menu(U *out,Pointer p,int connected){
    if(!ui_ready){ui_error(out);return;}
    if(view==SEARCH){
        if(!keyboard_background_ready){
            show_screen(keyboard_base,p,editing<0?LIBRARY:FORM);
            dim_screen(keyboard_base);
            keyboard_frame(keyboard_base);
            keyboard_background_ready=1;
        }
        show_keyboard(out);
    }else{
        show_screen(out,p,view);
        if(!ui_ready){ui_error(out);return;}
        if(pop){dim_screen(out);show_popup(out);}
    }
    if(!connected){pill(out,(Box){660,20,600,56},16,0xff241470,255);centered(out,(Box){670,20,580,56},tr(T_LOST),24,white);}
    if(p.visible)for(int i=0;i<32&&p.y+i<H;i++)for(int j=0;j<=i&&i+j<42&&p.x+j<W;j++)
        out[offset(p.x+j,p.y+i)]=j<2||j>=i-1?ink:white;
}
