// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the parts without a screen, built with address and undefined
// behaviour checks: saved data, phone page, QR code, pictures and playlists.
#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "online.h"
#include "pair.h"
#include "picture.h"
#include "store.h"
#include "qr.h"
static unsigned long now=1000000;
static int refuse,interrupted;
unsigned long sceKernelGetProcessTime(void){return now;}
int sceAudioOutOutput(int h,const void *p){(void)h;(void)p;return 0;}
int cancelled(void){return 0;}
int sceKernelUsleep(unsigned n){return usleep(n);}
static int stop_now(void){return interrupted;}
static int go_on(void){return 0;}
const char *pair_label(int i){static const char *const t[]={"Name","Server","User","Pass","List","Send","Sent"};return t[i];}
int sceNetCtlInit(void){return 0;}
int sceNetCtlGetInfo(int code,void *out){assert(code==14);strcpy(out,"127.0.0.1");return 0;}
static int dry;
int sysctl(const int *name,unsigned n,void *out,unsigned long *size,const void *a,unsigned long b){
    assert(name[0]==1&&name[1]==37&&n==2&&!a&&!b&&*size&&*size<=64);
    if(dry)return -1;
    if(*size>40)*size=40;                            // short answers are allowed
    return getentropy(out,*size);
}
static const char *real(const char *path){
    static char name[2][160];static int turn;
    turn=!turn;snprintf(name[turn],160,"checks-save%s",path);
    return name[turn];
}
int sceKernelOpen(const char *path,int flags,int mode){
    if(!strcmp(path,"/dev/urandom"))return dry==2?-1:open(path,O_RDONLY);
    if(refuse&&!strncmp(path,"/data",5))return -1;
    return open(real(path),flags?O_WRONLY|O_CREAT|O_TRUNC:O_RDONLY,mode);
}
int sceKernelClose(int fd){return close(fd);}
int sceKernelMkdir(const char *path,int mode){return mkdir(real(path),mode);}
int sceKernelChmod(const char *path,int mode){return chmod(real(path),mode);}
int sceKernelRename(const char *a,const char *b){return rename(real(a),real(b));}
long sceKernelRead(int fd,void *p,unsigned long n){return read(fd,p,n>1000?1000:n);}
long sceKernelWrite(int fd,const void *p,unsigned long n){return write(fd,p,n>900?900:n);}

static Item items[MAX_ITEMS];
static Save a,b;
static void check_store(void){
    assert(!system("rm -rf checks-save && mkdir -p checks-save/data checks-save/app0"));
    assert(!store_load(&b)&&!b.login&&b.zoom==100&&b.skip==10&&b.tiles==1);
    store_defaults(&a);a.language=8;a.theme=3;a.zoom=150;a.skip=30;a.login=1;a.marks=2;a.tiles=2;a.text_on=1;
    strcpy(a.fields[0],"http://server.example:8080");strcpy(a.fields[1],"bob");strcpy(a.fields[2],"x&y");
    a.mark[0]=(Mark){.hash=store_hash("a"),.resume=61,.length=900,.when=2,.star=1,.seen=1};a.mark[1]=(Mark){.hash=store_hash("b"),.when=1,.season=2,.episode=3,.seen=1};
    assert(store_hash("a")!=store_hash("b"));
    assert(store_save(&a)&&store_load(&b)==1&&!memcmp(&a,&b,sizeof a));
    assert(access("checks-save/data/onyx/onyx.bak",F_OK));
    struct stat info;assert(!stat("checks-save/data/onyx/onyx.dat",&info)&&(info.st_mode&077)==0);
    assert(!chmod("checks-save/data/onyx",0700));               // left by 0.4.0
    store_log_open("0");store_log_close();
    assert(!stat("checks-save/data/onyx",&info)&&(info.st_mode&0777)==0755);
    assert(access("checks-save/data/onyx/onyx.new",F_OK));
    for(long at=0;at<(long)sizeof a;at+=997){                    // any damage is noticed
        int fd=open("checks-save/data/onyx/onyx.dat",O_RDWR);unsigned char c;
        assert(pread(fd,&c,1,at)==1);c^=0x40;assert(pwrite(fd,&c,1,at)==1);
        assert(!store_load(&b)&&!b.login);
        c^=0x40;assert(pwrite(fd,&c,1,at)==1);close(fd);
    }
    assert(store_load(&b));
    // The copy helps when the file is damaged or gone. It is one step older.
    a.theme=1;assert(store_save(&a)&&!access("checks-save/data/onyx/onyx.bak",F_OK));
    assert(!truncate("checks-save/data/onyx/onyx.dat",sizeof a-1)&&store_load(&b)==2&&b.login&&b.theme==3&&!strcmp(b.fields[2],"x&y"));
    assert(!unlink("checks-save/data/onyx/onyx.dat")&&store_load(&b)==2&&b.marks==2);
    assert(store_save(&b)&&store_load(&b)==1);
    // Forgetting the login saves twice, so that the copy does not keep it.
    a.login=a.marks=0;memset(a.fields,0,sizeof a.fields);memset(a.mark,0,sizeof a.mark);
    assert(store_save(&a)&&store_save(&a)&&system("grep -rq \"x&y\" checks-save/data")&&store_load(&b)==1&&!b.login);
    a.language=8;
    refuse=1;                                                   // no access to /data
    assert(!system("mkdir -p checks-save/download0"));
    assert(store_save(&a)&&!access("checks-save/download0/onyx.dat",F_OK)&&store_load(&b)&&b.language==8);
    refuse=0;
    store_log_open("1");store_log("one",-5);store_log_close();
    store_log_open("2");store_log("two",7);store_log_close();
    assert(!system("grep -q 'one -5' checks-save/data/onyx/log-previous.txt && grep -q 'two 7' checks-save/data/onyx/log.txt"));
    puts("Saved data: round trip, damage, fallback folder and log are fine.");
}
// The layout 0.4.0 to 0.4.2 wrote. An update has to keep the login, the
// favourites and the positions of such a file.
static void check_update(void){
    typedef struct {unsigned long hash;int resume;unsigned char star,seen,spare[2];} Mark4;
    static struct {char magic[8];int size,language,theme,zoom,skip,mode,login,http,marks;unsigned sum;char fields[5][URL];Mark4 mark[MAX_MARKS];} old;
    memcpy(old.magic,"ONYXSV1",8);old.size=sizeof old;old.language=1;old.theme=2;old.zoom=2;old.skip=5;old.login=old.http=1;old.marks=3;
    strcpy(old.fields[0],"http://server.example:8080");strcpy(old.fields[1],"bob");strcpy(old.fields[2],"x&y");strcpy(old.fields[4],"Living room");
    for(int i=0;i<3;i++)old.mark[i]=(Mark4){store_hash("film")+i,i*100,i==0,i>0,{0,0}};
    unsigned h=2166136261u;const unsigned char *p=(const unsigned char*)old.fields;
    for(unsigned long i=0;i<sizeof old-((char*)old.fields-(char*)&old);i++)h=(h^p[i])*16777619u;
    for(int i=0;i<9;i++)h=(h^(unsigned)(&old.size)[i])*16777619u;
    old.sum=h;
    for(int damage=0;damage<2;damage++){
        assert(!system("rm -rf checks-save && mkdir -p checks-save/data/onyx checks-save/app0"));
        int fd=open("checks-save/data/onyx/onyx.dat",O_WRONLY|O_CREAT,0600);
        assert(write(fd,&old,sizeof old)==sizeof old);close(fd);
        assert(store_load(&b)==!damage);
        if(damage)break;
        assert(b.login&&b.http&&b.language==1&&b.theme==2&&b.zoom==200&&b.skip==10&&b.marks==3&&b.tiles==1&&!b.text_on);
        assert(!strcmp(b.fields[0],old.fields[0])&&!strcmp(b.fields[1],"bob")&&!strcmp(b.fields[2],"x&y")&&!strcmp(b.fields[4],"Living room"));
        assert(b.mark[0].star&&!b.mark[0].when&&!b.mark[1].star&&b.mark[2].resume==200&&b.mark[2].seen&&b.mark[2].when==3&&b.clock==3&&b.mark[2].hash==old.mark[2].hash);
        assert(store_save(&b)&&store_load(&a)==1&&!memcmp(&a,&b,sizeof a));
        assert(!unlink("checks-save/data/onyx/onyx.dat")&&store_load(&a)==2&&a.login&&a.marks==3);     // the old file is kept as the copy
        old.fields[1][0]^=1;
    }
    // A file from the released program itself, when there is one to test with.
    if(!access("old-save/onyx.dat",R_OK)){
        assert(!system("rm -rf checks-save && mkdir -p checks-save/data/onyx checks-save/app0 && cp old-save/onyx.dat checks-save/data/onyx/"));
        assert(store_load(&b)==1&&b.login&&!strcmp(b.fields[1],"bob")&&!strcmp(b.fields[2],"x&y")&&b.marks==2&&b.mark[0].resume==61&&b.mark[0].star);
        puts("Update: a file written by 0.4.2 is taken over.");
    }
    puts("Update: login, favourites and positions of 0.4 are kept.");
}
static void check_noise(void){
    static unsigned char x[3][3000];
    for(dry=0;dry<3;dry++){
        int got=random_bytes(x[dry],sizeof x[dry]),seen[256]={0},kinds=0;
        assert(got==(dry==2?0:dry+1));
        for(unsigned i=0;i<sizeof x[dry];i++)kinds+=!seen[x[dry][i]]++;
        assert(dry==2||(kinds>240&&x[dry][2999-7]+x[dry][2999-3]+x[dry][2999-1]+x[dry][2999]));
    }
    dry=0;assert(memcmp(x[0],x[1],sizeof x[0]));
    puts("Random data: kernel, fallback and failure are fine.");
}
static void check_qr(void){
    FILE *f=fopen("qr.txt","w");char text[120];
    for(int n=1;n<=106;n++){
        for(int i=0;i<n;i++)text[i]=33+(i*31+n*7)%90;
        text[n]=0;assert(qr_make(text)==qr_size&&qr_size>=21);
        fprintf(f,"%s\n%d ",text,qr_size);
        for(int y=0;y<qr_size;y++)for(int x=0;x<qr_size;x++)fputc('0'+qr_cell[y][x],f);
        fputc('\n',f);
    }
    fclose(f);
    memset(text,'a',107);text[107]=0;assert(!qr_make(text)&&!qr_make(""));
}
static char reply[20000];
static int talk(const char *link,const char *request,char fields[5][URL],int *mode){
    int port=atoi(strrchr(link,':')+1),got=0;
    struct sockaddr_in to={.sin_family=AF_INET,.sin_port=htons(port)};
    to.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int fd=socket(AF_INET,SOCK_STREAM,0);
    assert(!connect(fd,(struct sockaddr*)&to,sizeof to));
    int n=strlen(request),half=n/2;                              // arrives in two pieces
    assert(write(fd,request,half)==half);usleep(2000);
    for(int i=0;i<4;i++)got|=pair_poll(fields,mode);
    assert(write(fd,request+half,n-half)==n-half);usleep(2000);
    for(int i=0;i<4;i++)got|=pair_poll(fields,mode);
    n=0;long k;while(n<(int)sizeof reply-1&&(k=read(fd,reply+n,sizeof reply-1-n))>0)n+=k;
    reply[n]=0;close(fd);
    return got;
}
static void check_pair(void){
    static char fields[5][URL],request[20000];int mode=0;
    const char *link=pair_open();
    if(!link){puts("Phone page: no network on this machine, skipped.");return;}
    assert(link==pair_open()&&strlen(link)<=106);
    const char *code=strrchr(link,'/');assert(strlen(code)==9);
    assert(!talk(link,"GET / HTTP/1.1\r\n\r\n",fields,&mode)&&strstr(reply," 404 "));
    assert(!talk(link,"GET /aaaaaaaa HTTP/1.1\r\n\r\n",fields,&mode)&&strstr(reply," 404 "));
    snprintf(request,sizeof request,"GET %s HTTP/1.1\r\nHost: x\r\n\r\n",code);
    assert(!talk(link,request,fields,&mode)&&strstr(reply," 200 ")&&strstr(reply,"</main>")&&strstr(reply,"name=u"));
    const char *body="m=0&n=Living+room&s=+http%3A%2F%2Fserver.example%3A8080%2F+&u=bob&p=x%26y%25%C3%BC";
    snprintf(request,sizeof request,"POST %s HTTP/1.1\r\ncontent-length: %d\r\n\r\n%s",code,(int)strlen(body),body);
    assert(talk(link,request,fields,&mode)&&strstr(reply,"Sent"));
    assert(!mode&&!strcmp(fields[0],"http://server.example:8080/")&&!strcmp(fields[1],"bob")&&
        !strcmp(fields[2],"x&y%\xc3\xbc")&&!strcmp(fields[4],"Living room"));
    body="m=1&l=https%3A%2F%2Fa.example%2Flist.m3u%3Fa%3D1%26b%3D2";
    snprintf(request,sizeof request,"POST %s HTTP/1.1\r\nContent-Length: %d\r\n\r\n%s",code,(int)strlen(body),body);
    assert(talk(link,request,fields,&mode)&&mode==1&&!strcmp(fields[3],"https://a.example/list.m3u?a=1&b=2")&&!strcmp(fields[1],"bob"));
    // Nothing may change after an incomplete, malformed or oversized request.
    const char *const wrong[]={"m=0&s=http://a&u=&p=x","m=0&s=%zz&u=b&p=x","m=2&l=http://a","l=http://a","m=1&l=%0d%0aabc","","&&&==","m=1&l=%"};
    for(unsigned i=0;i<sizeof wrong/sizeof wrong[0];i++){
        snprintf(request,sizeof request,"POST %s HTTP/1.1\r\nContent-Length: %d\r\n\r\n%s",code,(int)strlen(wrong[i]),wrong[i]);
        assert(!talk(link,request,fields,&mode)&&strstr(reply," 400 "));
    }
    int n=snprintf(request,sizeof request,"POST %s HTTP/1.1\r\nContent-Length: 3010\r\n\r\nm=1&l=http",code);
    memset(request+n,'a',3000);request[n+3000]=0;
    assert(!talk(link,request,fields,&mode)&&strstr(reply," 400 "));
    snprintf(request,sizeof request,"POST %s HTTP/1.1\r\nContent-Length: 99999999\r\n\r\nm=1",code);
    assert(!talk(link,request,fields,&mode)&&strstr(reply," 413 "));
    snprintf(request,sizeof request,"POST %s HTTP/1.1\r\nContent-Length: -5\r\n\r\nm=1",code);
    assert(!talk(link,request,fields,&mode)&&strstr(reply," 413 "));
    assert(!strcmp(fields[1],"bob")&&mode==1);
    char old[80];snprintf(old,sizeof old,"%s",link);
    pair_close();pair_close();now+=4000000;
    link=pair_open();assert(link&&strcmp(old,link));            // a new code each time
    pair_close();
    puts("Phone page: only the current code works, damaged requests are refused.");
}
static int near(unsigned p,int r,int g,int b){
    return p>>24==255&&abs((int)(p&255)-r)<=8&&abs((int)(p>>8&255)-g)<=8&&abs((int)(p>>16&255)-b)<=8;
}
// The same decoder again, fed from memory.
static unsigned char blob[200000];static int blob_size;
static int feed(const char *url,unsigned char *out,int max,int (*halt)(void)){(void)url;(void)max;(void)halt;memcpy(out,blob,blob_size);return blob_size;}
#define load_image load_blob
#define pictures_want blob_want
#define pictures_stop blob_stop
#define pictures_finished blob_finished
#define download feed
#include "picture.c"
#undef download
#undef load_image
static void check_pictures(const char *base){
    // All files show red above blue, 60x80 pixels.
    static const char *const names[]={"rgb.png","rgba.png","palette.png","palette2.png","deep.png","split.png","420.jpg","444.jpg","progressive.jpg","lossy.webp","lossless.webp","alpha.webp"};
    static unsigned out[205*292];char url[URL];
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
        snprintf(url,sizeof url,"%s/pic/%s",base,names[i]);
        memset(out,0,sizeof out);
        if(load_image(url,out,205,292,1,0xff161414)!=1){fprintf(stderr,"%s\n",names[i]);abort();}
        int ok=near(out[205*60+100],200,30,40)&&near(out[205*230+100],20,40,190)&&near(out[0],200,30,40)&&near(out[205*292-1],20,40,190);
        if(!ok){fprintf(stderr,"%s %08x %08x\n",names[i],out[205*60+100],out[205*230+100]);abort();}
    }
    for(int k=0;k<2;k++){                                       // grey, and a logo that keeps its shape
        snprintf(url,sizeof url,"%s/pic/%s",base,k?"gray.jpg":"gray.png");
        assert(load_image(url,out,176,110,0,0xff161414)==1&&near(out[176*55+88],90,90,90));
    }
    snprintf(url,sizeof url,"%s/pic/logo.png",base);
    assert(load_image(url,out,176,110,0,0xff161414)==1);
    assert(near(out[0],0x14,0x14,0x16)&&near(out[176*55+88],250,200,0)&&near(out[176*55+2],0x14,0x14,0x16));
    static const char *const wrong[]={"interlaced.png","text.png","nothing.png"};
    for(int i=0;i<3;i++){
        snprintf(url,sizeof url,"%s/pic/%s",base,wrong[i]);
        assert(load_image(url,out,205,292,1,0)==-1);
    }
    snprintf(url,sizeof url,"%s/pic/rgb.png",base);
    static unsigned char whole[200000];
    interrupted=1;assert(download(url,whole,sizeof whole,stop_now)==0);interrupted=0;
    // Damaged files must never write outside their buffers.
    unsigned seed=1;int good=0,runs=0;
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
        snprintf(url,sizeof url,"%s/pic/%s",base,names[i]);
        int size=download(url,whole,sizeof whole,go_on);assert(size>0);
        for(int n=0;n<700;n++){
            memcpy(blob,whole,size);blob_size=size;
            if(n%7==0)blob_size=12+(seed>>8)%(size-12);
            for(int k=0;k<1+n%5;k++){seed=seed*1103515245+12345;blob[(seed>>8)%blob_size]=seed>>24;}
            seed=seed*1103515245+12345;
            good+=load_blob("",out,205,292,1,0)==1;runs++;
        }
    }
    printf("Pictures: %u formats match, %d damaged files handled (%d still readable).\n",(unsigned)(sizeof names/sizeof names[0]),runs,good);
}
static void check_playlists(const char *base){
    char url[URL];int n=0;
    snprintf(url,sizeof url,"%s/vod",base);
    assert(fetch(url,items,&n)==OK&&n==35);                          // the radio station is left out
    assert(groups()==5&&!strcmp(group_name(0),"News, local")&&!strcmp(group_name(items[1].group),"Films")&&!*group_name(-1)&&!*group_name(5));
    assert(items[0].kind==8&&items[0].logo&&strstr(items[0].logo,"/pic/logo.png"));
    int shows=0,found=0;
    for(int i=0;i<n;i++)if(items[i].kind==5&&items[i].show==i){
        shows++;
        if(!strncmp(items[i].title,"Harbour Lights",14)&&!strcmp(group_name(items[i].group),"Series")){
            found=1;assert(items[i].parts==5&&items[i].base==14&&items[i].season==1&&items[i].episode==2);
            for(int k=0,seen=0;k<n;k++)if(items[k].show==i&&items[k].kind==5&&++seen==5)assert(items[k].season==2&&items[k].episode==2);
        }
        if(!strcmp(items[i].title,"Standalone"))assert(items[i].parts==1&&!items[i].base);
    }
    assert(found&&shows==4);                                    // same name in two categories stays apart
    forget();assert(!groups());
    snprintf(url,sizeof url,"%s/big",base);
    assert(fetch(url,items,&n)==OK&&n==100000&&groups()==500);
    assert(items[99999].group==499&&items[60000].kind==5);
    snprintf(url,sizeof url,"%s/toobig",base);             // the rest is left out
    assert(fetch(url,items,&n)==OK&&n==MAX_ITEMS-4000&&items[n-1].group==(n-1)/200);
    snprintf(url,sizeof url,"%s/empty",base);assert(fetch(url,items,&n)==EMPTY);
    snprintf(url,sizeof url,"%s/denied",base);assert(fetch(url,items,&n)!=OK);
    puts("Playlists: categories, series, 100,000 entries and a larger list are fine.");
}
static int all(const char *base,const char *user,const char *pass,int *n){
    char url[URL];int step=0,status;
    assert(source(url,base,user,pass));
    while((status=load(step,url,base,user,pass,items,n))==MORE)assert(++step<LOAD_STEPS);
    return status;
}
extern void sim_json(int,const char *,int,Item *,int *);
static void check_xtream(const char *base){
    char url[URL],where[URL];int n=0;
    assert(source(url,"server.example:8080/player_api.php","bob","x")&&!strcmp(url,"http://server.example:8080/get.php?username=bob&password=x&type=m3u_plus&output=ts"));
    assert(source(url,"https://a.example/tv//","b","x")&&!strncmp(url,"https://a.example/tv/get.php?",29));
    assert(!source(url,"ftp://a.example","b","x")&&!source(url,"","b","x")&&!source(url,"http://","b","x")&&!source(url,"","",""));
    assert(all(base,"bob","wrong",&n)==DENIED&&all(base,"closed","x&y",&n)==DENIED);
    snprintf(where,sizeof where,"%s/",base);
    assert(all(where,"bob","x&y",&n)==OK&&n==5);
    snprintf(url,sizeof url,"%s/live/bob/x%%26y/7.ts",base);
    assert(!strcmp(items[0].title,"Local HD")&&!strcmp(items[0].url,url)&&items[0].kind==8&&items[0].logo&&!strcmp(group_name(items[0].group),"A,B"));
    for(int i=0;i<n;i++)assert(items[i].kind!=9&&!strstr(items[i].title,"Radio"));
    assert(!strcmp(items[1].title,"Emoji \xf0\x9f\x98\x80 film")&&items[1].kind==6&&!strcmp(group_name(items[1].group),"Films"));
    assert(items[3].series==5&&items[3].kind==5&&items[3].base==14&&items[3].parts==1&&!strcmp(group_name(items[4].group),"Kids \u00fc"));
    assert(episodes(items,3,&n)==OK&&n==8&&items[3].parts==4);
    assert(!strcmp(items[5].title,"Harbour Lights S01E02 Storm")&&items[5].season==1&&items[5].episode==2&&items[5].show==3&&items[5].base==14);
    assert(!strcmp(items[7].title,"Harbour Lights S02E01 ")&&items[7].season==2&&strstr(items[7].logo,"rgb.png")&&strstr(items[7].url,"/series/bob/x%26y/601.mp4"));
    assert(episodes(items,4,&n)==OK&&n==10&&items[9].season==2&&!strcmp(items[9].title,"Other Show S02E01 Second"));
    items[4].series=99;assert(episodes(items,4,&n)==EMPTY&&n==10);
    assert(!crowded(items,n));
    assert(all(base,"partly","x&y",&n)==OK&&n==3);              // films are missing, the rest stays
    assert(all(base,"slow","x&y",&n)==OK&&n==5);                // nine seconds without an answer
    assert(all(base,"old","x&y",&n)==OK&&n==1&&!items[0].api);  // no API, so the playlist is used
    assert(all(base,"many","x&y",&n)==OK&&n==121000&&groups()==900);
    assert(items[6000].kind==6&&strstr(items[6000].url,"/100000.mkv")&&items[96000].series==1&&items[120999].series==25000);
    // Damaged answers, in pieces, must never write outside their buffers.
    static char text[4000],broken[4000];
    int size=snprintf(text,sizeof text,"{\"info\":{\"name\":\"x\"},\"episodes\":{\"1\":[{\"id\":\"5\",\"title\":\"a \\u00fc\\ud83d\\ude00\\\"\",\"info\":{\"movie_image\":\"http:\\/\\/a\\/b\"},\"season\":1},"
        "{\"id\":6,\"x\":[1,[2,{\"y\":null}]],\"container_extension\":\"mkv\"}]},\"list\":[{\"stream_id\":1,\"name\":\"n\"}]}");
    unsigned seed=7;int found=0;
    for(int k=0;k<60000;k++){
        memcpy(broken,text,size);
        for(int i=0;i<k%6;i++){seed=seed*1103515245+12345;broken[(seed>>8)%size]=k%2?"{}[]\",:\\u"[seed>>28&7]:seed>>24;}
        n=1;sim_json(k/6%4,broken,k%6?1+(seed>>9)%size:size,items,&n);
        if(k%24==18)assert(n==3);
        found+=n-1;
        if(k%5000==0)forget();
    }
    static char deep[5000];memset(deep,'[',sizeof deep);n=0;sim_json(2,deep,sizeof deep,items,&n);assert(!n);
    forget();
    printf("Xtream: account, lists, episodes, slow and missing answers, 121,000 entries, 60000 damaged answers (%d entries).\n",found);
}
int main(int argc,char **argv){
    assert(argc==2);setvbuf(stdout,NULL,_IOLBF,0);
    check_store();check_update();check_noise();check_qr();check_pair();check_pictures(argv[1]);check_playlists(argv[1]);check_xtream(argv[1]);
}
