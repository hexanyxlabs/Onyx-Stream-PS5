// SPDX-License-Identifier: GPL-3.0-or-later
// Playlist views: posters for films and series, and cards with logos for
// channels, episodes and mixed lists. Also what is kept between sessions.
// tab: 4 continue watching, 5 series, 6 films, 7 favourites, 8 live channels.
static int remote,open_show=-1,group=-1,season=-1,show_page,show_focus,http_ok,saved=-1,stamp;
static Save save;
static unsigned char adult[MAX_GROUPS];
typedef struct {int columns,rows,across,down,w,h,pic_w,pic_h;} Grid;
static int posters(void){return remote&&open_show<0&&!query[0]&&tab<=6;}
static const Grid *grid(void){
    static const Grid sizes[2][3]={
        {{4,6,456,121,440,106,120,82},{3,5,608,145,592,128,150,100},{2,4,920,182,887,160,176,116}},
        {{12,3,152,245,136,194,136,194},{10,2,183,350,165,235,165,235},{8,2,229,367,205,292,205,292}}};
    return &sizes[posters()][save.tiles];
}
static int per_page(void){return grid()->columns*grid()->rows;}
static Box card(int i){
    const Grid *g=grid();
    return (Box){48+g->across*(i%g->columns),252+g->down*(i/g->columns),g->w,g->h};
}
// An entry that stands for a whole series.
static int is_show(const Item *it){return remote&&open_show<0&&it->kind==5&&(it->series||it->parts>1);}
static int in_tab(int i){
    const Item *it=&items[i];
    if(open_show>=0)return it->kind==5&&it->show==open_show&&!it->series;
    if(save.hide_adult&&it->group>=0&&adult[it->group])return 0;
    if(remote&&it->kind==5&&it->show!=i&&!(tab==7&&it->star&&!query[0]))return 0;
    if(query[0])return match(it->title);          // the search covers everything
    if(tab==4)return it->when&&it->kind<8&&(is_show(it)||it->resume>0);
    return tab==7?it->star:it->kind==tab;
}
static int later(int a,int b){
    const Item *x=&items[a],*y=&items[b];
    if(tab==4&&open_show<0)return x->when<y->when;
    if(x->season!=y->season)return x->season>y->season;
    if(x->episode!=y->episode)return x->episode>y->episode;
    return a>b;
}
static void filter(void){
    count=0;page=0;stamp++;
    for(int i=0;i<total;i++){
        if(!in_tab(i))continue;
        if(open_show>=0?season>=0&&items[i].season!=season:group>=0&&items[i].group!=group)continue;
        order[count++]=i;
    }
    if(open_show>=0||(tab==4&&!query[0]))
        for(int gap=count/2;gap;gap/=2)for(int i=gap;i<count;i++){
            int v=order[i],j=i;
            for(;j>=gap&&later(order[j-gap],v);j-=gap)order[j]=order[j-gap];
            order[j]=v;
        }
}
// All seasons of the series, or all categories of the tab, with their size.
static int option[MAX_GROUPS],choice_size[MAX_GROUPS],choices;
static void collect(void){
    int all=open_show>=0?1000:groups();
    if(all>MAX_GROUPS)all=MAX_GROUPS;
    memset(choice_size,0,sizeof choice_size);choices=0;
    for(int i=0;i<total;i++)if(in_tab(i)){
        int v=open_show>=0?items[i].season:items[i].group;
        if(v>=0&&v<all)choice_size[v]++;
    }
    for(int v=0;v<all;v++)if(choice_size[v]){choice_size[choices]=choice_size[v];option[choices++]=v;}
}
// The button for them exists.
static int has_choice(void){return remote&&(open_show>=0||(tab>4&&!query[0]&&groups()>0));}
static void cycle(int step){
    if(!has_choice())return;
    collect();
    if(!choices)return;
    int now=open_show>=0?season:group,at=0,first=open_show>=0?0:-1;
    while(at<choices&&option[at]!=now)at++;
    if(at==choices)at=-1;
    at+=step;
    if(at<first)at=choices-1;
    if(at>=choices)at=first;
    *(open_show>=0?&season:&group)=at<0?-1:option[at];
    filter();
}
// The episode or channel after (1) or before (-1) an entry, or -1.
static int beside(int from,int step){
    const Item *it=&items[from];int best=-1;
    if(it->kind==8){
        for(int i=0;i<count;i++)if(order[i]==from){
            for(i+=step;i>=0&&i<count;i+=step)if(items[order[i]].kind==8)return order[i];
            return -1;
        }
        return -1;
    }
    if(it->kind!=5||!remote)return -1;
    int keep_show=open_show;open_show=it->show;             // compare by number
    for(int i=0;i<total;i++){
        if(i==from||items[i].kind!=5||items[i].show!=it->show||items[i].series)continue;
        if(step>0?later(i,from)&&(best<0||later(best,i)):later(from,i)&&(best<0||later(i,best)))best=i;
    }
    open_show=keep_show;
    return best;
}
// Where to go on in a series: the last episode, or the one after it when that
// has been watched to the end. -1: nothing has been watched.
static int next_up(int show){
    int last=-1;
    for(int i=0;i<total;i++){
        const Item *it=&items[i];
        if(it->kind==5&&it->show==show&&!it->series&&it->seen&&it->when&&(last<0||it->when>items[last].when))last=i;
    }
    if(last>=0&&!items[last].resume){int next=beside(last,1);if(next>=0)return next;}
    return last;
}
// Moves to the page with this entry and returns its place there.
static int reveal(int i){
    for(int k=0;k<count;k++)if(order[k]==i){page=k/per_page()*per_page();return k-page;}
    return 0;
}
static void leave_show(void){open_show=season=-1;}
static int enter_show(int i,int focus){
    int at=next_up(i);
    show_page=page;show_focus=focus;open_show=i;season=-1;
    if(at<0){cycle(1);return 0;}
    season=items[at].season;filter();
    return reveal(at);
}
static void set_tab(int t){leave_show();group=-1;query[0]=0;tab=t;filter();}
static void reset_view(void){leave_show();group=-1;tab=4;nav=-1;query[0]=0;}

// Names of categories that the settings can hide.
static void find_adult(void){
    static const char *const words[]={"xxx","adult","adults","erotik","erotic","porn","porno","hot","nude","18+","+18"};
    for(int g=0;g<groups()&&g<MAX_GROUPS;g++){
        char s[80]=" ";int n=1;
        for(const char *p=group_name(g);*p&&n<76;p++){
            int c=lower(*p);
            s[n++]=(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||(c&128)?c:' ';
        }
        s[n++]=' ';s[n]=0;adult[g]=0;
        for(int at=0;s[at];at++){
            for(U w=0;w<sizeof words/sizeof words[0];w++){
                int k=length(words[w]),i=0;
                while(i<k&&s[at+1+i]==words[w][i])i++;
                if(i==k&&s[at]==' '&&s[at+1+k]==' ')adult[g]=1;
            }
            const char *const parts[]={"erwachsen","ab 18"};
            for(int w=0;w<2;w++){int i=0;while(parts[w][i]&&s[at+i]==parts[w][i])i++;if(!parts[w][i])adult[g]=1;}
        }
    }
}

// Pictures are loaded by other threads: this page first, then the next one.
static Thumb thumbs[THUMBS];
static U thumb_clock;
static int shown_stamp=-1,shown_page,shown_done;
static void drop_thumbs(void){
    pictures_stop();shown_stamp=-1;
    for(int i=0;i<THUMBS;i++){thumbs[i].url=0;thumbs[i].state=NOTHING;}
}
static Thumb *thumb(const Item *it){
    const Grid *g=grid();
    for(int i=0;i<THUMBS;i++){
        Thumb *t=&thumbs[i];
        if(it->logo&&t->url==it->logo&&t->w==g->pic_w&&t->h==g->pic_h){t->used=thumb_clock;return t;}
    }
    return 0;
}
extern void *malloc(L);
// Returns 1 when a picture has arrived.
static int load_pictures(void){
    static Thumb *wish[THUMBS];
    int done=pictures_finished(),news=done!=shown_done,n=0,each=per_page();
    shown_done=done;
    if(shown_stamp==stamp*3+save.tiles&&shown_page==page)return news;
    shown_stamp=stamp*3+save.tiles;shown_page=page;
    const Grid *g=grid();
    pictures_want(0,0);                              // from here on no thread takes a new one
    thumb_clock++;
    for(int i=page;i<page+2*each&&i<count&&n<THUMBS-LOADERS;i++){
        Item *it=&items[order[i]];
        if(!it->logo||it->nopic)continue;
        Thumb *t=thumb(it);
        if(t&&t->state==BROKEN){it->nopic=1;continue;}
        if(!t){
            for(int k=0;k<THUMBS;k++){
                Thumb *old=&thumbs[k];
                if(old->state!=LOADING&&old->used!=thumb_clock&&(!t||old->used<t->used))t=old;
            }
            if(!t||(!t->px&&!(t->px=malloc(205*292*sizeof(U)))))break;
            *t=(Thumb){it->logo,t->px,g->pic_w,g->pic_h,posters(),0xff161414,thumb_clock,NOTHING};
        }
        wish[n++]=t;
    }
    pictures_want(wish,n);
    return news;
}
static void draw_thumb(U *out,const Thumb *t,int x,int y){
    enum {R=12};
    for(int j=0;j<t->h;j++)for(int i=0;i<t->w;i++){
        int a=i<R?R-i:i>=t->w-R?i-(t->w-R-1):0,c=j<R?R-j:j>=t->h-R?j-(t->h-R-1):0;
        if(a&&c&&a*a+c*c>R*R+R)continue;
        out[offset(x+i,y+j)]=t->px[j*t->w+i];
    }
}

// Saved between sessions: settings, one login, favourites and positions.
static unsigned char known[MAX_MARKS];              // the mark belongs to a loaded entry
static void remember(int login){
    save.language=language;save.theme=theme;save.zoom=zoom;save.skip=skip;save.http=http_ok;
    if(login>0){save.login=1;save.mode=mode;memcpy(save.fields,fields,sizeof fields);}
    if(login<0){save.login=save.marks=save.mode=save.http=http_ok=0;memset(save.fields,0,sizeof save.fields);memset(save.mark,0,sizeof save.mark);}
    if(remote&&total&&save.login){
        // Keep the marks of episodes whose series has not been opened yet.
        static Mark other[MAX_MARKS];
        int others=0;
        for(int i=0;i<save.marks;i++)if(!known[i])other[others++]=save.mark[i];
        save.marks=0;memset(known,0,sizeof known);
        for(int i=0;i<total&&save.marks<MAX_MARKS;i++){
            const Item *it=&items[i];
            if(!it->star&&!it->seen&&!it->when)continue;
            known[save.marks]=1;
            save.mark[save.marks++]=(Mark){.hash=store_hash(it->url),.resume=it->resume,.length=it->length,.when=it->when,
                .season=it->series?it->season:0,.episode=it->series?it->episode:0,.star=it->star,.seen=it->seen};
        }
        for(int i=0;i<others&&save.marks<MAX_MARKS;i++)save.mark[save.marks++]=other[i];
    }
    saved=store_save(&save);
    if(login<0)store_save(&save);                    // the copy must not keep the login either
}
static void apply_marks(void){
    static short slot[8209];
    memset(slot,0,sizeof slot);memset(known,0,sizeof known);
    if(!save.marks)return;
    for(int i=0;i<save.marks;i++){
        U at=save.mark[i].hash%8209;
        while(slot[at])at=(at+1)%8209;
        slot[at]=i+1;
    }
    for(int i=0;i<total;i++){
        L h=store_hash(items[i].url);
        for(U at=h%8209;slot[at];at=(at+1)%8209){
            const Mark *m=&save.mark[slot[at]-1];
            if(m->hash!=h)continue;
            Item *it=&items[i];
            known[slot[at]-1]=1;
            it->star=m->star!=0;it->seen=m->seen!=0;it->resume=m->resume>0?m->resume:0;
            it->length=m->length>0?m->length:0;it->when=m->when>0?m->when:0;
            if(it->series){it->season=m->season;it->episode=m->episode;}
            break;
        }
    }
}
// Returns the first view.
static int restore(void){
    int found=store_load(&save);
    store_log("settings",found);
    language=save.language;theme=save.theme;accent=colors[theme];zoom=save.zoom;skip=save.skip;
    if(!found)return HOME;
    http_ok=save.http!=0;row=4;
    if(!save.login)return FORM;
    mode=save.mode;memcpy(fields,save.fields,sizeof fields);
    return source(address,fields[mode?3:0],mode?0:fields[1],fields[2])?OPEN_LIST:FORM;
}
