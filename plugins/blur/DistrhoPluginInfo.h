#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND           "wake effects"
#define DISTRHO_PLUGIN_NAME            "pump BLUR Spectral Delay"   // hosts identify plugins by the ids below, not the name
#define PUMP_PLUGIN_KIND               "Spectral Delay"   // shown next to the tag in the window
#define PUMP_PLUGIN_ABOUT              "Spectral delay: every FFT bin has its own delay line with feedback. TIME or a note division sets the delay, SHAPE spreads it across frequency (tilt, scatter, steps, zigzag), FEEDBACK runs to 110 % and soft-limits per bin, SHIFT makes the repeats climb or fall, BLUR and PHASE wash them out, FREEZE holds the lines, and LOW / HIGH pick the range that gets delayed."
#define DISTRHO_PLUGIN_URI             "https://github.com/matthettich/pump#blur"
#define DISTRHO_PLUGIN_CLAP_ID         "com.wake.pump.blur"
#define DISTRHO_PLUGIN_BRAND_ID        Wake
#define DISTRHO_PLUGIN_UNIQUE_ID       pmBL

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      2
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_LATENCY    1
#define DISTRHO_PLUGIN_WANT_TIMEPOS    1   // a synced TIME follows the host tempo
#define DISTRHO_PLUGIN_WANT_PROGRAMS   0   // see PumpPlugin.hpp: host programs reset everything in Live
#define DISTRHO_PLUGIN_WANT_STATE      1   // the scatter seed
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       888
#define DISTRHO_UI_DEFAULT_HEIGHT      404

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Delay"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "delay", "stereo"
#define DISTRHO_PLUGIN_AU_TYPE         aufx

#endif
