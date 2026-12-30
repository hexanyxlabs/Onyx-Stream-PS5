// SPDX-License-Identifier: GPL-3.0-or-later
// The allocator of the console build, with four threads and changing sizes. Every
// block keeps a pattern that is checked before it is freed.
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
extern void *heap_malloc(size_t),*heap_calloc(size_t,size_t),*heap_realloc(void*,size_t);
extern int heap_posix_memalign(void**,size_t,size_t);
extern void heap_free(void*);
static int segments,limit=16;
int sceKernelAllocateMainDirectMemory(size_t n,size_t align,int type,long *at){
    assert(n==256UL<<20&&type==11);
    if(segments>=limit)return -1;
    *at=segments++;return 0;
}
int sceKernelMapDirectMemory(void **p,size_t n,int prot,int flags,long at,size_t align){
    *p=mmap(0,n,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);return *p==MAP_FAILED;
}
int sceKernelReleaseDirectMemory(long at,size_t n){return 0;}
// The FreeBSD flags of the allocator.
void *heap_mmap(void *a,size_t n,int prot,int flags,int fd,long off){assert(flags==0x1002);return mmap(a,n,prot,MAP_PRIVATE|MAP_ANONYMOUS,fd,off);}
int heap_munmap(void *a,size_t n){return munmap(a,n);}
static void mark(unsigned char *p,size_t n,unsigned v){for(size_t i=0;i<n;i+=509)p[i]=v+i;p[n-1]=v;}
static void check(const unsigned char *p,size_t n,unsigned v){
    assert(p[n-1]==(unsigned char)v);
    for(size_t i=0;i<n-1;i+=509)assert(p[i]==(unsigned char)(v+i));
}
static void *work(void *arg){
    enum {N=300};
    static __thread struct {unsigned char *p;size_t n;unsigned v;} b[N];
    unsigned long seed=(unsigned long)arg*7919+1;
    for(int k=0;k<60000;k++){
        seed=seed*6364136223846793005UL+1442695040888963407UL;
        int i=(seed>>33)%N,kind=(seed>>20)%100;
        size_t n=1+(kind<70?(seed>>40)%4000:kind<96?(seed>>40)%300000:(seed>>40)%9000000);
        if(b[i].p&&kind%7==0){
            size_t keep=b[i].n<n?b[i].n:n;
            check(b[i].p,b[i].n,b[i].v);
            unsigned char *q=heap_realloc(b[i].p,n);assert(q);
            for(size_t j=0;j+1<keep;j+=509)assert(q[j]==(unsigned char)(b[i].v+j));
            b[i].p=q;
        }else{
            if(b[i].p){check(b[i].p,b[i].n,b[i].v);heap_free(b[i].p);}
            if(kind%5==0){b[i].p=heap_calloc(1,n);for(size_t j=0;j<n;j+=61)assert(!b[i].p[j]);}
            else if(kind%5==1)assert(!heap_posix_memalign((void**)&b[i].p,64<<(kind%6),n)&&!((size_t)b[i].p%(64<<(kind%6))));
            else b[i].p=heap_malloc(n);
            assert(b[i].p&&!((size_t)b[i].p&63));
        }
        b[i].n=n;b[i].v=seed>>50;
        mark(b[i].p,n,b[i].v);
    }
    for(int i=0;i<N;i++)if(b[i].p){check(b[i].p,b[i].n,b[i].v);heap_free(b[i].p);}
    return NULL;
}
int main(void){
    pthread_t t[4];
    // Pictures of films with different sizes, one after the other: nothing may add up.
    static void *f[60];int most=0;
    for(int round=0;round<60;round++){
        size_t n=(round%5+1)*1300000+round*4096;
        for(int i=0;i<60;i++)assert((f[i]=heap_malloc(n)));
        if(segments>most)most=segments;
        for(int i=0;i<60;i++)heap_free(f[(i*37)%60]);
    }
    assert(most<=3);
    for(long i=0;i<4;i++)assert(!pthread_create(&t[i],NULL,work,(void*)i));
    for(int i=0;i<4;i++)pthread_join(t[i],NULL);
    int used=segments;
    limit=0;                                             // direct memory is used up: mmap helps
    void *big=heap_malloc(255UL<<20),*more=heap_malloc(300UL<<20);assert(big&&more);memset(more,1,300UL<<20);heap_free(more);heap_free(big);
    printf("Memory: 240000 requests on four threads are fine, %d segments used.\n",used);
}