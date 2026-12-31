/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at https://mozilla.org/MPL/2.0/.
*/

#include "dspmodule.h"

#include <getopt.h>
#include <stdio.h>

const unsigned short dspmodule_requiredAPIversion = 6;

DSPModuleReturnCode dspmodule_startup(const DSPLoaderAPI * restrict lapi, DSPModuleStartupFunctionOptions * restrict opts)
{
    for (int p; (p = getopt(opts->argc, opts->argv, "r:q:")) != -1;) switch (p)
    {
        case 'r':
            if (sscanf(optarg, "%lu", &opts->forcerate) < 1)
            { lapi->log(DSPLogLevel_Fatal, "failed parsing option -r"); return DSPModuleReturnCode_Stop; }
            break;

        case 'q':
            if (sscanf(optarg, "%lu", &opts->forcequantum) < 1)
            { lapi->log(DSPLogLevel_Fatal, "failed parsing option -q"); return DSPModuleReturnCode_Stop; }
            break;
    }

    if (!lapi->addport("dummy_in", NULL, DSPPortDirection_Input, 0, DSPPortChannelMapping_Mono))
    { lapi->log(DSPLogLevel_Fatal, "failed adding dummy input port"); return DSPModuleReturnCode_Stop; }
    if (!lapi->addport("dummy_out", NULL, DSPPortDirection_Output, 0, DSPPortChannelMapping_Mono))
    { lapi->log(DSPLogLevel_Fatal, "failed adding dummy output port"); return DSPModuleReturnCode_Stop; }

    if (opts->forcequantum) lapi->log(DSPLogLevel_Info, "quantum length (size): %lu", opts->forcequantum);
    else lapi->log(DSPLogLevel_Info, "quantum length (size): (auto)");
    if (opts->forcerate) lapi->log(DSPLogLevel_Info, "sample rate: %lu", opts->forcerate);
    else lapi->log(DSPLogLevel_Info, "sample rate: (auto)");
    opts->sysname = "testmod1";
    opts->dispname = "test module 1";
    return DSPModuleReturnCode_Continue;
}

DSPModuleReturnCode dspmodule_process(const DSPLoaderAPI * restrict lapi, DSPModuleProcessFunctionOptions * restrict opts)
{ return DSPModuleReturnCode_Continue; }

DSPModuleReturnCode dspmodule_statechanged(const DSPLoaderAPI * restrict lapi, DSPModuleStateChangedFunctionOptions * restrict opts)
{
    lapi->log(DSPLogLevel_Info, "prevstate: %s\ncurrstate: %s",
        opts->prevstate == DSPState_Paused ? "paused" : "streaming",
        opts->currstate == DSPState_Paused ? "paused" : "streaming");
    return DSPModuleReturnCode_Continue;
}