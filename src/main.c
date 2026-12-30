/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at https://mozilla.org/MPL/2.0/.
*/

#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <limits.h>
#include <getopt.h>
#include <stdbool.h>

#include <pipewire/pipewire.h>
#include <pipewire/filter.h>

#include <spa/pod/builder.h>
#include <spa/param/latency-utils.h>
#include <spa/utils/dict.h>

#include "dspmodule.h"
#include "lapi_generic.h"
#include "lapi_rtsafe.h"
#include "lapi_cleanup.h"
#include "util.h"
#include "version.h"

static struct pw_main_loop *mainloop = NULL;
struct pw_filter *filter = NULL;
static DSPModuleProcessFunctionPrototype *modfunc_process;
static DSPModuleStateChangedFunctionPrototype *modfunc_chstate;

static void procdsp(void *userdata, struct spa_io_position *position);
static void chstatedsp(void *data, enum pw_filter_state old, enum pw_filter_state state, const char *error);

static struct pw_filter_events filterevents =
{
    PW_VERSION_FILTER_EVENTS,
    .process = procdsp,
    .state_changed = chstatedsp
};

static void quitsignal(void *userdata, int signum)
{ putchar('\n'); pw_main_loop_quit(mainloop); }

static int exitcode = -1;
static bool logstate = true;
static DSPModuleCallbacksUserDataPointers userdataptrs;

int main(int argc, char *argv[])
{
    {
        static const struct option longopts[] =
        {
            { .name = "help", .has_arg = no_argument, .val = 256, .flag = NULL },
            { .name = "version", .has_arg = no_argument, .val = 257, .flag = NULL },
            {0}
        };

        int p;
        while ((p = getopt_long(argc, argv, "-ql:", longopts, NULL)) != -1)
        {
            switch (p)
            {
                case 1:
                    optind--;
                    goto parseoptsend;

                case 'q':
                    logstate = false;
                    break;

                case 'l':
                    switch (*optarg)
                    {
                        case 'd':
                            currloglevel = DSPLogLevel_Debug;
                            break;

                        case 'i':
                            currloglevel = DSPLogLevel_Info;
                            break;

                        case 'w':
                            currloglevel = DSPLogLevel_Warning;
                            break;

                        case 'e':
                            currloglevel = DSPLogLevel_Error;
                            break;

                        case 'f':
                            currloglevel = DSPLogLevel_Fatal;
                            break;

                        default:
                            puts("Invalid min log level enumeration value. Allowed: 'i' (info), 'w' (warning), 'e' (error), 'f' (fatal).");
                            return 1;
                    }
                    break;

                case 256:
                    printf("Usage: %s [LOADER OPTIONS]... MODULE [MODULE ADDITIONAL ARGUMENTS]...\n\nLoader options: \n"
                        "  -q\n\tdisable some notifications, like message when module state in graph was changed\n\n"
                        "  -l [MINIMAL LOG LEVEL]\n\tset minimal logging level. allowed values:\n"
                        "\t\td - debug\n\t\ti - info\n\t\tw - warning\n\t\te - error\n\t\tf - fatal\n\n"
                        "  --help\n\tdisplay this help and exit\n",
                        argv[0]);
                    return 0;

                case 257:
                    puts("Supported API version: " LAPI_SUPPORTED_VERSIONS_SHORT_STRING ".");
                    return 0;
            }
        }
    }
    parseoptsend:

    if (optind >= argc)
    {
        puts("Missed module path.\nUse --help option to get an additional information.");
        return -1;
    }

    // ===============================================================

    void *module =
    #ifdef LOADDSP_USEGLIBCDLMOPEN
        dlmopen(LM_ID_NEWLM, argv[optind], RTLD_LAZY);
    #else
        dlopen(argv[optind], RTLD_LAZY);
        #pragma message "Attention: not recommended to use pure 'dlopen' function because it doesn't creates new separated 'symbol" \
            "space' for loadable library. This can cause merging static variables in functions that used both in module and loader" \
            ", for example, standard POSIX 'getopt' or 'getopt_long'. Beware with use this standard function, it can cause undefined" \
            "behaviour or segmentation faults."
    #endif
    if (!module) { printf("Unable to open specified module: %s.\n", dlerror()); return -1; }

    {
        const unsigned short *modreqver = dlsym(module, "dspmodule_requiredAPIversion");
        if (!modreqver)
        {
            printf("Unable to resolve required symbol \"dspmodule_requiredAPIversion\": %s.\n"
                "Maybe specified binary is not an compatible DSP module?\n", dlerror());
            goto errorquit_afteropenmodule;
        }

        if (!(LAPI_VERSION_MATCH(*modreqver)))
        {
            printf("Incompatible module version: supported " LAPI_SUPPORTED_VERSIONS_LONG_STRING ", current %hu.\n", *modreqver);
            goto errorquit_afteropenmodule;
        }
    }

    DSPModuleStartupFunctionPrototype *modfunc_startup = dlsym(module, "dspmodule_startup");
    if (!modfunc_startup)
    { printf("Unable to resolve required symbol \"dspmodule_startup\": %s.\n", dlerror()); goto errorquit_afteropenmodule; }

    modfunc_process = dlsym(module, "dspmodule_process");
    if (!modfunc_process)
    { printf("Unable to resolve required symbol \"dspmodule_process\": %s.\n", dlerror()); goto errorquit_afteropenmodule; }

    DSPModuleCleanupFunctionPrototype *modfunc_cleanup = dlsym(module, "dspmodule_cleanup");
    modfunc_chstate = dlsym(module, "dspmodule_statechanged");

    // ===============================================================

    pw_init(NULL, NULL);

    if (!(mainloop = pw_main_loop_new(NULL))) goto errorquit_oncreatemainloop;
    struct pw_loop *loop = pw_main_loop_get_loop(mainloop);

    if (!(pw_loop_add_signal(loop, SIGINT, quitsignal, NULL) && pw_loop_add_signal(loop, SIGTERM, quitsignal, NULL))) goto errorquit_aftercreatemainloop;

    {
        struct pw_properties *props = pw_properties_new(
                PW_KEY_MEDIA_CLASS, "Audio/Duplex",
                PW_KEY_MEDIA_TYPE, "Audio",
                PW_KEY_MEDIA_CATEGORY, "Duplex",
                PW_KEY_MEDIA_ROLE, "DSP",
            NULL);
        if (!props) goto errorquit_aftercreatemainloop;

        if (!(filter = pw_filter_new_simple(loop, NULL, props, &filterevents, NULL)))
        { pw_properties_free(props); goto errorquit_aftercreatemainloop; }
    }

    // ===============================================================

    {
        DSPModuleStartupFunctionOptions opts =
        {
            .argc = argc - optind,
            .argv = argv + optind,
            .loglevel = currloglevel
        };
        DSPModuleReturnCode ret = modfunc_startup(&lapi_generic, &opts);
        if (ret != DSPModuleReturnCode_Continue)
        {
            exitcode = ret == DSPModuleReturnCode_Quit ? 0 : 1;
            goto errorquit_aftercreatefilter;
        }
        userdataptrs = opts.userdata;

        char forceratestr[11];
        if (snprintf(forceratestr, sizeof(forceratestr), "%lu", opts.forcerate) < 0)
        {
            loader_log(DSPLogLevel_Fatal, "failed formatting string (force rate PipeWire option value) through snprintf");
            goto errorquit_aftermodulestartup;
        }

        char forcequantumstr[11];
        if (snprintf(forcequantumstr, sizeof(forcequantumstr), "%lu", opts.forcequantum) < 0)
        {
            loader_log(DSPLogLevel_Fatal, "failed formatting string (force quantum PipeWire option value) through snprintf");
            goto errorquit_aftermodulestartup;
        }

        struct spa_dict_item dictitems[] =
        {
            SPA_DICT_ITEM_INIT(PW_KEY_NODE_NAME, opts.sysname),
            SPA_DICT_ITEM_INIT(PW_KEY_NODE_DESCRIPTION, opts.dispname ? opts.dispname : opts.sysname),
            SPA_DICT_ITEM_INIT(PW_KEY_NODE_FORCE_RATE, forceratestr),
            SPA_DICT_ITEM_INIT(PW_KEY_NODE_FORCE_QUANTUM, forcequantumstr)
        };
        struct spa_dict propsdict = SPA_DICT_INIT(dictitems, sizeof(dictitems) / sizeof(*dictitems));
        pw_filter_update_properties(filter, NULL, &propsdict);
    }

    // ===============================================================

    if (pw_filter_connect(filter, 0, NULL, 0))
    { loader_log(DSPLogLevel_Fatal, "failed connecting filter to graph"); goto errorquit_aftermodulestartup; }

    exitcode = 0;
    pw_main_loop_run(mainloop);

    errorquit_aftermodulestartup:
        if (modfunc_cleanup)
        {
            DSPModuleCleanupFunctionOptions opts =
            {
                .userdata = userdataptrs.cleanup
            };
            modfunc_cleanup(&lapi_cleanup, &opts);
        }
    errorquit_aftercreatefilter:
        pw_filter_destroy(filter);
    errorquit_aftercreatemainloop:
        pw_main_loop_destroy(mainloop);
    errorquit_oncreatemainloop:
        pw_deinit();
    errorquit_afteropenmodule:
        dlclose(module);
    return exitcode;
}

static void procdsp(void *userdata, struct spa_io_position *position)
{
    if (!position->clock.duration)
    {
        loader_log(DSPLogLevel_Error, "got idle (zero quantum size) cycle, fully skipping...");
        return;
    }

    uint32_t duration;
    if (position->clock.duration > UINT32_MAX)
    {
        duration = UINT32_MAX;
        loader_log(DSPLogLevel_Warning, "too big size of current cycle (position: %llu, duration: %llu, max duration: 2 ^ 32 - 1)."
            " processing only 2 ^ 32 - 1 samples.\n", position->clock.position, position->clock.duration);
    }
    else duration = position->clock.duration;

    DSPModuleProcessFunctionOptions opts =
    {
        .position = position->clock.position,
        .duration = duration,
        .rate = position->clock.rate.denom,
        .nsectime = position->clock.nsec,
        .userdata = userdataptrs.process
    };

    DSPModuleReturnCode ret = modfunc_process(&lapi_rtsafe, &opts);
    if (ret != DSPModuleReturnCode_Continue)
    {
        exitcode = ret == DSPModuleReturnCode_Quit ? 0 : 1;
        pw_main_loop_quit(mainloop);
    }
}

static void chstatedsp(void *data, enum pw_filter_state old, enum pw_filter_state state, const char *error)
{
    if (logstate)
    {
        const char *statestr;
        switch (state)
        {
            case PW_FILTER_STATE_ERROR:
                statestr = "error";
                break;

            case PW_FILTER_STATE_UNCONNECTED:
                statestr = "unconnected";
                break;

            case PW_FILTER_STATE_CONNECTING:
                statestr = "connecting";
                break;

            case PW_FILTER_STATE_PAUSED:
                statestr = "paused";
                break;
            
            case PW_FILTER_STATE_STREAMING:
                statestr = "streaming";
                break;
            
            default:
                statestr = "(unknown)";
        }
        loader_log(DSPLogLevel_Info, "state changed to '%s'", statestr);
    }

    if (modfunc_chstate &&
        (old == PW_FILTER_STATE_PAUSED || old == PW_FILTER_STATE_STREAMING) &&
        (state == PW_FILTER_STATE_PAUSED || state == PW_FILTER_STATE_STREAMING))
    {
        DSPModuleStateChangedFunctionOptions opts =
        {
            .userdata = userdataptrs.statechanged,
            .prevstate = old == PW_FILTER_STATE_STREAMING ? DSPState_Streaming : DSPState_Paused,
            .currstate = state == PW_FILTER_STATE_STREAMING ? DSPState_Streaming : DSPState_Paused
        };
        DSPModuleReturnCode ret = modfunc_chstate(&lapi_generic, &opts);
        if (ret != DSPModuleReturnCode_Continue)
        {
            exitcode = ret == DSPModuleReturnCode_Quit ? 0 : 1;
            pw_main_loop_quit(mainloop);
        }
    }
}
