// SPDX-License-Identifier: GPL-3.0-or-later
// Button symbols of the controller, text in any size, and small shapes.
static int big_width(const char *s,int px){
    int x=0;
    while(*s){int k=letter(&s);if(k>=0)x+=big_font[k].width*px/56;}
    return x;
}
// Coverage of a glyph pixel at size px: the average of the source pixels.
static int big_alpha(const BigLetter *g,int i,int j,int px){
    int x0=i*56/px,x1=((i+1)*56+px-1)/px,y0=j*56/px,y1=((j+1)*56+px-1)/px,sum=0,n=0;
    if(x1>64)x1=64;
    if(y1>72)y1=72;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        int v=g->a[(y*64+x)/2];
        sum+=x&1?v>>4:v&15;n++;
    }
    return n?sum*17/n:0;
}
// y is the middle of the line. Ends with dots when the text is too long.
static int big_text(U *dst,int x,int y,const char *s,int px,U color,int end){
    int height=72*px/56,top=y-height/2,dots=big_width("...",px),cut=x+big_width(s,px)>end;
    while(*s){
        int k=letter(&s);
        if(k<0)continue;
        const BigLetter *g=&big_font[k];
        int w=g->width*px/56;
        if(cut&&x+w+dots>end){
            for(int i=0;i<3;i++)rect(dst,x+2+i*dots/3,y+px/4,px/9+1,px/9+1,color);
            return x+dots;
        }
        for(int j=0;j<height;j++)for(int i=0;i<=w&&i<64*px/56;i++){
            int a=big_alpha(g,i,j,px);
            if(a&&x+i<W&&top+j>=0&&top+j<H){U *to=&dst[offset(x+i,top+j)];*to=blend(*to,color,a);}
        }
        x+=w;
    }
    return x;
}
static int magnitude(int v){return v<0?-v:v;}
// Is the point on the line from a to b with the given half width? Units: 1/64.
static int on_line(int x,int y,int ax,int ay,int bx,int by,int r){
    int dx=bx-ax,dy=by-ay,l=dx*dx+dy*dy,t=(x-ax)*dx+(y-ay)*dy;
    if(t<0)t=0;
    if(t>l)t=l;
    int ex=(x-ax)*l-t*dx,ey=(y-ay)*l-t*dy;
    double u=(double)ex/l,v=(double)ey/l;
    return u*u+v*v<=(double)r*r;
}
// Which part of a symbol is at x,y? 0 nothing, 1 the button, 2 the sign on it.
// The button has a radius of 64.
static int symbol(char kind,int x,int y){
    int ax=magnitude(x),ay=magnitude(y),d=x*x+y*y;
    if(kind=='d'||kind=='v'){                             // directional buttons
        int in=(ax<=20&&ay<=60)||(ay<=20&&ax<=60);
        if(!in)return 0;
        int along=kind=='d'?ax:ay,across=kind=='d'?ay:ax;
        return along>=28&&along<=52&&across<=(52-along)*3/4?2:1;
    }
    if(kind=='>')return x>=-30&&x<=40&&ay<=(40-x)*5/7?2:0;
    if(kind=='<')return x<=30&&x>=-40&&ay<=(40+x)*5/7?2:0;
    if(kind=='^')return y>=-34&&y<=30&&ax<=(y+34)*3/4&&(y<=0||ax<=16)?2:0;   // capital letters
    if(kind=='_')return y>=-20&&y<=26&&ax<=(26-y)*8/7?2:0;   // opens a list
    if(kind=='|')return ax>=12&&ax<=34&&ay<=46?2:0;
    if(kind=='.')return d<=64*64?2:0;
    if(d>64*64)return 0;
    if(kind=='o')return d>=25*25&&d<=37*37?2:1;
    if(kind=='s')return (ax>ay?ax:ay)<=33&&(ax>ay?ax:ay)>=22?2:1;
    if(kind=='x')return ax<=32&&ay<=32&&magnitude(ax-ay)<=8?2:1;
    if(kind=='t')return on_line(x,y,0,-36,33,21,6)||on_line(x,y,33,21,-33,21,6)||on_line(x,y,-33,21,0,-36,6)?2:1;
    if(kind=='j')return d>=50*50&&d<=57*57?2:1;
    return 1;
}
static void icon(U *dst,int cx,int cy,int r,char kind,U color){
    U sign=kind=='x'?0xfff2b98a:kind=='o'?0xff6f6cff:kind=='t'?0xff9fe05a:kind=='s'?0xffd790f0:color;
    for(int j=-r-1;j<=r+1;j++)for(int i=-r-1;i<=r+1;i++){
        int part[3]={0};
        for(int k=0;k<16;k++)part[symbol(kind,(8*i+2*(k%4)-3)*8/r,(8*j+2*(k/4)-3)*8/r)]++;
        if(part[0]==16||cx+i<0||cx+i>=W||cy+j<0||cy+j>=H)continue;
        U *to=&dst[offset(cx+i,cy+j)],c=*to;
        if(part[1]+part[2]&&part[1])c=blend(c,kind=='d'||kind=='v'?0xff6a6060:0xff3b3434,255*(part[1]+part[2])/16);
        if(part[2])c=blend(c,sign,255*part[2]/(part[1]?part[1]+part[2]:16));
        *to=c;
    }
}
// Filled box with round corners. t is the opacity.
static void pill(U *dst,Box b,int r,U color,int t){
    for(int y=0;y<b.h;y++)for(int x=0;x<b.w;x++){
        int a=x<r?r-x:x>=b.w-r?x-(b.w-r-1):0,c=y<r?r-y:y>=b.h-r?y-(b.h-r-1):0;
        if(a&&c&&a*a+c*c>r*r+r)continue;
        if(b.x+x<0||b.x+x>=W||b.y+y<0||b.y+y>=H)continue;
        U *to=&dst[offset(b.x+x,b.y+y)];
        *to=t==255?color:blend(*to,color,t);
    }
}
// Symbols and one word: "x" cross, "o" circle, "t" triangle, "s" square, 1 L1,
// 2 L2, 3 R1, 4 R2, 5 R3, "p" options, "d" and "v" directions, "j" left stick.
static int hints_left_out;                                 // for the tests
static int key_hint(U *dst,int x,int y,const char *keys,const char *label,U color,int end){
    int from=x,wide=measure(label,font18)+12;
    for(const char *k=keys;*k;k++)wide+=*k>='1'&&*k<='5'?40:*k=='p'?40:32;
    if(from+wide>end){hints_left_out++;return x;}         // never half a hint
    for(const char *k=keys;*k;k++){
        if((*k>='1'&&*k<='5')||*k=='p'){
            pill(dst,(Box){x,y-12,36,24},7,0xff3b3434,255);
            if(*k=='p')for(int i=0;i<3;i++)rect(dst,x+11,y-6+5*i,14,2,white);
            else{
                const char *name=*k=='1'?"L1":*k=='2'?"L2":*k=='3'?"R1":*k=='4'?"R2":"R3";
                line(dst,x+18-measure(name,font13)/2,y,name,white,x+36,font13);
            }
            x+=40;
        }else{
            icon(dst,x+14,y,14,*k,white);
            if(*k=='j')line(dst,x+14-measure("L",font13)/2,y,"L",white,x+32,font13);
            x+=32;
        }
    }
    return line(dst,x+4,y,label,color,end,font18)+26;
}
