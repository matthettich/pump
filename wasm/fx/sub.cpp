// pump SUB in pump.wasm: plugins/sub/PluginSub.hpp itself, on the DPF stand-in (wasm/shim). See Runner.hpp.
#define PUMP_SHIM_NS pumpshim_sub
#include "PluginSub.hpp"
#include "Runner.hpp"
PUMP_RUNNER(sub, PluginSub)
