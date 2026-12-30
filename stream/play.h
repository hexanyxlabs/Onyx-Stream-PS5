// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "online.h"
#define TRACKS 40
typedef struct {int stream,forced;char language[8],name[100];} Track;
// Text, or a picture (R G B A) for a video of width x height.
typedef struct {long from,to;int open,x,y,w,h,width,height;unsigned *px;char text[640];} Caption;
int start(const char *,int audio);
int start_item(const Item *,int audio);
void stop(void);
int pump(void);                                  // 1: new picture, -1: failed, -2: finished
const unsigned *shown_picture(void);             // 1920 x 1080 in the layout of the screen
int position(void);                              // seconds, 0 for live channels
int length_seconds(void);                        // 0 for live channels
int seek(int seconds);
void pause_stream(int);
int buffering(void);
int silent(void);
void left_out(int *shown,int *dropped);
enum {AUDIO_TRACK,TEXT_TRACK};
void prefer(const char *language,int subtitles); // before start
int track_count(int kind);
const Track *track_info(int kind,int);
int track_now(int kind);
void track_select(int kind,int);                 // -1: none
void captions(void (*draw)(const Caption *));