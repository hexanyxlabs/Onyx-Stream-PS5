// SPDX-License-Identifier: GPL-3.0-or-later
// Random bytes from the kernel. libSceRandom exists on the console, but the
// system does not load it for this title: calling it jumped to address zero.
#include "store.h"
extern int sceKernelOpen(const char *,int,int),sceKernelClose(int);
extern long sceKernelRead(int,void*,unsigned long);
extern int sysctl(const int *,unsigned,void *,unsigned long *,const void *,unsigned long);
int random_bytes(void *out,unsigned long size){
    static const int source[]={1,37};                 // CTL_KERN, KERN_ARND
    unsigned char *p=out;unsigned long done=0;
    while(done<size){
        unsigned long n=size-done>64?64:size-done,got=n;
        if(sysctl(source,2,p+done,&got,0,0)||!got||got>n)break;
        done+=got;
    }
    if(done==size)return 1;
    int fd=sceKernelOpen("/dev/urandom",0,0);
    if(fd<0)return 0;
    for(done=0;done<size;){
        long got=sceKernelRead(fd,p+done,size-done);
        if(got<=0)break;
        done+=got;
    }
    sceKernelClose(fd);
    return done==size?2:0;
}
