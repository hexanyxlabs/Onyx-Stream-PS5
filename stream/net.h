// SPDX-License-Identifier: GPL-3.0-or-later
// Shared by the files that open network streams with FFmpeg.
#pragma once
#include "online.h"
#include <libavformat/avformat.h>
int valid(const char *url);
void opts(AVDictionary **,const char *url,int slow);
int code(int err,int stopped);                   // FFmpeg error to one of ours
