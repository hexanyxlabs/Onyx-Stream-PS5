// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A picture for the library. The loading threads own url, px and state while
// the state is LOADING. cover fills the target, otherwise the logo is centred.
enum {THUMBS=96,LOADERS=4};
enum {NOTHING,WANTED,LOADING,READY,BROKEN};
typedef struct {const char *url;unsigned *px;int w,h,cover;unsigned back,used;volatile int state;} Thumb;
void pictures_want(Thumb **,int);                // replaces the previous list
void pictures_stop(void);                        // returns when no thread is loading
int pictures_finished(void);                     // changes when a picture is done
#ifdef ONYX_SIM
int load_image(const char *url,unsigned *out,int w,int h,int cover,unsigned background);
#endif