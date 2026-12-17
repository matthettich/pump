/* pump CHIP: the C interface of the three Nuked chip libraries (libpump_nuked_opl3 / _opn2 / _opm).
 *
 * Each Nuked emulator (Nuke.YKT, LGPL-2.1-or-later) is built as its OWN shared library, unmodified sources plus the thin wrapper in this folder, and the plugin
 * loads it at run time (ChipNuked.hpp), so a user can replace the library with one built from changed Nuked sources (same interface). The wrapper
 * files are licensed LGPL-2.1-or-later like the library they are linked into; the rest of pump CHIP (the resampler, voices, UI) is NOT in the library and
 * only calls this interface.
 *
 * Every library exports the same functions (a plugin loads each library on its own, so the names do not clash). A chip instance is a handle: any number of
 * plugin instances can share one library. All sample values are float, 1.0 = 32768, interleaved left / right, at the chip's own frame rate (pumpnk_rate):
 * the chip -> its DAC stage; the sinc resampler to the host rate is the plugin's.
 *
 *   pumpnk_abi()                  interface version: 1 for OPL3 and OPM, 2 for OPN2 (its DAC mode is per instance; version 1 kept it process-wide).
 *                                 The plugin loads a library only if it reports the version expected for its chip.
 *   pumpnk_name()                 "Nuked OPL3 1.8" ...
 *   pumpnk_rate()                 the chip's frame rate in Hz
 *   pumpnk_create() / _destroy    allocate / free an instance (not real-time: call from the plugin's constructor)
 *   pumpnk_reset(c, arg)          reset the chip (OPL3: arg = the sample rate Nuked's OPL3_Reset wants; OPM: 0 = YM2151, 1 = YM2164; OPN2: unused)
 *   pumpnk_write(c, reg, v)       a register write; reg 0..0xFF is port 0, 0x100..0x1FF port 1 (OPL3, OPN2). OPN2 / OPM: the write takes chip time (34 / 64
 *                                 clocks); the frames it makes are kept and come out first
 *   pumpnk_flush(c)               drop the frames the register writes made (OPN2 / OPM; no-op on OPL3)
 *   pumpnk_dac(c, mode)           OPL3: 0 = YAC512 (float DAC), 1 = Clean.  OPN2: 0 = YM2612 (ladder), 1 = YM3438, 2 = Clean.  OPM: 0 = YM3012, 1 = Clean
 *   pumpnk_frames(c, out, n)      n chip frames into out (2 * n floats)
 */
#ifndef PUMP_NUKED_H
#define PUMP_NUKED_H
#include <stdint.h>

#if defined(_WIN32)
 #define PUMPNK_API __declspec(dllexport)
#else
 #define PUMPNK_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif
typedef struct pumpnk_chip pumpnk_chip;
PUMPNK_API int          pumpnk_abi(void);
PUMPNK_API const char*  pumpnk_name(void);
PUMPNK_API double       pumpnk_rate(void);
PUMPNK_API pumpnk_chip* pumpnk_create(void);
PUMPNK_API void         pumpnk_destroy(pumpnk_chip* c);
PUMPNK_API void         pumpnk_reset(pumpnk_chip* c, uint32_t arg);
PUMPNK_API void         pumpnk_write(pumpnk_chip* c, uint32_t reg, uint32_t v);
PUMPNK_API void         pumpnk_flush(pumpnk_chip* c);
PUMPNK_API void         pumpnk_dac(pumpnk_chip* c, uint32_t mode);
PUMPNK_API void         pumpnk_frames(pumpnk_chip* c, float* out, uint32_t n);
#ifdef __cplusplus
}
#endif
#endif
