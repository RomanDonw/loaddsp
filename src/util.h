/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at https://mozilla.org/MPL/2.0/.
*/

#ifndef UTIL_H
#define UTIL_H

#include "dspmodule.h"

extern DSPLogLevel currloglevel;

void loader_log(DSPLogLevel level, const char *format, ...);
void module_log(DSPLogLevel level, const char *format, ...);
const char *strloglevel(DSPLogLevel level);

#endif