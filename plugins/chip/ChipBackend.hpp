// pump CHIP: one chip behind a small interface: the engine clocks it a frame at a time at the chip's own rate. No chip headers here.
#pragma once
#include <cstdint>
#include <memory>

namespace pump { namespace chip {

// The chips of the switch, in the order of the CHIP parameter (append only).
enum ChipId : int {
    kNkOpl3 = 0, kNkOpn2, kNkOpm,                                             // Nuked (LGPL, separate libraries)
    kYmOpl, kYmOpl2, kYmOpl3, kYmOpll, kYmOpn, kYmOpna, kYmOpnb, kYmOpn2, kYmYm3438, kYmOpm, kYmOpz,   // ymfm (BSD, built in)
    kNumChips
};

class Backend {
public:
    virtual ~Backend() {}
    virtual void reset() = 0;                           // back to power-on (the registers are written again by the engine)
    virtual void write(uint32_t reg, uint32_t v) = 0;   // reg 0..0xFF port 0, 0x100..0x1FF port 1
    virtual void flush() {}                             // drop the frames register writes made (Nuked OPN2 / OPM)
    virtual void dac(int mode) = 0;                     // 0 = the chip's DAC, 1 = clean, 2 = the YM3438 (Nuked OPN2 only)
    virtual void frame(float* l, float* r) = 0;         // one chip frame, 1.0 = 32768
    virtual bool ok() const { return true; }
};

// ymfm chip number of a ChipId (kYmOpl..kYmOpz) -> a new backend (ChipYmfm.cpp)
std::unique_ptr<Backend> makeYmfmBackend(int chipId);

}} // namespace pump::chip
