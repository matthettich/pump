// pump CHIP: ymfm (BSD-3-Clause, third_party/ymfm/src, unchanged) compiled as part of the plugin.
#include "../../third_party/ymfm/src/ymfm_opl.cpp"
namespace ymfm {
template class opl_registers_base<1>; template class fm_engine_base<opl_registers_base<1>>;
template class opl_registers_base<2>; template class fm_engine_base<opl_registers_base<2>>;
template class opl_registers_base<3>; template class fm_engine_base<opl_registers_base<3>>;
}
namespace ymfm { template class fm_engine_base<opll_registers>; }
