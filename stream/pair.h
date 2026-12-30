// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "online.h"
const char *pair_open(void);                    // address for the QR code, or NULL
int pair_poll(char fields[5][URL],int *mode);   // 1 when a login arrived
void pair_close(void);
// Name, server, user, password, playlist address, send, sent.
const char *pair_label(int);
