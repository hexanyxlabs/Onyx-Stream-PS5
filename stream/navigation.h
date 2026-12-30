// SPDX-License-Identifier: GPL-3.0-or-later
static void connect(void){
    if(!source(address,fields[mode?3:0],mode?NULL:fields[1],fields[2]))error=INVALID;
    else{target=OPEN_LIST;view=plain(address)&&!http_ok?WARNING:OPEN_LIST;}
}
static void select_source(Pointer *p,Pad *input,U edge,int *dirty){
    const Scene *s=view==HOME?scenes:scene(mode);
    if(aim(p,input,edge,s->box[row]))*dirty=1;
    if(p->visible){
        int i=hover(*p,s,0);if(i<0)edge&=~CROSS;else row=i;
    }
    if(view==HOME){
        if((edge&PAD_UP)&&row>1)row-=2;
        if((edge&PAD_DOWN)&&row<7)row+=2;
        if((edge&PAD_RIGHT)&&!(row%2)&&row<8)row++;
        if((edge&PAD_LEFT)&&row%2)row--;
        if(edge&CROSS){language=row;remember(0);}
        if((edge&CROSS)||((edge&CIRCLE)&&from_settings)){
            view=from_settings?SETTINGS:FORM;row=from_settings?S_LANGUAGE:4;
            from_settings=0;p->visible=0;
        }else if(edge&CIRCLE){help_from=HOME;view=HELP;}
        return;
    }
    int last=s->count-1;
    if(edge&PAD_OPTIONS){clear_private();to_form(p);remember(-1);return;}
    if(edge&CIRCLE){view=HOME;row=language;error=p->visible=0;return;}
    if(edge&PAD_SHOULDERS){mode=!!(edge&PAD_R1);row=4;error=p->visible=0;return;}
    if(edge&PAD_UP)row=row==1?2:row<=3?0:row==4?2+mode:!mode&&row==7?5:!mode&&row==8?6:row-1;
    if(edge&PAD_DOWN)row=row==0?2+mode:row<=3?4:(!mode&&row>=6)?8:row<last?row+1:row;
    if(edge&PAD_RIGHT)row=row==1?4:row==2?3:row==6?7:row;
    if(edge&PAD_LEFT)row=row==7?6:row==3?2:row==0?0:1;
    if(!(edge&CROSS))return;
    p->visible=p->focus=error=0;
    if(!row){view=HOME;row=language;return;}
    if(row==1){drop_thumbs();reset_view();forget();remote=0;tab=6;scan();view=LIBRARY;return;}
    if(row<4){mode=row-2;row=4;return;}
    if(row<last){begin_edit(form_field(row));return;}
    connect();
}
// Opens a series, or plays an entry.
static void open_item(int i,Pointer *p){
    Item *it=&items[i];
    p->visible=error=0;restarts=0;
    if(!is_show(it)){play(i);return;}
    play_next=tab==4&&!query[0];                         // continue watching: start at once
    if(it->series&&it->parts==1){selected=i;view=OPEN_SHOW;return;}   // ask the server for its episodes
    int next=next_up(i);
    p->focus=enter_show(i,p->focus);nav=-1;
    if(play_next&&next>=0)play(next);
}
static void go_to_tab(int t,Pointer *p){set_tab(t);nav=t;p->focus=error=0;}
static void library_input(Pointer *p,Pad *input,U edge,int *dirty){
    if(pop){popup_input(p,input,edge,dirty);return;}
    const Scene *s=scene(3);
    int each=per_page(),wide=grid()->columns;
    if(aim(p,input,edge,nav>=0?focus_box(nav):card(p->focus)))*dirty=1;
    if(p->visible){
        int h=-1;
        for(int i=0;i<4;i++)if(contains(s->box[i],*p))h=i;
        if(remote)for(int i=4;i<9;i++)if(contains(nav_box(i),*p))h=i;
        if(has_choice()&&contains(choice_box(),*p))h=9;
        if(h>=0){
            nav=h;
            if((edge&CROSS)&&h>=4&&h<9){go_to_tab(h,p);return;}
        }else{
            int i=0;while(i<each&&!contains(card(i),*p))i++;
            if(i==each||i+page>=count)edge&=~(CROSS|SQUARE);
            else{p->focus=i;nav=-1;}
        }
    }
    if(edge)error=0;
    if(edge&CIRCLE){
        p->visible=0;
        if(open_show>=0){
            int show=open_show;
            leave_show();filter();page=show_page<count?show_page:0;p->focus=show_focus;nav=-1;
            if(tab==4)p->focus=reveal(show);
            if(p->focus+page>=count)p->focus=0;
            if(!count)nav=tab;
        }else if(!remote)to_form(p);
        else if(query[0]||tab!=4){go_to_tab(4,p);if(count)nav=-1;}
        else{help_from=LIBRARY;view=HELP;}
    }else if((edge&PAD_OPTIONS)&&remote){
        view=SETTINGS;row=sure=p->visible=0;
    }else if((edge&(PAD_L2|PAD_R2))&&has_choice()){
        cycle(edge&PAD_R2?1:-1);nav=-1;p->focus=p->visible=0;
    }else if((edge&TRIANGLE)&&remote){
        begin_edit(-1);p->visible=0;
    }else if(edge&PAD_SHOULDERS){
        if((edge&PAD_L1)&&page>=each)page-=each;
        else if((edge&PAD_R1)&&page+each<count)page+=each;
        nav=-1;p->focus=p->visible=0;
    }else if(nav>=0){
        if(edge&(PAD_LEFT|PAD_RIGHT)){
            int to=nav+(edge&PAD_RIGHT?1:-1);
            if(nav<4&&to>=0&&to<4)nav=to;
            else if(nav>=4&&nav<9&&to>=4&&to<9&&remote){go_to_tab(to,p);return;}   // shows it at once
        }
        if(edge&PAD_UP)nav=nav==9?tab:nav>=4?(nav<7?0:1):nav;
        if(edge&PAD_DOWN){
            if(nav<4&&remote)nav=tab;
            else if(nav<9&&has_choice())nav=9;
            else if(count){nav=-1;p->focus=0;}
        }
        if((edge&CROSS)&&nav>=0){
            p->visible=0;
            if(nav==0){view=SETTINGS;row=sure=0;}
            else if(nav==1){if(remote)begin_edit(-1);}
            else if(nav==2){theme=(theme+1)%4;accent=colors[theme];remember(0);}
            else if(nav==3)to_form(p);
            else if(nav==9)open_popup(open_show>=0?POP_SEASON:POP_GROUP);
            else if(count){nav=-1;p->focus=0;}
        }
    }else{
        int k=p->focus;
        if((edge&PAD_RIGHT)&&k%wide<wide-1&&page+k+1<count)k++;
        if((edge&PAD_LEFT)&&k%wide)k--;
        if(edge&PAD_UP){
            if(k>=wide)k-=wide;else if(page){page-=each;k+=each-wide;}else nav=has_choice()?9:remote?tab:0;
        }
        if((edge&PAD_DOWN)&&page+k+wide<count){if(k<each-wide)k+=wide;else{page+=each;k-=each-wide;}}
        else if((edge&PAD_DOWN)&&(page+k)/wide<(count-1)/wide){     // shorter last row
            int to=count-1;
            if(to/each>page/each)page+=each;
            k=to-page;
        }
        p->focus=k;
        if(k+page>=count||nav>=0)return;
        Item *it=&items[order[k+page]];
        if(edge&SQUARE){
            it->star=!it->star;remember(0);
            if(tab==7&&open_show<0&&!query[0]){
                int at=page;
                filter();page=at<count?at:at?at-each:0;p->visible=0;
                if(page+k>=count)p->focus=count?count-page-1:0;
                if(!count)nav=tab;
            }
        }else if(edge&CROSS)open_item(order[k+page],p);
    }
}
