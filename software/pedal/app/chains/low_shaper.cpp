// Low Shaper on its own: a compressor on the lows of a bass and a saturated bass boost
// (effects/lowshaper/LowShaper.h). Try: set low.threshold -40 for more squash, set low.enhance 60 for boost,
// set low.solo on to hear the low band alone.

#include "app/Chain.h"
#include "effects/lowshaper/LowShaper.h"

const char *const kChainName = "low_shaper";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {
    "route knob1 low.threshold",
    "route knob2 low.below",
    "route knob3 low.lowgain",
    "route knob4 low.enhance",
    "route knob5 low.efreq",
    "route knob6 low.output",
    nullptr,
};

static LowShaper low("low");

static Module *const kModules[] = {&low};

Module *const *Chain_Modules(size_t &count)
{
    count = sizeof(kModules) / sizeof(kModules[0]);
    return kModules;
}

void Chain_Process(float *buf, size_t frames)
{
    low.Run(buf, frames);
}
