/*
  Simple DirectMedia Layer
  Copyright (C) 2026 John Törnblom <john.tornblom@gmail.com>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/
// Adapted from the SDL PS5 tile mapper. Scalar layout for a 1920x1080 diagnostic.
typedef unsigned int U;
typedef unsigned long L;
enum { W=1920, H=1080, BYTES=0x4000000 };
typedef struct { U w,h; const unsigned char *bits; } Label;
#include "art.h"
static U offset(U x,U y){
    U a=x%512,b=y%128;
    return (y/128)*128*W+(x/512)*65536+
       ((a&3)|((b&7)<<2)|((a&4)<<3)|(((a^b)&24)<<3)|
        (((a>>6^b>>5)&1)<<8)|(((a>>5^b>>6)&1)<<9)|
        ((b&8)<<7)|((a&16)<<7)|((b&64)<<6)|((a&448)<<7));
}
static void rect(U *out,U x,U y,U w,U h,U c){
    for(U j=0;j<h;j++) for(U i=0;i<w;i++) out[offset(x+i,y+j)]=c;
}
static void text(U *out,U x,U y,Label s,U c){
    for(U j=0;j<s.h;j++) for(U i=0;i<s.w;i++)
        if(s.bits[j*((s.w+7)/8)+i/8]&(128>>(i%8))) out[offset(x+i,y+j)]=c;
}
typedef struct {int x,y,visible,locked,focus;} Pointer;
static int hit(Pointer p){
    for(int i=0;i<4;i++){
        int dx=p.x-(156+(i%2)*815),dy=p.y-(450+(i/2)*125);
        if(dx>=0&&dx<790&&dy>=0&&dy<108)return i;
    }
    return -1;
}
static int delta(int v){
    int mag=(v<0?-v:v)-22;
    return mag<=0?0:(v<0?-1:1)*(1+mag*mag/350);
}
static int bounded(int v,int size){return v<0?0:v>=size?size-1:v;}
static int move(Pointer *p,U held,U edge,int x,int y){
    int dx=delta(x-128),dy=delta(y-128);
    if(held&0xf0){
        if(p->visible && hit(*p)>=0)p->focus=hit(*p);
        p->visible=0;p->locked=1;
        if(edge&16)p->focus&=1;
        if(edge&64)p->focus|=2;
        if(edge&32)p->focus|=1;
        if(edge&128)p->focus&=2;
        return !!(edge&0xf0);
    }
    if(!dx&&!dy){p->locked=0;return 0;}
    if(p->locked)return 0;
    if(!p->visible){p->x=551+815*(p->focus%2);p->y=504+125*(p->focus/2);}
    p->visible=1;
    p->x=bounded(p->x+dx,W);p->y=bounded(p->y+dy,H);
    return 1;
}
#ifndef ONYX_LOCAL
typedef struct {U state; int x,y,visible; U saved[40][30];} Layer;
static void draw(U *out,U seen,int sound,int connected,Pointer p,Layer *layer){
    int target=p.visible?hit(p):p.focus;
    const U white=0xfffaf7f3, mint=0xffcce256, dim=0xffcab8a9, ink=0xff25140c;
    U state=1+seen+16*(target+1)+128*(sound+1)+512*connected;
    if(layer->state!=state){
        rect(out,0,0,W,H,ink);
        text(out,156,135,brand,mint);
        text(out,150,240,headline,white);
        text(out,156,362,guide,dim);
        const Label names[]={left,up,down,right};
        for(int i=0;i<4;i++){
            int x=156+(i%2)*815,y=450+(i/2)*125;
            rect(out,x,y,790,108,target==i?mint:0xff453124);
            text(out,x+374,y+43,names[i],target==i?ink:white);
            if(seen&(1u<<i))rect(out,x+28,y+43,22,22,target==i?ink:mint);
        }
        text(out,156,735,!connected?noPad:sound<0?failed:sound?played:pending,white);
        rect(out,156,865,1607,2,0xff453124);
        text(out,156,914,exitHint,dim);
    }else if(layer->visible){
        for(int y=0;y<40&&layer->y+y<H;y++)for(int x=0;x<30&&layer->x+x<W;x++)
            out[offset(layer->x+x,layer->y+y)]=layer->saved[y][x];
    }
    layer->state=state;layer->visible=p.visible;layer->x=p.x;layer->y=p.y;
    if(!p.visible)return;
    for(int y=0;y<40&&p.y+y<H;y++)for(int x=0;x<30&&p.x+x<W;x++){
        U pos=offset(p.x+x,p.y+y);
        layer->saved[y][x]=out[pos];
        if(y<32&&x<=y&&x+y<=45)out[pos]=(x<2||y-x<3||x+y>=43||y>=30)?ink:white;
        if(y>=20&&y<39&&x>=y/2&&x<y/2+8)out[pos]=white;
    }
}

#endif
