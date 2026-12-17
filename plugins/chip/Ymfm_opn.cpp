// pump CHIP: ymfm (BSD-3-Clause, third_party/ymfm/src, unchanged) compiled as part of the plugin.
#include "../../third_party/ymfm/src/ymfm_opn.cpp"
namespace ymfm {
template class opn_registers_base<false>; template class fm_engine_base<opn_registers_base<false>>;
template class opn_registers_base<true>; template class fm_engine_base<opn_registers_base<true>>;
}
