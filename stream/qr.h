// SPDX-License-Identifier: GPL-3.0-or-later
// QR code, byte mode, error correction level L, versions 1 to 5 (106 bytes).
#pragma once
enum {QR_MAX=37};
static unsigned char qr_cell[QR_MAX][QR_MAX],qr_fixed[QR_MAX][QR_MAX];
static int qr_size;
static int qr_mul(int a,int b){
    int r=0;
    for(int i=7;i>=0;i--){r=(r<<1)^((r>>7)*0x11d);if((b>>i)&1)r^=a;}
    return r;
}
static void qr_set(int x,int y,int dark){
    if(x<0||y<0||x>=qr_size||y>=qr_size)return;
    qr_cell[y][x]=dark!=0;qr_fixed[y][x]=1;
}
static void qr_finder(int cx,int cy){
    for(int dy=-4;dy<=4;dy++)for(int dx=-4;dx<=4;dx++){
        int a=dx<0?-dx:dx,b=dy<0?-dy:dy,d=a>b?a:b;
        qr_set(cx+dx,cy+dy,d!=2&&d!=4);
    }
}
static void qr_format(int mask){
    int data=1<<3|mask,rem=data;
    for(int i=0;i<10;i++)rem=(rem<<1)^((rem>>9)*0x537);
    int bits=(data<<10|rem)^0x5412;
    #define BIT(i) ((bits>>(i))&1)
    for(int i=0;i<6;i++)qr_set(8,i,BIT(i));
    qr_set(8,7,BIT(6));qr_set(8,8,BIT(7));qr_set(7,8,BIT(8));
    for(int i=9;i<15;i++)qr_set(14-i,8,BIT(i));
    for(int i=0;i<8;i++)qr_set(qr_size-1-i,8,BIT(i));
    for(int i=8;i<15;i++)qr_set(8,qr_size-15+i,BIT(i));
    qr_set(8,qr_size-8,1);
    #undef BIT
}
static int qr_flip(int mask,int x,int y){
    switch(mask){
    case 0:return (x+y)%2==0;
    case 1:return y%2==0;
    case 2:return x%3==0;
    case 3:return (x+y)%3==0;
    case 4:return (x/3+y/2)%2==0;
    case 5:return x*y%2+x*y%3==0;
    case 6:return (x*y%2+x*y%3)%2==0;
    default:return ((x+y)%2+x*y%3)%2==0;
    }
}
static void qr_mask(int mask){
    for(int y=0;y<qr_size;y++)for(int x=0;x<qr_size;x++)
        if(!qr_fixed[y][x]&&qr_flip(mask,x,y))qr_cell[y][x]^=1;
}
static int qr_penalty(void){
    int cost=0,dark=0;
    for(int turn=0;turn<2;turn++)for(int i=0;i<qr_size;i++){
        int run=0,old=-1;unsigned history=0;
        for(int j=0;j<qr_size;j++){
            int c=turn?qr_cell[j][i]:qr_cell[i][j];
            run=c==old?run+1:1;old=c;
            if(run==5)cost+=3;else if(run>5)cost++;
            history=(history<<1|c)&0x7ff;
            if(j>=10&&(history==0x5d0||history==0x05d))cost+=40;
        }
    }
    for(int y=0;y<qr_size;y++)for(int x=0;x<qr_size;x++){
        dark+=qr_cell[y][x];
        if(x&&y&&qr_cell[y][x]==qr_cell[y-1][x]&&qr_cell[y][x]==qr_cell[y][x-1]&&qr_cell[y][x]==qr_cell[y-1][x-1])cost+=3;
    }
    int percent=100*dark/(qr_size*qr_size),off=percent>50?percent-50:50-percent;
    return cost+off/5*10;
}
static int qr_make(const char *text){
    static const int words[]={19,34,55,80,108},checks[]={7,10,15,20,26};
    unsigned char data[134]={0},gen[26]={0};
    int n=0,v=0,bit=0;
    while(text[n])n++;
    while(v<5&&n+2>words[v])v++;
    if(v==5||!n)return qr_size=0;
    #define PUT(value,count) for(int i_=(count)-1;i_>=0;i_--,bit++)data[bit/8]|=(((value)>>i_)&1)<<(7-bit%8)
    PUT(4,4);PUT(n,8);
    for(int i=0;i<n;i++)PUT((unsigned char)text[i],8);
    #undef PUT
    for(int i=(bit+7)/8+((bit%8)>4),pad=0xec;i<words[v];i++,pad^=0xec^0x11)data[i]=pad;
    int ec=checks[v],root=1;
    gen[ec-1]=1;
    for(int i=0;i<ec;i++){
        for(int j=0;j<ec;j++){gen[j]=qr_mul(gen[j],root);if(j+1<ec)gen[j]^=gen[j+1];}
        root=qr_mul(root,2);
    }
    unsigned char *check=data+words[v];
    for(int i=0;i<words[v];i++){
        int f=data[i]^check[0];
        for(int j=0;j<ec;j++)check[j]=(j+1<ec?check[j+1]:0)^qr_mul(gen[j],f);
    }
    qr_size=21+4*v;
    for(int y=0;y<QR_MAX;y++)for(int x=0;x<QR_MAX;x++)qr_cell[y][x]=qr_fixed[y][x]=0;
    for(int i=0;i<qr_size;i++){qr_set(6,i,i%2==0);qr_set(i,6,i%2==0);}
    qr_finder(3,3);qr_finder(qr_size-4,3);qr_finder(3,qr_size-4);
    if(v)for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++){
        int a=dx<0?-dx:dx,b=dy<0?-dy:dy;
        qr_set(qr_size-7+dx,qr_size-7+dy,(a>b?a:b)!=1);
    }
    qr_format(0);
    int at=0,total=8*(words[v]+ec);
    for(int right=qr_size-1;right>=1;right-=2){
        if(right==6)right=5;
        for(int k=0;k<qr_size;k++)for(int j=0;j<2;j++){
            int x=right-j,y=((right+1)&2)?k:qr_size-1-k;
            if(!qr_fixed[y][x]&&at<total){qr_cell[y][x]=(data[at/8]>>(7-at%8))&1;at++;}
        }
    }
    int best=0,least=1<<30;
    for(int m=0;m<8;m++){
        qr_mask(m);qr_format(m);
        int cost=qr_penalty();
        if(cost<least){least=cost;best=m;}
        qr_mask(m);
    }
    qr_mask(best);qr_format(best);
    return qr_size;
}
