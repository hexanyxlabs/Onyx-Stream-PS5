// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "store.h"
int mbedtls_hardware_poll(void *data,unsigned char *out,size_t len,size_t *olen){
    *olen=0;
    if(!random_bytes(out,len))return -1;
    *olen=len;
    return 0;
}
char *getenv(const char *name){return 0;}
int inet_aton(const char *s,struct in_addr *a){return inet_pton(AF_INET,s,a)==1;}
char *strdup(const char *s){
    size_t n=strlen(s)+1;
    char *result=malloc(n);
    if(result)memcpy(result,s,n);
    return result;
}
// The console refuses fcntl(F_SETFL) on sockets with EACCES. Its own socket
// option does the same. FFmpeg and the phone page both use this function.
int onyx_unblock(int fd,int on){
    if(!setsockopt(fd,SOL_SOCKET,0x1200,&on,sizeof on))return 0;      // SO_NBIO
    return ioctl(fd,FIONBIO,&on);
}
// The console gives a new thread only a small stack. Decoders need more.
int onyx_thread(pthread_t *thread,const pthread_attr_t *ignored,void *(*run)(void *),void *user){
    pthread_attr_t attr;
    if(pthread_attr_init(&attr))return -1;
    int rc=pthread_attr_setstacksize(&attr,1024*1024);
    if(!rc)rc=pthread_create(thread,&attr,run,user);
    pthread_attr_destroy(&attr);
    return rc;
}
void *__stderrp;
