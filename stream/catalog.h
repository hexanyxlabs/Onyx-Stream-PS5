// SPDX-License-Identifier: GPL-3.0-or-later
// The entries of an M3U playlist or an Xtream account. Answers can have hundreds
// of megabytes, so they are read as a stream. Only titles, addresses and
// category names are kept. Part of online.c.
enum {CHUNK=4*1024*1024,CHUNKS=24,EPISODES=4000};
static char *chunk[CHUNKS];
static int chunk_at,chunk_used,full,cut,stop_reading;
static const char *names[MAX_GROUPS];
static int name_count,name_slot[2*MAX_GROUPS+1],show_slot[262144];
_Static_assert(MAX_ITEMS<262144,"show_slot is too small");
static struct {unsigned key;int group;} category[16411];
static int categories;
static struct {char host[URL],user[URL],pass[URL];int total,chunk_at,chunk_used;} account;
static Item *list;
static int *list_total,list_limit;

static char *keep(const char *s){
    int n=strlen(s)+1;
    if(chunk[chunk_at]&&chunk_used+n>CHUNK){
        if(chunk_at+1==CHUNKS){full=1;return NULL;}
        chunk_at++;chunk_used=0;
    }
    if(!chunk[chunk_at]&&!(chunk[chunk_at]=av_malloc(CHUNK))){full=1;return NULL;}
    char *out=chunk[chunk_at]+chunk_used;
    memcpy(out,s,n);chunk_used+=n;
    return out;
}
static void wipe(void *data,unsigned long size){
    volatile char *p=data;
    while(size--)*p++=0;
}
void forget(void){
    for(int i=0;i<CHUNKS;i++)if(chunk[i]){wipe(chunk[i],CHUNK);av_freep(&chunk[i]);}
    wipe(&account,sizeof account);
    memset(name_slot,0,sizeof name_slot);memset(category,0,sizeof category);
    chunk_at=chunk_used=full=cut=name_count=categories=0;
}
int groups(void){return name_count;}
const char *group_name(int i){return i>=0&&i<name_count?names[i]:"";}
static unsigned mix(unsigned h,const char *s,int n){
    for(int i=0;i<n&&s[i];i++)h=(h^(unsigned char)s[i])*16777619u;
    return h;
}
static int group_of(const char *name){
    if(!*name)return -1;
    const unsigned size=sizeof name_slot/sizeof name_slot[0];
    for(unsigned at=mix(2166136261u,name,URL)%size;;at=(at+1)%size){
        int k=name_slot[at]-1;
        if(k<0){
            const char *copy;
            if(name_count==MAX_GROUPS||!(copy=keep(name)))return -1;
            names[name_count]=copy;name_slot[at]=++name_count;return name_count-1;
        }
        if(!strcmp(names[k],name))return k;
    }
}
static int digit(int c){return c>='0'&&c<='9';}
// "S01 E02" or "S1E2" at s: returns the length, otherwise 0.
static int numbering(const char *s,int *season,int *number){
    if((*s!='S'&&*s!='s')||!digit(s[1]))return 0;
    int k=1,a=0,b=0;
    while(digit(s[k])&&k<4)a=a*10+s[k++]-'0';
    while(s[k]==' '||s[k]=='.'||s[k]=='-')k++;
    if((s[k]!='E'&&s[k]!='e')||!digit(s[k+1]))return 0;
    k++;
    for(int n=0;digit(s[k])&&n<4;n++)b=b*10+s[k++]-'0';
    *season=a;*number=b;
    return k;
}
// "Name S01 E02" or "Name - S1E2 - Title": keep where the name ends.
static void episode(Item *it){
    const char *t=it->title;
    for(int i=1;t[i];i++){
        int season,number;
        if(!strchr(" -.([_|",t[i-1])||!numbering(t+i,&season,&number))continue;
        while(i>0&&strchr(" -.([_|",t[i-1]))i--;
        if(!i)return;
        it->base=i;it->season=season;it->episode=number;
        return;
    }
}
static void link_shows(Item *items,int total){
    const unsigned size=sizeof show_slot/sizeof show_slot[0];
    memset(show_slot,0,sizeof show_slot);
    for(int i=0;i<total;i++){
        Item *it=&items[i];
        it->show=i;it->parts=1;
        if(it->kind!=5||!it->base)continue;
        unsigned at=(mix(2166136261u,it->title,it->base)^(unsigned)it->group*2654435761u)%size;
        for(;;at=(at+1)%size){
            int k=show_slot[at]-1;
            if(k<0){show_slot[at]=i+1;break;}
            if(items[k].base==it->base&&items[k].group==it->group&&!strncmp(items[k].title,it->title,it->base)){
                it->show=k;items[k].parts++;break;
            }
        }
    }
}
// Appends an entry. NULL when the list or the memory is full.
static Item *entry(const char *name,const char *url){
    const char *copy;
    if(*list_total>=list_limit||!(copy=keep(url))){cut=stop_reading=1;return NULL;}
    int id=(*list_total)++;
    Item *it=&list[id];
    memset(it,0,sizeof *it);it->group=-1;it->show=it->id=id;it->parts=1;it->url=copy;
    int i=0;
    while(*name&&i<126){
        unsigned c=(unsigned char)*name++;
        if(c>=32&&c!=127)it->title[i++]=c;
    }
    // Do not end within a character.
    if(*name&&(*name&0xc0)==0x80){while(i&&(it->title[i-1]&0xc0)==0x80)i--;if(i)i--;}
    it->title[i]=0;
    if(!i)snprintf(it->title,sizeof(it->title),"Stream %d",id+1);
    return it;
}
static void begin(Item *items,int *total,int limit){
    list=items;list_total=total;list_limit=limit;stop_reading=0;
}
static int get(const char *url,void (*feed)(const char *,int)){
    static unsigned char block[65536];
    AVIOInterruptCB cb={interrupt,NULL};
    AVIOContext *io=NULL;AVDictionary *d=NULL;
    unsigned long begun=sceKernelGetProcessTime();long size=0;
    opts(&d,url,1);reset(400);
    int rc=avio_open2(&io,url,AVIO_FLAG_READ,&cb,&d),status=OK;
    av_dict_free(&d);
    if(rc<0)status=code(rc,aborted);
    else{
        while(!stop_reading){
            int len=avio_read_partial(io,block,sizeof block);
            if(len==AVERROR_EOF||!len)break;
            if(len<0){status=code(len,aborted);break;}
            feed((const char*)block,len);size+=len;
        }
        avio_closep(&io);
    }
    wipe(block,sizeof block);
    store_log("kilobytes",(int)(size/1024));
    store_log("milliseconds",(int)((sceKernelGetProcessTime()-begun)/1000));
    return status;
}

// M3U playlists, line by line.
static struct {char line[65536],title[512],logo[URL],group[512];int n,skip,hls;} m3u;
// Value of name="..." in an #EXTINF line.
static void attribute(char *out,int size,const char *line,const char *name){
    size_t n=strlen(name);
    *out=0;
    for(const char *s=line;(s=strstr(s,name));s+=n)
        if(s>line&&s[n]=='='&&s[n+1]=='"'&&(s[-1]==' '||s[-1]=='"')){
            const char *v=s+n+2;int len=0;
            while(v[len]&&v[len]!='"')len++;
            if(len<size){memcpy(out,v,len);out[len]=0;}
            return;
        }
}
static void m3u_line(char *line){
    while(*line==' '||*line=='\t')line++;
    size_t n=strlen(line);
    while(n&&(line[n-1]==' '||line[n-1]=='\t'))line[--n]=0;
    if(!strncmp(line,"#EXT-X-TARGETDURATION:",22)||!strncmp(line,"#EXT-X-STREAM-INF:",18)){
        m3u.hls=stop_reading=1;return;
    }
    if(!strncmp(line,"#EXTINF:",8)){
        int quote=0;
        m3u.title[0]=0;
        attribute(m3u.logo,sizeof m3u.logo,line,"tvg-logo");
        attribute(m3u.group,sizeof m3u.group,line,"group-title");
        for(char *p=line;*p;p++){
            if(*p=='"')quote=!quote;
            if(*p==','&&!quote){snprintf(m3u.title,sizeof m3u.title,"%s",p+1);break;}
        }
    }else if(*line&&*line!='#'){
        Item *it;
        // Radio stations are not part of the app.
        int radio=strstr(line,"/radio/")||strstr(line,".mp3")||strstr(line,".aac");
        if(!radio&&valid(line)&&(it=entry(m3u.title,line))){
            it->kind=strstr(line,"/series/")?5:
               strstr(line,"/movie/")||strstr(line,".mkv")||strstr(line,".mp4")?6:8;
            it->group=group_of(m3u.group);
            if(valid(m3u.logo))it->logo=keep(m3u.logo);
            if(it->kind==5)episode(it);
        }
        m3u.title[0]=m3u.logo[0]=m3u.group[0]=0;
    }
}
static void m3u_feed(const char *s,int n){
    for(;n--&&!stop_reading;s++){
        if(*s!='\n'&&*s!='\r'){
            if(m3u.n<(int)sizeof m3u.line-1)m3u.line[m3u.n++]=*s;else m3u.skip=1;
            continue;
        }
        m3u.line[m3u.n]=0;
        if(m3u.n&&!m3u.skip)m3u_line(m3u.line);
        m3u.n=m3u.skip=0;
    }
}
int fetch(const char *url,Item *items,int *total){
    if(!valid(url))return INVALID;
    forget();*total=0;memset(&m3u,0,sizeof m3u);
    begin(items,total,MAX_ITEMS-EPISODES);
    int status=get(url,m3u_feed);
    if(!status){
        m3u_feed("\n",1);
        if(m3u.hls){
            stop_reading=*total=0;
            Item *it=entry("HLS stream",url);
            if(it)it->kind=8;
        }
        link_shows(items,*total);
        if(!*total)status=full?LARGE:EMPTY;
        if(cut)store_log("list cut",*total);
    }
    wipe(&m3u,sizeof m3u);
    if(status){*total=0;forget();}
    return status;
}

// Xtream answers in JSON. Entries are the objects of the outer list, or of the
// lists in "episodes". Some servers send objects with numbers instead of lists.
enum {ACCOUNT,CATEGORIES,ENTRIES,SEASONS};
enum {J_ID,J_NAME,J_CATEGORY,J_LOGO,J_FORMAT,J_TYPE,J_NUMBER,J_SEASON,J_AUTH,J_STATUS,J_COUNT};
static struct {
    int mode,kind,show,depth,record,want_key,string,escape,hex,code,high,n,word,bad,answered;
    char open[64],key[32],top[32],part[32],inner[32],text[URL],field[J_COUNT][URL];
} json;
static unsigned category_key(int kind,const char *id){return mix(2166136261u^(unsigned)kind*2654435761u,id,64)|1;}
static int category_group(int kind,const char *id,int group){
    const unsigned size=sizeof category/sizeof category[0];
    unsigned key=category_key(kind,id);
    if(!*id)return -1;
    for(unsigned at=key%size;;at=(at+1)%size){
        if(category[at].key==key){if(group>=0)category[at].group=group;return category[at].group;}
        if(!category[at].key){
            if(group<0||categories>=12000)return -1;
            categories++;category[at].key=key;category[at].group=group;
            return group;
        }
    }
}
static int plain_word(const char *s,int max){
    int n=0;
    for(;s[n];n++)if(!digit(s[n])&&!((s[n]|32)>='a'&&(s[n]|32)<='z')&&s[n]!='-'&&s[n]!='_')return 0;
    return n&&n<=max;
}
static void json_entry(void){
    const char *id=json.field[J_ID],*format=json.field[J_FORMAT],*name=json.field[J_NAME];
    char url[6*URL],title[400];
    Item *it;
    json.answered=1;
    if(json.mode==CATEGORIES){category_group(json.kind,json.field[J_CATEGORY],group_of(name));return;}
    if(!plain_word(id,24))return;
    if(json.mode==ENTRIES){
        int kind=json.kind;
        if(kind==8&&strstr(json.field[J_TYPE],"radio"))return;          // not part of the app
        snprintf(url,sizeof url,"%s/%s/%s/%s/%s%s%s",account.host,json.kind==8?"live":kind==6?"movie":"series",
            account.user,account.pass,id,kind==5?"":".",kind==5?"":json.kind==8?"ts":plain_word(format,8)?format:"mp4");
        if(strlen(url)>=URL||!(it=entry(name,url)))return;
        it->kind=kind;it->api=1;it->group=category_group(json.kind,json.field[J_CATEGORY],-1);
        if(kind==5){it->series=atoi(id);it->base=strlen(it->title);}
    }else{
        const Item *show=&list[json.show];
        int season=atoi(*json.field[J_SEASON]?json.field[J_SEASON]:json.part),number=atoi(json.field[J_NUMBER]);
        const char *rest=name;
        for(int i=0;name[i];i++){                    // "Show - S01E02 - Title": only the title
            int a,b,n=numbering(name+i,&a,&b);
            if(n&&(!i||strchr(" -.([_|",name[i-1]))){
                rest=name+i+n;
                if(!*json.field[J_NUMBER])number=b;
                break;
            }
        }
        if(rest==name&&show->base&&!strncmp(name,show->title,show->base))rest+=show->base;
        while(*rest&&strchr(" -.:)]|",*rest))rest++;
        int base=show->base;
        if(base>70){base=70;while(base&&(show->title[base]&0xc0)==0x80)base--;}
        if(season<0||season>999)season=0;
        if(number<0||number>9999)number=0;
        snprintf(title,sizeof title,"%.*s S%02dE%02d %.200s",base,show->title,season,number,rest);
        snprintf(url,sizeof url,"%s/series/%s/%s/%s.%s",account.host,account.user,account.pass,id,plain_word(format,8)?format:"mp4");
        if(strlen(url)>=URL||!(it=entry(title,url)))return;
        it->kind=5;it->api=1;it->group=show->group;it->show=json.show;it->base=base;
        it->season=season;it->episode=number;it->logo=show->logo;
    }
    if(valid(json.field[J_LOGO])){const char *logo=keep(json.field[J_LOGO]);if(logo)it->logo=logo;}
}
static void json_value(void){
    static const struct {const char *key;int field;} known[]={
        {"stream_id",J_ID},{"series_id",J_ID},{"id",J_ID},{"name",J_NAME},{"title",J_NAME},{"category_name",J_NAME},
        {"category_id",J_CATEGORY},{"stream_icon",J_LOGO},{"cover",J_LOGO},{"container_extension",J_FORMAT},
        {"stream_type",J_TYPE},{"episode_num",J_NUMBER},{"season",J_SEASON}};
    json.text[json.n]=0;
    int field=-1;
    if(json.record&&json.depth==json.record){
        for(unsigned i=0;i<sizeof known/sizeof known[0]&&field<0;i++)
            if(!strcmp(json.key,known[i].key))field=known[i].field;
        // An episode has its own id. "title" repeats "name" with the year in lists.
        if(json.mode==SEASONS?!strcmp(json.key,"series_id")||!strcmp(json.key,"stream_id"):!strcmp(json.key,"id"))field=-1;
        if(json.mode!=SEASONS&&!strcmp(json.key,"title")&&*json.field[J_NAME])field=-1;
    }else if(json.record&&json.depth==json.record+1&&json.mode==SEASONS){
        if(!strcmp(json.inner,"info")&&!strcmp(json.key,"movie_image"))field=J_LOGO;
    }else if(json.mode==ACCOUNT&&json.depth==2&&!strcmp(json.top,"user_info")){
        field=!strcmp(json.key,"auth")?J_AUTH:!strcmp(json.key,"status")?J_STATUS:-1;
        if(field==J_AUTH)json.answered=1;
    }
    // A shortened address would be wrong, a shortened title is fine.
    if(field>=0&&!(field==J_LOGO&&json.n==URL-1))memcpy(json.field[field],json.text,json.n+1);
    json.n=0;
}
static void json_char(unsigned c){
    char out[4];int n=0;
    if(c<32)c=' ';
    if(c<0x80)out[n++]=c;
    else if(c<0x800){out[n++]=0xc0|c>>6;out[n++]=0x80|(c&63);}
    else if(c<0x10000){out[n++]=0xe0|c>>12;out[n++]=0x80|(c>>6&63);out[n++]=0x80|(c&63);}
    else{out[n++]=0xf0|c>>18;out[n++]=0x80|(c>>12&63);out[n++]=0x80|(c>>6&63);out[n++]=0x80|(c&63);}
    if(json.n+n<URL){memcpy(json.text+json.n,out,n);json.n+=n;}else json.n=URL-1;
}
static void json_open(char c){
    int parent=json.depth?json.open[json.depth]:0;
    if(json.depth+1>=(int)sizeof json.open){json.bad=1;return;}
    if(!json.depth)json.answered=json.mode!=ACCOUNT;
    json.open[++json.depth]=c;
    if(json.depth==2){memcpy(json.top,json.key,sizeof json.top);json.part[0]=0;}
    if(json.depth==3&&parent=='{')memcpy(json.part,json.key,sizeof json.part);
    if(json.record&&json.depth==json.record+1)memcpy(json.inner,json.key,sizeof json.inner);
    if(c=='{'&&!json.record&&(json.mode==SEASONS?!strcmp(json.top,"episodes")&&(parent=='['||json.depth==4):
       json.mode!=ACCOUNT&&json.depth==2)){
        json.record=json.depth;
        for(int i=0;i<J_COUNT;i++)json.field[i][0]=0;
    }
    json.want_key=c=='{';json.key[0]=0;
}
static void json_feed(const char *s,int n){
    for(;n--&&!stop_reading&&!json.bad;s++){
        unsigned char c=*s;
        if(json.string){
            if(json.hex){
                int v=digit(c)?c-'0':(c|32)>='a'&&(c|32)<='f'?(c|32)-'a'+10:-1;
                if(v<0){json.bad=1;break;}
                json.code=json.code*16+v;
                if(--json.hex)continue;
                if(json.code>=0xd800&&json.code<0xdc00)json.high=json.code;
                else if(json.code>=0xdc00&&json.code<0xe000){
                    if(json.high)json_char(0x10000+((json.high-0xd800)<<10)+json.code-0xdc00);
                    json.high=0;
                }else{json.high=0;json_char(json.code);}
            }else if(json.escape){
                json.escape=0;
                if(c=='u'){json.hex=4;json.code=0;}
                else json_char(c=='n'||c=='t'||c=='r'||c=='b'||c=='f'?' ':c);
            }else if(c=='\\')json.escape=1;
            else if(c=='"'){
                json.string=json.high=0;
                if(json.want_key){
                    json.text[json.n<31?json.n:31]=0;
                    memcpy(json.key,json.text,sizeof json.key);json.n=0;
                }else json_value();
            }else if(json.n<URL-1)json.text[json.n++]=c<32?' ':c;
            continue;
        }
        int end=c==','||c=='}'||c==']';
        if(json.word&&(end||c==' '||c=='\n'||c=='\r'||c=='\t')){
            json.word=0;
            if(json.n==4&&!memcmp(json.text,"null",4))json.n=0;
            json_value();
        }
        if(c==' '||c=='\n'||c=='\r'||c=='\t'||c==0xef||c==0xbb||c==0xbf)continue;
        if(c=='{'||c=='[')json_open(c);
        else if(!json.depth){json.bad=1;break;}       // not JSON, for example an error page
        else if(c=='"'){json.string=1;json.n=0;}
        else if(c==':')json.want_key=0;
        else if(c==',')json.want_key=json.open[json.depth]=='{';
        else if(end){
            if(json.record==json.depth){json_entry();json.record=0;}
            if(!--json.depth)break;
        }else{
            if(!json.word){json.word=1;json.n=0;}
            if(json.n<URL-1)json.text[json.n++]=c;
        }
    }
}
static int ask(int mode,int kind,const char *action,int series){
    char url[6*URL],more[32]="";
    memset(&json,0,sizeof json);json.mode=mode;json.kind=kind;json.show=series;
    if(mode==SEASONS)snprintf(more,sizeof more,"&series_id=%d",list[series].series);
    snprintf(url,sizeof url,"%s/player_api.php?username=%s&password=%s%s%s%s",account.host,account.user,account.pass,
        *action?"&action=":"",action,more);
    if(!valid(url))return INVALID;
    int status=get(url,json_feed);
    wipe(url,sizeof url);
    return status?status:json.answered&&(!json.bad||*list_total)?OK:EMPTY;
}
int load(int step,const char *m3u_url,const char *base,const char *user,const char *pass,Item *items,int *total){
    static const struct {int mode,kind;const char *action;} job[LOAD_STEPS]={
        {ACCOUNT,0,""},{CATEGORIES,8,"get_live_categories"},{CATEGORIES,6,"get_vod_categories"},{CATEGORIES,5,"get_series_categories"},
        {ENTRIES,8,"get_live_streams"},{ENTRIES,6,"get_vod_streams"},{ENTRIES,5,"get_series"}};
    static int problem;
    if(!base)return fetch(m3u_url,items,total);
    if(!step){
        forget();*total=problem=0;
        if(!server(account.host,base)||!add(account.user,user,1)||!add(account.pass,pass,1))return INVALID;
    }
    begin(items,total,MAX_ITEMS-EPISODES);
    store_log("step",step);
    int status=ask(job[step].mode,job[step].kind,job[step].action,0);
    if(status==CANCEL)return status;
    if(!step){
        if(status==TIMEOUT)return status;
        if(status){store_log("no player api",status);return fetch(m3u_url,items,total);}
        const char *state=json.field[J_STATUS];
        store_log("account",json.field[J_AUTH][0]=='1'||json.field[J_AUTH][0]=='t');
        if((json.field[J_AUTH][0]!='1'&&json.field[J_AUTH][0]!='t')||(*state&&(*state|32)!='a'))return DENIED;
        return MORE;
    }
    // One missing list must not hide the others.
    if(status){store_log("step failed",status);if(status!=EMPTY)problem=status;}
    store_log("total",*total);
    if(step+1<LOAD_STEPS)return MORE;
    if(cut)store_log("list cut",*total);
    if(!*total)return full?LARGE:problem?problem:EMPTY;
    account.total=*total;account.chunk_at=chunk_at;account.chunk_used=chunk_used;
    return OK;
}
// Adds the episodes of one series behind all other entries.
int episodes(Item *items,int show,int *total){
    int before=*total;
    begin(items,total,MAX_ITEMS);
    int status=ask(SEASONS,5,"get_series_info",show);
    store_log("episodes",*total-before);
    if(*total==before)return status?status:EMPTY;
    if(status==CANCEL){*total=before;return status;}
    items[show].parts=1+*total-before;
    return OK;
}
// Episodes fill up the list during a long session. Returns the new total, or 0
// when there is still enough space.
int crowded(Item *items,int total){
    if(!account.total||total<=account.total||(total<MAX_ITEMS-EPISODES/2&&!full&&chunk_at<CHUNKS-2))return 0;
    for(int i=0;i<account.total;i++)if(items[i].series)items[i].parts=1;
    chunk_at=account.chunk_at;chunk_used=account.chunk_used;full=cut=0;
    return account.total;
}
#ifdef ONYX_SIM
void sim_json(int mode,const char *s,int n,Item *items,int *total){
    memset(&json,0,sizeof json);json.mode=mode;json.kind=6;
    begin(items,total,MAX_ITEMS);
    json_feed(s,n);
}
#endif
