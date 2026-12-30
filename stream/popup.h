// SPDX-License-Identifier: GPL-3.0-or-later
// A list to choose from: seasons, categories, subtitles or audio tracks.
enum {POP_SEASON=1,POP_GROUP,POP_TEXT,POP_AUDIO};
enum {POP_ROWS=11,POP_STEP=62};
static int pop,pop_n,pop_at,pop_top;
static int pop_title(void){return pop==POP_SEASON?T_SEASON:pop==POP_GROUP?T_K_CATEGORY:pop==POP_TEXT?T_S_TEXT:T_AUDIO;}
// Categories and subtitles have one more entry in front: all, or none.
static int pop_extra(void){return pop==POP_GROUP||pop==POP_TEXT;}
static void open_popup(int kind){
    int now=-1;
    pop=kind;
    if(kind<=POP_GROUP){
        collect();pop_n=choices;
        for(int i=0;i<choices;i++)if(option[i]==(kind==POP_SEASON?season:group))now=i;
    }else{
        pop_n=track_count(kind==POP_TEXT?TEXT_TRACK:AUDIO_TRACK);
        now=track_now(kind==POP_TEXT?TEXT_TRACK:AUDIO_TRACK);
    }
    pop_n+=pop_extra();pop_at=now+pop_extra();
    if(pop_at<0)pop_at=0;
    pop_top=pop_at-POP_ROWS/2;
    if(!pop_n)pop=0;
}
static Box pop_box(int i){
    int rows=pop_n<POP_ROWS?pop_n:POP_ROWS,h=rows*POP_STEP;
    return (Box){view==MOVIE?1080:560,(H-h)/2+30+i*POP_STEP,view==MOVIE?760:800,POP_STEP-8};
}
static void keep_visible(void){
    if(pop_at<pop_top)pop_top=pop_at;
    if(pop_at>=pop_top+POP_ROWS)pop_top=pop_at-POP_ROWS+1;
    if(pop_top>pop_n-POP_ROWS)pop_top=pop_n-POP_ROWS;
    if(pop_top<0)pop_top=0;
}
// Returns 1 when an entry was chosen. The pointer selects as well.
static int popup_input(Pointer *p,Pad *input,U edge,int *dirty){
    keep_visible();
    if(view!=MOVIE&&aim(p,input,edge,pop_box(pop_at-pop_top)))*dirty=1;
    if(p->visible){
        int i=0;
        while(i<POP_ROWS&&!contains(pop_box(i),*p))i++;
        if(i<POP_ROWS&&i+pop_top<pop_n)pop_at=i+pop_top;else edge&=~CROSS;
    }
    if(edge&PAD_UP)pop_at=pop_at?pop_at-1:pop_n-1;
    if(edge&PAD_DOWN)pop_at=pop_at+1<pop_n?pop_at+1:0;
    if(edge&PAD_L1)pop_at=pop_at>POP_ROWS?pop_at-POP_ROWS:0;
    if(edge&PAD_R1)pop_at=pop_at+POP_ROWS<pop_n?pop_at+POP_ROWS:pop_n-1;
    keep_visible();
    if(edge&CIRCLE){pop=p->visible=0;return 0;}
    if(!(edge&CROSS))return 0;
    int kind=pop,i=pop_at-pop_extra();
    pop=p->visible=0;
    if(kind<=POP_GROUP){
        *(kind==POP_SEASON?&season:&group)=i<0?-1:option[i];
        filter();nav=-1;p->focus=0;
    }else{
        track_select(kind==POP_TEXT?TEXT_TRACK:AUDIO_TRACK,i);
        if(kind==POP_TEXT){save.text_on=i>=0;remember(0);}
    }
    return 1;
}
static void show_popup(U *out){
    char text[200];
    keep_visible();
    Box first=pop_box(0);
    int rows=pop_n<POP_ROWS?pop_n:POP_ROWS;
    panel(out,(Box){first.x-24,first.y-78,first.w+48,rows*POP_STEP+78+66},0xff1c1817,0xff3a5058);
    line(out,first.x+4,first.y-40,tr(pop_title()),accent,W,font24);
    int n=join_number(text,0,pop_at+1);n=join(text,n," / ");join_number(text,n,pop_n);
    line(out,first.x+first.w-measure(text,font18),first.y-40,text,dim,W,font18);
    int now=pop==POP_SEASON?season:pop==POP_GROUP?group:track_now(pop==POP_TEXT?TEXT_TRACK:AUDIO_TRACK);
    for(int k=0;k<rows;k++){
        int i=k+pop_top-pop_extra(),on=0;
        Box b=pop_box(k);
        text[0]=0;
        const char *side="";
        static char number[60];
        if(pop<=POP_GROUP){
            if(i<0)join(text,0,tr(T_ALL_CATEGORIES));
            else if(pop==POP_SEASON){n=join(text,0,tr(T_SEASON));n=join(text,n," ");join_number(text,n,option[i]);}
            else join(text,0,group_name(option[i]));
            on=i<0?now<0:option[i]==now;
            if(i>=0){
                n=0;
                // Russian and Polish have several plural forms, so there the number follows.
                if(pop==POP_SEASON&&(language==3||language==4)){n=join(number,0,tr(T_EPISODES));n=join(number,n,": ");}
                n=join_number(number,n,choice_size[i]);
                if(pop==POP_SEASON&&language!=3&&language!=4){n=join(number,n," ");join(number,n,tr(choice_size[i]==1?T_EPISODE:T_EPISODES));}
                side=number;
            }
        }else{
            join(text,0,i<0?tr(T_NO_TEXT):track_info(pop==POP_TEXT?TEXT_TRACK:AUDIO_TRACK,i)->name);
            on=i==now;
        }
        if(k+pop_top==pop_at)panel(out,b,0xff3a322b,accent);
        if(on)icon(out,b.x+24,b.y+b.h/2,6,'.',accent);
        int right=b.x+b.w-18-measure(side,font18);
        fit(out,b.x+48,b.y+b.h/2,text,k+pop_top==pop_at||on?white:dim,right-b.x-60,font18);
        line(out,right,b.y+b.h/2,side,dim,W,font18);
    }
    int x=first.x+4,y=first.y+rows*POP_STEP+26,end=first.x+first.w;
    x=key_hint(out,x,y,"x",tr(T_K_OK),dim,end);x=key_hint(out,x,y,"o",tr(T_K_BACK),dim,end);
    if(pop_n>POP_ROWS)key_hint(out,x,y,"13",tr(T_K_PAGES),dim,end);
}
