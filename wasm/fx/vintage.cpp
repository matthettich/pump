// pump VINTAGE in pump.wasm: plugins/vintage/PluginVintage.hpp itself, on the DPF stand-in (wasm/shim). See Runner.hpp.
#define PUMP_SHIM_NS pumpshim_vintage
#include "PluginVintage.hpp"
#include "Runner.hpp"
PUMP_RUNNER(vintage, PluginVintage)
