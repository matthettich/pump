#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND           "wake effects"
#define DISTRHO_PLUGIN_NAME            "pump MIST Chorus Haze"   // hosts identify plugins by the ids below, not the name
#define PUMP_PLUGIN_KIND               "Chorus Haze"   // shown next to the tag in the window
#define PUMP_PLUGIN_ABOUT              "Immersive chorus layers: a silky chorus and phaser blended into a modulated reverb network and spectral dispersion, for a wide, shimmering, ethereal wash. DECAY, DENSITY, SPREAD and SCALE shape the haze, MOTION and DISPERSE the movement, RESONANCE swirls it, FREEZE holds it."
#define DISTRHO_PLUGIN_URI             "https://github.com/matthettich/pump#mist"
#define DISTRHO_PLUGIN_CLAP_ID         "com.wake.pump.mist"
#define DISTRHO_PLUGIN_BRAND_ID        Wake
#define DISTRHO_PLUGIN_UNIQUE_ID       pmMS

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      2
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_LATENCY    1
#define DISTRHO_PLUGIN_WANT_TIMEPOS    1   // a synced MOTION follows the host tempo
#define DISTRHO_PLUGIN_WANT_PROGRAMS   0   // see PumpPlugin.hpp: host programs reset everything in Live
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       900
#define DISTRHO_UI_DEFAULT_HEIGHT      448

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Modulation|Reverb"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "chorus", "reverb", "stereo"
#define DISTRHO_PLUGIN_AU_TYPE         aufx

#endif
