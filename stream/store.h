// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "online.h"
#define MAX_MARKS 4096
typedef struct {unsigned long hash;int resume,length,when;short season,episode;unsigned char star,seen,spare[6];} Mark;
// A file of an older version is read as well: an update must not cost the login.
// New settings take one of the spare fields, where 0 has to mean the default.
typedef struct {
    char magic[8];
    int size,language,theme,zoom,skip,mode,login,http,marks;
    int tiles,text_on,text_size,text_color,text_back,text_place,no_next,hide_adult,clock,spare[15];
    unsigned sum;
    char fields[5][URL];
    Mark mark[MAX_MARKS];
} Save;
int store_load(Save *);              // 1 when a valid file was read, 2 when only the copy was
void store_defaults(Save *);
int store_save(Save *);              // 1 when the file was replaced
unsigned long store_hash(const char *);
void store_log_open(const char *);   // short text log without private data
// 1: from the kernel, 2: from /dev/urandom, 0: no random data.
int random_bytes(void *out,unsigned long size);
void store_log(const char *,int);
void store_log_close(void);
