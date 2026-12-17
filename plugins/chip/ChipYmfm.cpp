// pump CHIP: the ymfm chips (Aaron Giles, BSD-3-Clause; third_party/ymfm/src, unchanged) behind pump::chip::Backend.
// The FM engine of each chip is clocked once per frame at the chip's own rate, directly (the SSG and ADPCM parts of the
// OPN family are never clocked), so the DAC stage can be switched: the floor-truncating floating-point DAC of the chips
// that had one (OPL, OPL2, OPL3, OPM, OPZ, OPN, OPNA, OPNB) or clean. The YM2612 / YM3438 / OPLL use ymfm's own output.
// The chips' FM engines are private in ymfm: like Thunder Plus's wrapper, the ymfm headers are included under
// `#define private public` (after the standard headers they use, so nothing else is affected); no vendored file is touched.
#include "ChipBackend.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include <string>
#include <vector>

#define private public
#define protected public
#include "ymfm_opl.h"
#include "ymfm_opm.h"
#include "ymfm_opn.h"
#include "ymfm_opz.h"
#undef private
#undef protected

namespace pump { namespace chip {
namespace {

using namespace ymfm;

// |x| < 512 exact; each doubling above drops one more LSB (shift 1 at 512 up to 6 at 16384); floor in two's complement
inline int dacq(int x)
{
    const int a = x < 0 ? -x : x, s = a >= 16384 ? 6 : a >= 8192 ? 5 : a >= 4096 ? 4 : a >= 2048 ? 3 : a >= 1024 ? 2 : a >= 512 ? 1 : 0;
    return x & ~((1 << s) - 1);
}
inline int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

// Power-on reset in place: the chip is destroyed and built again, so everything the constructor sets (LFO counters, noise LFSR, the
// operator maps) starts as on a fresh instance, whatever the chip's own reset() leaves alone. Its interface (below) stays.
template <class C, class... A> inline void rebuild(C& c, A&&... a) { c.~C(); new (&c) C(std::forward<A>(a)...); c.reset(); }

// one object per chip family; frame() clocks the chip once and gives the pre-DAC left / right
class YmBackend : public Backend {
public:
    ymfm_interface ifc;   // one per backend (ymfm keeps a pointer from it to the chip's FM engine), built before the chip, outlives it
    bool twoPort = false, fp = true;   // a second register port (reg >= 0x100); a floating-point DAC to model
    void write(uint32_t reg, uint32_t v) override { w((reg >= 0x100 && twoPort) ? 2u : 0u, (uint8_t)reg, (uint8_t)v); }
    void dac(int mode) override { clean = mode == 1; }
    void frame(float* l, float* r) override
    {
        int32_t a = 0, b = 0;
        clock(&a, &b);
        if (fp && !clean) { a = dacq(a); b = dacq(b); }
        *l = (float)a * (1.0f / 32768.0f); *r = (float)b * (1.0f / 32768.0f);
    }
protected:
    virtual void w(uint32_t off, uint8_t reg, uint8_t v) = 0;
    virtual void clock(int32_t* l, int32_t* r) = 0;
    bool clean = false;
};

template <class C> class Opl : public YmBackend {   // YM3526, YM3812: one mono output
public:
    explicit Opl(uint32_t clk) : c(ifc), clk_(clk) { c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(C::fm_engine::ALL_CHANNELS);
        typename C::fm_engine::output_data o; c.m_fm.output(o.clear(), 1, 32767, C::fm_engine::ALL_CHANNELS);
        *l = *r = clamp16(o.data[0]);
    }
    C c; uint32_t clk_;
};
class Opl3 : public YmBackend {   // YMF262: outputs A and B are left / right
public:
    Opl3() : c(ifc) { twoPort = true; c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override
    {
        c.write(o, reg); c.write(o + 1, v);
        // the four-operator pairing (port 1, 0x104 / 0x105) is only applied to the operator map on the next chip clock; a key event
        // that arrives first would hit the old map, so apply it now
        if (o == 2 && (reg == 0x04 || reg == 0x05)) c.m_fm.assign_operators();
    }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(ymf262::fm_engine::ALL_CHANNELS);
        ymf262::fm_engine::output_data o; c.m_fm.output(o.clear(), 0, 32767, ymf262::fm_engine::ALL_CHANNELS);
        *l = clamp16(o.data[0]); *r = clamp16(o.data[1]);
    }
    ymf262 c;
};
class Opll : public YmBackend {   // YM2413: ymfm's own 9-bit DAC; no separate DAC to model
public:
    Opll() : c(ifc, nullptr) { fp = false; c.reset(); }
    void reset() override { rebuild(c, ifc, nullptr); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(ym2413::fm_engine::ALL_CHANNELS);
        ym2413::fm_engine::output_data o; c.m_fm.output(o.clear(), 5, 256, ym2413::fm_engine::ALL_CHANNELS);
        *l = (o.data[0] * 128) / 9; *r = (o.data[1] * 128) / 9;
    }
    ym2413 c;
};
class Opn : public YmBackend {   // YM2203: the FM engine only, one FM frame per call; mono
public:
    Opn() : c(ifc) { c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(ym2203::fm_engine::ALL_CHANNELS);
        ym2203::fm_engine::output_data o; c.m_fm.output(o.clear(), 0, 32767, ym2203::fm_engine::ALL_CHANNELS);
        *l = *r = clamp16(o.data[0]);
    }
    ym2203 c;
};
class Opna : public YmBackend {   // YM2608: FM only (ADPCM and rhythm are not clocked), stereo
public:
    Opna() : c(ifc) { twoPort = true; c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(ym2608::fm_engine::ALL_CHANNELS);
        ym2608::fm_engine::output_data o; c.m_fm.output(o.clear(), 1, 32767, ym2608::fm_engine::ALL_CHANNELS);
        *l = clamp16(o.data[0]); *r = clamp16(o.data[1]);
    }
    ym2608 c;
};
class Opnb : public YmBackend {   // YM2610: FM channels 1, 2, 4, 5 (ymfm's default mask), no ADPCM; stereo
public:
    Opnb() : c(ifc) { twoPort = true; c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(c.m_fm_mask);
        ym2610::fm_engine::output_data o; c.m_fm.output(o.clear(), 1, 32767, c.m_fm_mask);
        *l = clamp16(o.data[0]); *r = clamp16(o.data[1]);
    }
    ym2610 c;
};
template <class C> class Opn2 : public YmBackend {   // YM2612 / YM3438: ymfm's generate(): the 9-bit DAC and (YM2612) its discontinuity are inside it
public:
    Opn2() : c(ifc) { twoPort = true; fp = false; c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override { typename C::output_data o; c.generate(&o); *l = o.data[0]; *r = o.data[1]; }
    C c;
};
template <class C> class Opm : public YmBackend {   // YM2151, YM2414: stereo, 14-bit sum
public:
    Opm() : c(ifc) { c.reset(); }
    void reset() override { rebuild(c, ifc); }
protected:
    void w(uint32_t o, uint8_t reg, uint8_t v) override { c.write(o, reg); c.write(o + 1, v); }
    void clock(int32_t* l, int32_t* r) override
    {
        c.m_fm.clock(C::fm_engine::ALL_CHANNELS);
        typename C::fm_engine::output_data o; c.m_fm.output(o.clear(), 0, 32767, C::fm_engine::ALL_CHANNELS);
        *l = clamp16(o.data[0]); *r = clamp16(o.data[1]);
    }
    C c;
};

} // namespace

std::unique_ptr<Backend> makeYmfmBackend(int id)
{
    switch (id)
    {
    case kYmOpl: return std::unique_ptr<Backend>(new Opl<ym3526>(3579545));
    case kYmOpl2: return std::unique_ptr<Backend>(new Opl<ym3812>(3579545));
    case kYmOpl3: return std::unique_ptr<Backend>(new Opl3());
    case kYmOpll: return std::unique_ptr<Backend>(new Opll());
    case kYmOpn: return std::unique_ptr<Backend>(new Opn());
    case kYmOpna: return std::unique_ptr<Backend>(new Opna());
    case kYmOpnb: return std::unique_ptr<Backend>(new Opnb());
    case kYmOpn2: return std::unique_ptr<Backend>(new Opn2<ym2612>());
    case kYmYm3438: return std::unique_ptr<Backend>(new Opn2<ym3438>());
    case kYmOpm: return std::unique_ptr<Backend>(new Opm<ym2151>());
    case kYmOpz: return std::unique_ptr<Backend>(new Opm<ym2414>());
    default: return nullptr;
    }
}

}} // namespace pump::chip

// ymfm's own sources, each in a translation unit of its own below (plugins/chip/Ymfm*.cpp)
