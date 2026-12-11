#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND           "wake effects"
#define DISTRHO_PLUGIN_NAME            "pump VAULT Convolution Reverb"   // hosts identify plugins by the ids below, not the name
#define PUMP_PLUGIN_KIND               "Convolution Reverb"   // shown next to the tag in the window
#define PUMP_PLUGIN_ABOUT              "Convolution reverb with no latency: a built-in space (halls, rooms, chambers, plates, springs, churches, tunnels, tanks, metal, strange places) or any .wav / .aiff, shaped with START, LENGTH, STRETCH, REVERSE, ATTACK, DECAY, cuts and TILT, then PRE-DELAY, MOD, FREEZE, GATE, DUCK and WIDTH."
#define DISTRHO_PLUGIN_URI             "https://github.com/matthettich/pump#vault"
#define DISTRHO_PLUGIN_CLAP_ID         "com.wake.pump.vault"
#define DISTRHO_PLUGIN_BRAND_ID        Wake
#define DISTRHO_PLUGIN_UNIQUE_ID       pmVT

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      2
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_LATENCY    1
#define DISTRHO_PLUGIN_WANT_TIMEPOS    1   // a synced PRE-DELAY follows the host tempo
#define DISTRHO_PLUGIN_WANT_PROGRAMS   0   // see PumpPlugin.hpp: host programs reset everything in Live
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1   // the impulse response file is saved with the session
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

#define DISTRHO_UI_FILE_BROWSER        1   // LOAD opens a file dialog for impulse responses
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       900
#define DISTRHO_UI_DEFAULT_HEIGHT      524

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Reverb"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "reverb", "stereo"
#define DISTRHO_PLUGIN_AU_TYPE         aufx

#endif
