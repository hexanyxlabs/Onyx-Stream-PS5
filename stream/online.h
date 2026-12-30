// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define MAX_ITEMS 200000
#define MAX_GROUPS 4000
#define LOAD_STEPS 7
#define URL 2048
// show is the index of the first episode of the same series, parts their number.
// Entries from the Xtream API have api set. There a series is one entry with its
// number in series, and its episodes are added when it is opened.
// kind: 5 series, 6 film, 8 live channel. when orders what was watched last.
typedef struct {
    char title[128];
    int id,star,kind,seen,resume,show,parts,group,api,series,when,length;
    short base,season,episode,nopic;
    const char *url,*logo;
} Item;
enum {OK,INVALID,FAILED,EMPTY,LARGE,UNSUPPORTED,CANCEL,DENIED,TIMEOUT,MORE=-1};
int source(char *,const char *,const char *,const char *);
int plain(const char *);
int fetch(const char *,Item *,int *);
// Loads a playlist, or an Xtream account when base is given. Returns MORE until
// the last step. The playlist address is used when the server has no API.
int load(int step,const char *m3u,const char *base,const char *user,const char *pass,Item *,int *);
int episodes(Item *,int show,int *);
int crowded(Item *,int);
void forget(void);
int cancelled(void);
int groups(void);
const char *group_name(int);
// Length, 0 when halt stopped it, -1 on failure.
int download(const char *,unsigned char *,int,int (*halt)(void));
