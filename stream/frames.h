// SPDX-License-Identifier: GPL-3.0-or-later
// CPU rendering can read and blend in ordinary memory. Write each finished
// frame to the scanout buffer in order, without reading scanout memory.
enum { FRAME_WORDS = W * ((H + 127) / 128) * 128 };
static U canvas[FRAME_WORDS] __attribute__((aligned(64)));
static U keyboard_base[FRAME_WORDS] __attribute__((aligned(64)));

static void copy_frame(U *dst,const U *src){
    L words=FRAME_WORDS/2;
    __asm__ volatile("rep movsq" : "+D"(dst), "+S"(src), "+c"(words) :: "memory");
}

static void paint_stream_frame(U *dst){
    static U columns[W], rows[H];
    static U last_width,last_height,w,h,x0,y0;
    if(!film.width||!film.height){
        for(U i=0;i<FRAME_WORDS;i++)dst[i]=0xff000000;
        return;
    }
    if(last_width!=film.width||last_height!=film.height){
        last_width=film.width;last_height=film.height;
        w=W;h=H;
        if(last_width*H>last_height*W)h=W*last_height/last_width;
        else w=H*last_width/last_height;
        if(!w)w=1;
        if(!h)h=1;
        x0=(W-w)/2;y0=(H-h)/2;
        for(U x=0;x<w;x++)columns[x]=x*last_width/w;
        for(U y=0;y<h;y++)rows[y]=(y*last_height/h)*last_width;
    }
    // Clear the bars and previous overlay only where the image does not cover.
    if(x0||y0||w<W||h<H){
        if(y0)rect(dst,0,0,W,y0,0xff000000);
        if(y0+h<H)rect(dst,0,y0+h,W,H-y0-h,0xff000000);
        if(x0)rect(dst,0,y0,x0,h,0xff000000);
        if(x0+w<W)rect(dst,x0+w,y0,W-x0-w,h,0xff000000);
    }
    for(U y=0;y<h;y++){
        const U *src=pixels+rows[y];
        U x=0;
        // An aligned four-pixel group is contiguous in the display tile.
        for(;x<w&&((x+x0)&3);x++)dst[offset(x+x0,y+y0)]=src[columns[x]]|0xff000000;
        for(;x+3<w;x+=4){
            U *group=dst+offset(x+x0,y+y0);
            for(U lane=0;lane<4;lane++)group[lane]=src[columns[x+lane]]|0xff000000;
        }
        for(;x<w;x++)dst[offset(x+x0,y+y0)]=src[columns[x]]|0xff000000;
    }
}
