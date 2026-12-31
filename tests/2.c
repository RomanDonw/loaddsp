/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at https://mozilla.org/MPL/2.0/.
*/

#include "dspmodule.h"

const unsigned short dspmodule_requiredAPIversion = 6;

static void *inport;
static float currpeak = 0;

DSPModuleReturnCode dspmodule_startup(const DSPLoaderAPI * restrict lapi, DSPModuleStartupFunctionOptions * restrict opts)
{
    if (!(inport = lapi->addport("in", NULL, DSPPortDirection_Input, 0, DSPPortChannelMapping_Mono)))
    { lapi->log(DSPLogLevel_Fatal, "failed creating single input port"); return DSPModuleReturnCode_Stop; }

    opts->sysname = "peakvaluerec";
    opts->dispname = "peak value recorder";
    return DSPModuleReturnCode_Continue;
}

DSPModuleReturnCode dspmodule_process(const DSPLoaderAPI * restrict lapi, DSPModuleProcessFunctionOptions * restrict opts)
{
    const float *in = lapi->getportbuffer(inport, opts->duration);
    if (!in) return DSPModuleReturnCode_Continue;

    for (unsigned int i = 0; i < opts->duration; i++) if (absf(in[i]) > currpeak) currpeak = absf(in[i]);

    return DSPModuleReturnCode_Continue;
}

DSPModuleReturnCode dspmodule_statechanged(const DSPLoaderAPI * restrict lapi, DSPModuleStateChangedFunctionOptions * restrict opts)
{
    lapi->log(DSPLogLevel_Info, "Last peak value: %f.", currpeak);
    return DSPModuleReturnCode_Continue;
}

void dspmodule_cleanup(const DSPLoaderAPI * restrict lapi, DSPModuleCleanupFunctionOptions * restrict opts)
{ lapi->log(DSPLogLevel_Info, "Last peak value: %f.", currpeak); }