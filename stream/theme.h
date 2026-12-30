// SPDX-License-Identifier: GPL-3.0-or-later
typedef struct {int x,y,w,h;} Box;
typedef struct {int off,n,x,y,w,h,count;Box box[48];} Scene;
typedef struct {int width;unsigned char a[1024];} Letter;
typedef struct {int width;unsigned char a[64*72/2];} BigLetter;
#include "layout.h"
static int language,zoom=100,skip=10,theme,tab=4,nav=-1,from_settings;
static U accent=0xff67c8e8;
static const U colors[]={0xff67c8e8,0xffff822b,0xff9fd92b,0xffff6680};
// ui2.bin describes itself: header, scene table, run-length data. Offsets and
// hit boxes always come from the same file as the artwork, so an executable
// from another build cannot draw it shifted.
typedef struct {char magic[8];U scenes,record,data,size;} UiHeader;
static Scene scenes[UI_SCENES];
static int ui_ready;
static long read_all(int fd,void *out,long size){
    long got=0;
    while(got<size){
        long n=sceKernelRead(fd,(unsigned char*)out+got,size-got);
        if(n<=0)break;
        got+=n;
    }
    return got;
}
static int load_ui(void){
    static const char magic[8]="ONYXUI2";
    UiHeader head={0};
    if(ui_ready)return 1;
    int fd=sceKernelOpen("/app0/ui2.bin",0,0);
    if(fd<0)return 0;
    long size=sceKernelLseek(fd,0,2);
    int ok=sceKernelLseek(fd,0,0)==0&&read_all(fd,&head,sizeof head)==sizeof head;
    for(int i=0;i<8;i++)ok=ok&&head.magic[i]==magic[i];
    ok=ok&&head.scenes==UI_SCENES&&head.record==sizeof(Scene)&&head.size==size&&
       head.data==sizeof head+sizeof scenes&&read_all(fd,scenes,sizeof scenes)==sizeof scenes;
    sceKernelClose(fd);
    for(int i=0;ok&&i<UI_SCENES;i++){
        const Scene *s=&scenes[i];
        ok=s->n>0&&s->n<=750000&&s->off>=(long)head.data&&s->off+4L*s->n<=size&&s->count>0&&s->count<=48&&
           s->x>=0&&s->y>=0&&s->w>0&&s->h>0&&s->x+s->w<=W&&s->y+s->h<=H;
    }
    return ui_ready=ok;
}
static int scene_id(int kind){return 1+5*language+kind;}
static const Scene *scene(int kind){return &scenes[scene_id(kind)];}
static U data[750000];
static int loaded=-1;
static int render(U *dst,int id){
    const Scene *s=&scenes[id];
    if(loaded!=id){
        loaded=-1;
        int fd=sceKernelOpen("/app0/ui2.bin",0,0);
        if(fd<0)return 0;
        int ok=sceKernelLseek(fd,s->off,0)==s->off&&read_all(fd,data,4L*s->n)==4L*s->n;
        sceKernelClose(fd);if(!ok)return 0;
        loaded=id;
    }
    int x=0,y=0;
    for(int k=0;k<s->n;k++){
        U c=data[k]|0xff000000;
        int n=(data[k]>>24)+1;
        while(n--){
            if(y>=s->h)return 0;
            dst[offset(s->x+x,s->y+y)]=c;
            if(++x==s->w){x=0;y++;}
        }
    }
    return y==s->h&&!x;
}
static U blend(U a,U b,U t){
    U r=0xff000000;
    for(int k=0;k<24;k+=8)r|=((((a>>k)&255)*(255-t)+((b>>k)&255)*t)/255)<<k;
    return r;
}
// The next character as an index into the fonts, or -1 when it is left out, like
// the many ornaments in the names of channels.
static int letter(const char **s){
    const unsigned char *p=(const unsigned char*)*s;
    U cp=*p++;
    if(cp>=0xc0){
        int n=cp>=0xf0?3:cp>=0xe0?2:1;
        cp&=0x3f>>n;
        while(n&&(*p&0xc0)==0x80){cp=cp<<6|(*p++&63);n--;}
        if(n)cp='?';
    }else if(cp>=0x80)cp='?';
    *s=(const char*)p;
    if(cp>=32&&cp<384)return cp-32;
    if(cp>=1024&&cp<1120)return cp-1024+352;
    if(cp>=0x218&&cp<=0x21b)return (cp<0x21a?cp-0x218+0x15e :cp-0x21a+0x162 )-32;   // Romanian
    if(cp==0x490||cp==0x491)return (cp==0x490?0x413:0x433)-1024+352;
    if((cp>=0x2010&&cp<=0x2015)||cp==0x2212)return '-'-32;
    if((cp>=0x2018&&cp<=0x201b)||cp==0x2032)return '\''-32;
    if((cp>=0x201c&&cp<=0x201f)||cp==0x2033)return '"'-32;
    if(cp==0x2026)return '.'-32;
    if(cp==0x2022)return 0xb7-32;
    if(cp==0x20ac)return 'E'-32;
    if(cp<32||(cp>=0x1d00&&cp<0x1dc0)||(cp>=0x2000&&cp<0x2c00)||(cp>=0xfe00&&cp<0xfe10)||cp==0xfeff||cp>=0x1f000)return -1;
    return '?'-32;
}
static int line(U *dst,int x,int y,const char *s,U color,int end,const Letter *face){
    while(*s){
        int k=letter(&s);
        if(k<0)continue;
        const Letter *g=&face[k];
        if(x+g->width>end||x+g->width>W)break;
        for(int j=0;j<32;j++)for(int i=0;i<g->width;i++){
            int t=g->a[j*g->width+i];
            if(t&&y+j>=16&&y+j<H+16&&x+i>=0){
                U *pixel=dst+offset(x+i,y+j-16);
                *pixel=blend(*pixel,color,t);
            }
        }
        x+=g->width;
    }
    return x;
}
static int measure(const char *s,const Letter *face){
    int x=0;
    while(*s){int k=letter(&s);if(k>=0)x+=face[k].width;}
    return x;
}
// One line that ends with dots when it is too long.
static int fit(U *dst,int x,int y,const char *s,U color,int width,const Letter *face){
    if(measure(s,face)<=width)return line(dst,x,y,s,color,x+width+1,face);
    char part[200];int n=0,room=width-measure("...",face),used=0;
    while(*s&&n<190){
        const char *from=s;int k=letter(&s);
        if(k>=0&&(used+=face[k].width)>room)break;
        while(from<s)part[n++]=*from++;
    }
    while(n&&part[n-1]==' ')n--;
    memcpy(part+n,"...",4);
    return line(dst,x,y,part,color,x+width+1,face);
}
// Breaks a text at spaces. Returns the y of the line after the last one.
static int wrapped(U *dst,int x,int y,const char *s,U color,int width,const Letter *face,int lines,int step){
    while(*s&&lines-->0){
        const char *at=s,*cut=0;int used=0;
        if(!lines||measure(s,face)<=width){fit(dst,x,y,s,color,width,face);return y+step;}
        while(*at){
            if(*at==' '&&at>s)cut=at;
            int k=letter(&at);
            if(k>=0&&(used+=face[k].width)>width)break;
        }
        if(!cut||cut-s>190){fit(dst,x,y,s,color,width,face);return y+step;}
        char part[192];
        memcpy(part,s,cut-s);part[cut-s]=0;
        line(dst,x,y,part,color,x+width+1,face);
        s=cut;while(*s==' ')s++;
        y+=step;
    }
    return y;
}
static int strange(char c){return c==' '||c=='-'||c=='.'||c=='('||c=='['||c=='|'||c=='_';}
// Rounded card with a thin border, like the panels in the artwork.
static void panel(U *dst,Box b,U fill,U border){
    enum {R=14};
    for(int y=0;y<b.h;y++)for(int x=0;x<b.w;x++){
        int a=x<R?R-x:x>=b.w-R?x-(b.w-R-1):0,c=y<R?R-y:y>=b.h-R?y-(b.h-R-1):0;
        int d=a&&c?a*a+c*c:0;
        if(d>R*R+R)continue;
        int edge=d?d>(R-1)*(R-1)+R-1:!x||!y||x==b.w-1||y==b.h-1;
        dst[offset(b.x+x,b.y+y)]=edge?border:fill;
    }
}
// Continue the last artwork row and let it run out into the background.
static void fade(U *dst,int top,int height,U to){
    static U row[W];
    for(int x=0;x<W;x++)row[x]=dst[offset(x,top-1)];
    for(int y=0;y<height&&top+y<H;y++)for(int x=0;x<W;x++)
        dst[offset(x,top+y)]=blend(row[x],to,255*(y+1)/height);
}
static void outline(U *dst,Box b,U color){
    for(int y=-4;y<b.h+4;y++)for(int x=-4;x<b.w+4;x++){
        if(x>=7&&x<b.w-7&&y>=7&&y<b.h-7)continue;
        int a=x<7?7-x:x>=b.w-7?x-(b.w-8):0;
        int c=y<7?7-y:y>=b.h-7?y-(b.h-8):0;
        int d=a*a+c*c;
        if(d>56&&d<=120&&x+b.x>=0&&x+b.x<W&&y+b.y>=0&&y+b.y<H)
            dst[offset(x+b.x,y+b.y)]=color;
    }
}
static Box scaled(Box b){                             // the keyboard, zoom in percent
    int x=960+(b.x-960)*zoom/100,y=1060+(b.y-1060)*zoom/100;
    return (Box){x,y,960+(b.x+b.w-960)*zoom/100-x,1060+(b.y+b.h-1060)*zoom/100-y};
}
static int contains(Box b,Pointer p){return p.x>=b.x&&p.x<b.x+b.w&&p.y>=b.y&&p.y<b.y+b.h;}
static int aim(Pointer *p,Pad *input,U edge,Box b){
    int dx=delta(input->lx-128),dy=delta(input->ly-128);
    if(edge&0xf0){p->visible=0;p->locked=1;}
    if(!dx&&!dy)p->locked=0;
    if((dx||dy)&&!p->locked){
        if(!p->visible){p->x=b.x+b.w/2;p->y=b.y+b.h/2;}
        p->visible=1;
        p->x=bounded(p->x+dx,W);p->y=bounded(p->y+dy,H);
        return 1;
    }
    return 0;
}
static int hover(Pointer p,const Scene *s,int kb){
    for(int i=0;i<s->count;i++)if(contains(kb?scaled(s->box[i]):s->box[i],p))return i;
    return -1;
}
static int neighbor(int key,U edge,const Scene *s){
    const int first[]={0,10,20,29,37,43,46,48};
    int r=0;
    while(first[r+1]<=key)r++;
    if(edge&32)return key==first[r+1]-1?first[r]:key+1;
    if(edge&128)return key==first[r]?first[r+1]-1:key-1;
    if(!(edge&80))return key;
    int next=(r+(edge&16?6:1))%7,dist=10000,idx=key;
    Box a=s->box[key];
    for(int i=first[next];i<first[next+1];i++){
        Box b=s->box[i];
        int d=abs(2*(b.x-a.x)+b.w-a.w);
        if(d<dist){dist=d;idx=i;}
    }
    return idx;
}
