/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at https://mozilla.org/MPL/2.0/.
*/

#ifndef DSPMODULE_H
#define DSPMODULE_H

// Current API version: 6.

#if defined(__GNUC__) || defined(__clang__)
    #define DSPMODULE_API __attribute__((visibility("default")))
#else
    #define DSPMODULE_API
#endif

#ifdef __cplusplus
    #if defined(__GNUC__) || defined(__clang__)
        #define DSPMODULE_RESTRICT __restrict__
    #else
        #define DSPMODULE_RESTRICT
    #endif
extern "C"
{
#else
    #define DSPMODULE_RESTRICT restrict
#endif

#include <stddef.h>

enum DSPPortDirection
{
    DSPPortDirection_Input = 0,
    DSPPortDirection_Output = 1
} typedef DSPPortDirection;

enum DSPState
{
    DSPState_Paused = 0,
    DSPState_Streaming = 1
} typedef DSPState;

enum DSPLogLevel
{
    DSPLogLevel_Debug = 0,
    DSPLogLevel_Info = 1,
    DSPLogLevel_Warning = 2,
    DSPLogLevel_Error = 3,
    DSPLogLevel_Fatal = 4
} typedef DSPLogLevel;

typedef void DSPLoaderAPILogFunctionPrototype(DSPLogLevel, const char *format, ...);

enum DSPPortChannelMapping
{
    DSPPortChannelMapping_Unknown = 0,
    DSPPortChannelMapping_Generic = 0,

    DSPPortChannelMapping_Mono = 1,
    DSPPortChannelMapping_FrontLeft = 2,
    DSPPortChannelMapping_FrontRight = 3,
} typedef DSPPortChannelMapping;

struct DSPLoaderAPI
{
    const char *(*getfiltersysname)(void);
    const char *(*getfilterdispname)(void);
    void (*setfilterdispname)(const char *dispname);

    // [addport]: returns NULL on error. 'dispname' can be NULL, and 'userdatasize' can be equal to zero.
    void *(*addport)(const char *sysname, const char *dispname, DSPPortDirection dir, size_t userdatasize, DSPPortChannelMapping mapping);
    void (*removeport)(void *port);
    const char *(*getportsysname)(void *port);
    const char *(*getportdispname)(void *port);
    void (*setportdispname)(void *port, const char *dispname);
    float *(*getportbuffer)(void *port, unsigned long samplescount); // returns NULL if buffer isn't available.

    DSPLoaderAPILogFunctionPrototype *log;
    const char *(*strloglevel)(DSPLogLevel);
} typedef DSPLoaderAPI;

struct DSPModuleCallbacksUserDataPointers
{
    void *process, *cleanup, *statechanged;
} typedef DSPModuleCallbacksUserDataPointers;

struct DSPModuleStartupFunctionOptions
{
    /* === IN === */
    
    int argc;
    char * const *argv;
    DSPLogLevel loglevel; // current minimum logging level.

    /* === OUT === */

    // Required:
    const char *sysname;

    // Optional:
    const char *dispname;
    unsigned long forcerate;
    unsigned long forcequantum;

    DSPModuleCallbacksUserDataPointers userdata;
} typedef DSPModuleStartupFunctionOptions;

struct DSPModuleProcessFunctionOptions
{
    void *userdata;
    unsigned long long position, nsectime;
    unsigned long duration, rate;
} typedef DSPModuleProcessFunctionOptions;

struct DSPModuleCleanupFunctionOptions
{
    void *userdata;
} typedef DSPModuleCleanupFunctionOptions;

struct DSPModuleStateChangedFunctionOptions
{
    void *userdata;
    DSPState prevstate, currstate;
} typedef DSPModuleStateChangedFunctionOptions;

enum DSPModuleReturnCode
{
    DSPModuleReturnCode_Continue = 0,
    DSPModuleReturnCode_Quit = 1, // success quit (indicates that quit raised not by runtime error, e.g. reached EOF of playing file).
    DSPModuleReturnCode_Stop = 2 // error quit (raised by runtime error).
} typedef DSPModuleReturnCode;

typedef DSPModuleReturnCode DSPModuleStartupFunctionPrototype(const DSPLoaderAPI * DSPMODULE_RESTRICT, DSPModuleStartupFunctionOptions * DSPMODULE_RESTRICT);
typedef DSPModuleReturnCode DSPModuleProcessFunctionPrototype(const DSPLoaderAPI * DSPMODULE_RESTRICT, DSPModuleProcessFunctionOptions * DSPMODULE_RESTRICT);
typedef void DSPModuleCleanupFunctionPrototype(const DSPLoaderAPI * DSPMODULE_RESTRICT, DSPModuleCleanupFunctionOptions * DSPMODULE_RESTRICT);
typedef DSPModuleReturnCode DSPModuleStateChangedFunctionPrototype(const DSPLoaderAPI * DSPMODULE_RESTRICT, DSPModuleStateChangedFunctionOptions * DSPMODULE_RESTRICT);

DSPMODULE_API extern const unsigned short dspmodule_requiredAPIversion;
// [dspmodule_startup]: 'dispname' is not required to be set.
DSPMODULE_API DSPModuleStartupFunctionPrototype dspmodule_startup;
DSPMODULE_API DSPModuleProcessFunctionPrototype dspmodule_process;
DSPMODULE_API DSPModuleCleanupFunctionPrototype dspmodule_cleanup;
DSPMODULE_API DSPModuleStateChangedFunctionPrototype dspmodule_statechanged;

static inline float clampf(float in, float min, float max)
{
    if (in > max) return max;
    if (in < min) return min;
    return in;
}

static inline float signf(float in)
{
    if (in > 0) return 1;
    if (in < 0) return -1;
    return 0;
}

static inline float absf(float in) { return in < 0 ? -in : in; }

static inline float adjf(float in, float adj) // adjunctf.
{
    if (!adj) return in;
    if (adj < 0 && absf(in) < absf(adj)) return 0;
    return in + adj * signf(in);
}

static inline float lerpf(float from, float to, float factor)
{ return from + (to - from) * clampf(factor, 0, 1); }

#ifdef __cplusplus
}
#endif

#endif
