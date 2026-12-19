#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND           "wake effects"
#define DISTRHO_PLUGIN_NAME            "pump SUB Subharmonic Synth"   // hosts identify plugins by the ids below, not the name
#define PUMP_PLUGIN_KIND               "Sub Synth"   // shown next to the tag in the window
#define PUMP_PLUGIN_ABOUT              "Subharmonic synth: adds sub-bass under the input. DIVIDE is a gritty analog-style octave divider, TRACK a clean pitch-tracked sine, HIT a kick-triggered thump with a pitch punch. Drive and tone on the sub only, a dry level and a dry low cut so the sub can replace the original low end."
#define DISTRHO_PLUGIN_URI             "https://github.com/matthettich/pump#sub"
#define DISTRHO_PLUGIN_CLAP_ID         "com.wake.pump.sub"
#define DISTRHO_PLUGIN_BRAND_ID        Wake
#define DISTRHO_PLUGIN_UNIQUE_ID       pmSB

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      2
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_LATENCY    1
#define DISTRHO_PLUGIN_WANT_PROGRAMS   0   // see PumpPlugin.hpp: host programs reset everything in Live
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       820
#define DISTRHO_UI_DEFAULT_HEIGHT      440

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Distortion"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "distortion", "stereo"
#define DISTRHO_PLUGIN_AU_TYPE         aufx

#endif
