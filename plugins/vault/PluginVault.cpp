#include "PluginVault.hpp"

START_NAMESPACE_DISTRHO

Plugin* createPlugin() { return new PluginVault(); }

END_NAMESPACE_DISTRHO
