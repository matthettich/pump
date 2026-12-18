// pump CHIP: interface. One page per chip family, picked by the CHIP menu: OPL (Connection, Feedback, four operators with waves
// and sustain / KSR / tremolo / vibrato), OPLL (the instrument 0..15; 0 = the custom one, operators 1 and 2), OPN (Algorithm, Feedback,
// four operators with SSG-EG, LFO / AMS / FMS), OPM (Algorithm, Feedback, four operators with DT2 and the OPZ's waves, LFO wave / rate,
// PMD / AMD, noise). The routing is drawn from the Connection / Algorithm; the channels row shows each chip channel (held, releasing);
// the output is the thin line over the scope. Below: the voice (voices, bend, velocity, tune, octave, volume, soft limit) and a keyboard.
#include "ui/PumpUI.hpp"
#include "ui/KeyboardUI.hpp"
#include "PluginChip.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::chip;

class UIChip : public PumpUI {
public:
    UIChip() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::chip(), "CHIP", 1000, 620, -1)
    {
        chipMenu = addMenu(kChip, "CHIP");
        chipMenu->tip = "The chip: Nuked OPL3 / OPN2 / OPM (separate libraries) or one of ymfm's eleven. One chip per instance, played polyphonically over its own channels";
        dacSeg = addSegmented(kDac, { "CHIP", "CLEAN" });
        dacSeg->tip = "DAC: the chip's own (the float DAC that drops low bits at high levels, or the YM2612's ladder) or clean";

        auto dial = [&](std::vector<Control*>& v, int p, const char* l, const char* tip, bool bi = false) { Dial* d = addDial(p, l, Dial::Small, bi); d->tip = tip; v.push_back(d); return d; };
        auto tog = [&](std::vector<Control*>& v, int p, const char* l, const char* tip) { Button* b = addToggle(p, l); b->small = true; b->tip = tip; v.push_back(b); return b; };
        auto menu = [&](std::vector<Control*>& v, int p, const char* l, const char* tip) { MenuButton* m = addMenu(p, l); m->tip = tip; v.push_back(m); return m; };

        for (int k = 0; k < 4; ++k)
        {
            std::vector<Control*>& o = opl[k]; const int P = k * kOplFields;
            (void)P;
            dial(o, oplP(k, kOMul), "MULT", "Frequency multiple (0 = x1/2)");
            dial(o, oplP(k, kOWave), "WAVE", "Waveform (OPL: sine only; OPL2: the first four; OPL3: eight)");
            dial(o, oplP(k, kOTl), "LEVEL", "Total level: 0 loudest, 63 quietest (0.75 dB steps). A carrier's is the loudness; a modulator's is the brightness");
            dial(o, oplP(k, kOKsl), "KSL", "Key scale level: quieter at high notes");
            dial(o, oplP(k, kOAr), "ATK", "Attack rate (15 fastest)");
            dial(o, oplP(k, kODr), "DEC", "Decay rate");
            dial(o, oplP(k, kOSl), "SUS LVL", "Sustain level (0 loudest)");
            dial(o, oplP(k, kORr), "REL", "Release rate");
            tog(o, oplP(k, kOSus), "HOLD", "Sustained: the level holds at the sustain level while the key is down");
            tog(o, oplP(k, kOKsr), "KSR", "Key scale rate: envelopes run faster at high notes");
            tog(o, oplP(k, kOAm), "TREM", "Tremolo: the chip's tremolo LFO on this operator");
            tog(o, oplP(k, kOVib), "VIB", "Vibrato: the chip's vibrato LFO on this operator");
            std::vector<Control*>& n = opn[k];
            dial(n, opnP(k, kNMul), "MULT", "Frequency multiple (0 = x1/2)");
            dial(n, opnP(k, kNDt), "DETUNE", "Detune -3..+3", true);
            dial(n, opnP(k, kNTl), "LEVEL", "Total level: 0 loudest, 127 quietest");
            dial(n, opnP(k, kNKs), "KS", "Rate scaling");
            dial(n, opnP(k, kNAr), "ATK", "Attack rate (31 fastest)");
            dial(n, opnP(k, kND1r), "DEC 1", "First decay rate (down to the sustain level)");
            dial(n, opnP(k, kND2r), "DEC 2", "Second decay rate (after the sustain level)");
            dial(n, opnP(k, kND1l), "SUS LVL", "Sustain level (0 loudest)");
            dial(n, opnP(k, kNRr), "REL", "Release rate");
            tog(n, opnP(k, kNAm), "TREM", "Tremolo: the LFO's AM on this operator (AMS sets the depth)");
            menu(n, opnP(k, kNSsg), "SSG", "SSG-EG: the looping envelope shapes of the YM2608 / YM2610 / YM2612");
            std::vector<Control*>& m = opm[k];
            dial(m, opmP(k, kMMul), "MULT", "Frequency multiple (0 = x1/2)");
            dial(m, opmP(k, kMDt1), "DT1", "Detune 1 -3..+3", true);
            dial(m, opmP(k, kMDt2), "DT2", "Detune 2: +0, +600, +781, +950 cents");
            dial(m, opmP(k, kMTl), "LEVEL", "Total level: 0 loudest, 127 quietest");
            dial(m, opmP(k, kMKs), "KS", "Rate scaling");
            dial(m, opmP(k, kMAr), "ATK", "Attack rate (31 fastest)");
            dial(m, opmP(k, kMD1r), "DEC 1", "First decay rate");
            dial(m, opmP(k, kMD2r), "DEC 2", "Second decay rate");
            dial(m, opmP(k, kMD1l), "SUS LVL", "Sustain level (0 loudest)");
            dial(m, opmP(k, kMRr), "REL", "Release rate");
            tog(m, opmP(k, kMAm), "TREM", "Tremolo: the LFO's AM on this operator (AMS sets the depth)");
            menu(m, opmP(k, kMWave), "WAVE", "OPZ only: this operator's waveform (the OPM plays a sine)");
        }
        menu(gl[kFamOpl], kOplMode, "", "Connection: how the operators modulate each other. The four-operator ones need an OPL3");
        dial(gl[kFamOpl], kOplFb, "FEEDBACK", "Operator 1's feedback onto itself");
        tog(gl[kFamOpl], kOplAmDepth, "DEEP TREM", "Tremolo depth 4.8 dB instead of 1 dB (all voices)");
        tog(gl[kFamOpl], kOplVibDepth, "DEEP VIB", "Vibrato depth 14 cents instead of 7 (all voices)");
        menu(gl[kFamOpll], kOpllInst, "", "The built-in instruments (Violin .. Electric guitar); 0 = the custom one, set with operators 1 (modulator) and 2 (carrier)");
        dial(gl[kFamOpll], kOplFb, "FEEDBACK", "Custom instrument: the modulator's feedback");
        dial(gl[kFamOpn], kOpnAlg, "ALGORITHM", "How the four operators connect (eight algorithms)");
        dial(gl[kFamOpn], kOpnFb, "FEEDBACK", "Operator 1's feedback onto itself");
        menu(gl[kFamOpn], kOpnLfo, "LFO", "The chip's LFO rate (shared by all voices); none on the OPN");
        dial(gl[kFamOpn], kOpnAms, "AMS", "LFO to level depth");
        dial(gl[kFamOpn], kOpnFms, "FMS", "LFO to pitch depth");
        dial(gl[kFamOpm], kOpmAlg, "ALGORITHM", "How the four operators connect (eight algorithms)");
        dial(gl[kFamOpm], kOpmFb, "FEEDBACK", "Operator 1's feedback onto itself");
        dial(gl[kFamOpm], kOpmLfr, "LFO RATE", "The chip's LFO rate (shared by all voices)");
        menu(gl[kFamOpm], kOpmLfw, "LFO", "LFO wave");
        dial(gl[kFamOpm], kOpmPmd, "PMD", "Vibrato depth (the LFO to pitch; PMS scales it per voice)");
        dial(gl[kFamOpm], kOpmAmd, "AMD", "Tremolo depth (the LFO to level; AMS scales it per voice)");
        dial(gl[kFamOpm], kOpmPms, "PMS", "Pitch modulation sensitivity");
        dial(gl[kFamOpm], kOpmAms, "AMS", "Amplitude modulation sensitivity");
        tog(gl[kFamOpm], kOpmNoi, "NOISE", "Noise generator: replaces operator 4's output (the 8th channel)");
        dial(gl[kFamOpm], kOpmNfq, "NOISE FREQ", "Noise frequency");

        auto vd = [&](int p, const char* l, const char* tip, bool bi = false) { Dial* d = addDial(p, l, Dial::Small, bi); d->tip = tip; voiceCtl.push_back(d); return d; };
        vd(kVoices, "VOICES", "How many of the chip's channels play (oldest note is stolen at the limit)");
        vd(kBend, "BEND", "Pitch bend range, semitones");
        vd(kVelocity, "VELOCITY", "Velocity: the carriers' level (the chips have no velocity of their own)");
        vd(kTune, "TUNE", "Fine tune, cents", true);
        vd(kOctave, "OCTAVE", "Octave shift", true);
        vd(kVolume, "VOLUME", "Output gain", true);
        softBtn = addToggle(kSoft, "SOFT LIMIT"); softBtn->small = true; softBtn->tip = "Soft limit: rounds peaks above -2.5 dBFS instead of clipping";
        voiceCtl.push_back(softBtn);

        keyboard.lowNote = 36;
        keyboard.send = [this](int note, int vel) { if (plug) plug->keys.push((uint8_t)note, (uint8_t)vel); };
        if (auto* p = static_cast<PluginChip*>(pluginPtr())) plug = p;
        showFamily();
    }
    ~UIChip() override { keyboard.mouseUp(); }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[40];
        if (i == kOctave) { if (std::fabs(v) < 0.5f) return "0"; std::snprintf(b, sizeof b, "%+.0f", v); return b; }
        if (i == kTune) { std::snprintf(b, sizeof b, "%+.0f c", v); return b; }
        if (i == kBend) { std::snprintf(b, sizeof b, "%.0f st", v); return b; }
        if (i == kOpmLfr) { const int r = (int)std::lround(v); std::snprintf(b, sizeof b, "%.1f Hz", (16 + (r & 15)) * (double)(1 << (r >> 4)) * 3579545.0 / 68719476736.0); return b; }
        if (i == kChip) return chipInfo((int)std::lround(v)).name;
        if (i == kOpllInst) { const int k = (int)std::lround(v); std::snprintf(b, sizeof b, "%d %s", k, kOpllNames[k & 15]); return b; }
        if (i >= kOplOp && i < kOpnAlg && (i - kOplOp) % kOplFields == kOWave && (chip() == kYmOpl2 || chip() == kYmOpl))
        { const int k = chip() == kYmOpl ? 0 : ((int)std::lround(v) & 3); return kOplWaves[k]; }   // the wave the chip really plays (OPL2 keeps the low two bits, OPL one)
        if (i >= kOplOp && i < kOpnAlg && (i - kOplOp) % kOplFields == kOMul) { const int k = (int)std::lround(v); static const char* m[] = { "x1/2", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x10", "x12", "x12", "x15", "x15" }; return m[k & 15]; }
        if (i >= kOpnOp && i < kOpmAlg && (i - kOpnOp) % kOpnFields == kNMul) { const int k = (int)std::lround(v); if (!k) return "x1/2"; std::snprintf(b, sizeof b, "x%d", k); return b; }
        if (i >= kOpmOp && (i - kOpmOp) % kOpmFields == kMMul) { const int k = (int)std::lround(v); if (!k) return "x1/2"; std::snprintf(b, sizeof b, "x%d", k); return b; }
        return PumpUI::formatParam(i, v);
    }

    Family fam() const { return chipInfo((int)std::lround(value(kChip))).fam; }
    int chip() const { return (int)std::lround(value(kChip)); }

    void showFamily()
    {
        const Family f = fam(); const int c = chip();
        for (int k = 0; k < 4; ++k)
        {
            for (Control* x : opl[k]) x->visible = f == kFamOpl || f == kFamOpll;
            for (Control* x : opn[k]) x->visible = f == kFamOpn;
            for (Control* x : opm[k]) x->visible = f == kFamOpm;
        }
        for (int g = 0; g < 4; ++g) for (Control* x : gl[g]) x->visible = g == (int)f;
        // what the chip has: operators of the OPL page (2 or 4), the OPLL's custom instrument only
        const int mode = (int)std::lround(value(kOplMode));
        const bool four = (c == kNkOpl3 || c == kYmOpl3) && mode >= 2;
        const bool custom = f != kFamOpll || (int)std::lround(value(kOpllInst)) == 0;
        for (int k = 0; k < 4; ++k)
        {
            const bool on = f == kFamOpl ? (k < 2 || four) : (f == kFamOpll ? (k < 2 && custom) : true);
            for (Control* x : opl[k]) x->enabled = on;
            for (Control* x : opn[k]) x->enabled = true;
            for (Control* x : opm[k]) x->enabled = true;
            if (f == kFamOpm && c != kYmOpz) for (Control* x : opm[k]) if (x->param == opmP(k, kMWave)) x->enabled = false;
            if (f == kFamOpn && c == kYmOpn) for (Control* x : opn[k]) if (x->param == opnP(k, kNSsg)) x->enabled = true;
            if (f == kFamOpl && c == kYmOpl) for (Control* x : opl[k]) if (x->param == oplP(k, kOWave)) x->enabled = false;
        }
        for (Control* x : gl[kFamOpn]) if (x->param == kOpnLfo || x->param == kOpnAms || x->param == kOpnFms) x->enabled = c != kYmOpn;
        // the DAC row names what the chip has
        std::vector<std::string> o;
        switch (c)
        {
        case kNkOpl3: case kYmOpl3: o = { "YAC512", "CLEAN" }; break;
        case kNkOpn2: o = { "YM2612", "CLEAN", "YM3438" }; break;
        case kNkOpm: case kYmOpm: case kYmOpz: o = { "YM3012", "CLEAN" }; break;
        case kYmOpna: case kYmOpnb: o = { "YM3016", "CLEAN" }; break;
        case kYmOpl: case kYmOpl2: case kYmOpn: o = { "FLOAT DAC", "CLEAN" }; break;
        default: o = { "BUILT-IN" }; break;
        }
        dacSeg->options = o; dacSeg->enabled = o.size() > 1;
        lastChip = c; lastMode = mode; lastInst = (int)std::lround(value(kOpllInst));
    }

    void layout() override
    {
        const float hs = Dial::heightFor(Dial::Small);
        chipMenu->r = Rect(14, 54, 300, 28);
        dacSeg->r = Rect(760, 54, 226, 28);
        const float top = 92, pw = 232, gap = 8;
        for (int k = 0; k < 4; ++k)
        {
            const float x = 14 + k * (pw + gap);
            opR[k] = Rect(x, top, pw, 206);
            // OPL: 8 dials in two rows of four, then four toggles
            const float w4 = (pw - 8) / 4, y0 = top + 22;
            for (int i = 0; i < 8; ++i) opl[k][(size_t)i]->r = Rect(x + 4 + (i % 4) * w4, y0 + (i / 4) * hs, w4, hs);
            for (int i = 0; i < 4; ++i) opl[k][(size_t)(8 + i)]->r = Rect(x + 6 + i * ((pw - 12) / 4), y0 + 2 * hs + 6, (pw - 12) / 4 - 4, 22);
            // OPN: 5 + 4 dials + AM, then SSG-EG
            const float w5 = (pw - 8) / 5;
            for (int i = 0; i < 9; ++i) opn[k][(size_t)i]->r = Rect(x + 4 + (i % 5) * w5, y0 + (i / 5) * hs, w5, hs);
            opn[k][9]->r = Rect(x + 4 + 4 * w5 + 2, y0 + hs + 22, w5 - 4, 22);
            opn[k][10]->r = Rect(x + 8, y0 + 2 * hs + 6, pw - 16, 22);
            // OPM: 5 + 5 dials, then AM and the OPZ wave
            for (int i = 0; i < 10; ++i) opm[k][(size_t)i]->r = Rect(x + 4 + (i % 5) * w5, y0 + (i / 5) * hs, w5, hs);
            opm[k][10]->r = Rect(x + 8, y0 + 2 * hs + 6, 70, 22);
            opm[k][11]->r = Rect(x + 86, y0 + 2 * hs + 6, pw - 94, 22);
        }
        glR = Rect(14, 312, 630, 128); voiceR = Rect(656, 312, 330, 128);
        routeR = Rect(24, 322, 190, 108);
        const float gx = 224, gy = 318;
        // OPL
        gl[kFamOpl][0]->r = Rect(gx, gy + 2, 230, 26);
        gl[kFamOpl][1]->r = Rect(gx + 240, gy, 76, hs);
        gl[kFamOpl][2]->r = Rect(gx + 324, gy + 26, 90, 24);
        gl[kFamOpl][3]->r = Rect(gx + 324, gy + 56, 90, 24);
        // OPLL
        gl[kFamOpll][0]->r = Rect(gx, gy + 2, 230, 26);
        gl[kFamOpll][1]->r = Rect(gx + 240, gy, 76, hs);
        // OPN
        gl[kFamOpn][0]->r = Rect(gx, gy, 76, hs); gl[kFamOpn][1]->r = Rect(gx + 80, gy, 76, hs);
        gl[kFamOpn][2]->r = Rect(gx + 166, gy + 22, 130, 26);
        gl[kFamOpn][3]->r = Rect(gx + 300, gy, 52, hs); gl[kFamOpn][4]->r = Rect(gx + 352, gy, 52, hs);
        // OPM
        const float w8 = 51;
        Dial* order[8] = { nullptr };
        (void)order;
        const int idx[8] = { 0, 1, 2, 4, 5, 6, 7, 9 };   // ALG FB LFO RATE PMD AMD PMS AMS NOISE FREQ
        for (int i = 0; i < 8; ++i) gl[kFamOpm][(size_t)idx[i]]->r = Rect(gx + i * w8, gy, w8, hs);
        gl[kFamOpm][3]->r = Rect(gx + 4, gy + hs + 4, 130, 24);
        gl[kFamOpm][8]->r = Rect(gx + 144, gy + hs + 4, 90, 24);
        // the voice
        for (int i = 0; i < 6; ++i) voiceCtl[(size_t)i]->r = Rect(voiceR.x + 6 + i * 53, voiceR.y + 22, 53, hs);
        softBtn->r = Rect(voiceR.x + 12, voiceR.y + 22 + hs + 2, 130, 24);
        chanR = Rect(14, 450, 630, 44);
        scopeR = Rect(656, 450, 330, 44);
        keyboard.r = Rect(14, 512, 972, 62);
    }

    void tick(float dt) override
    {
        if (chip() != lastChip || (int)std::lround(value(kOplMode)) != lastMode || (int)std::lround(value(kOpllInst)) != lastInst) showFamily();
        if (!plug) return;
        overlay.capture(plug->engine.outRing, dt);
        for (int n = 0; n < 128; ++n) keyboard.lit[n] = plug->engine.noteLit(n);
    }

    // ---- the routing diagram ----
    struct Route { int n; int edges[4][2]; int ne; int out[4]; };
    static Route routeOf(Family f, int a)
    {
        if (f == kFamOpl || f == kFamOpll)
        {
            static const Route r[6] = {
                { 2, { { 0, 1 } }, 1, { 0, 1, 0, 0 } }, { 2, {}, 0, { 1, 1, 0, 0 } },
                { 4, { { 0, 1 }, { 1, 2 }, { 2, 3 } }, 3, { 0, 0, 0, 1 } }, { 4, { { 1, 2 }, { 2, 3 } }, 2, { 1, 0, 0, 1 } },
                { 4, { { 0, 1 }, { 2, 3 } }, 2, { 0, 1, 0, 1 } }, { 4, { { 1, 2 } }, 1, { 1, 0, 1, 1 } } };
            return r[pump::clampv(a, 0, 5)];
        }
        static const Route r[8] = {
            { 4, { { 0, 1 }, { 1, 2 }, { 2, 3 } }, 3, { 0, 0, 0, 1 } }, { 4, { { 0, 2 }, { 1, 2 }, { 2, 3 } }, 3, { 0, 0, 0, 1 } },
            { 4, { { 0, 3 }, { 1, 2 }, { 2, 3 } }, 3, { 0, 0, 0, 1 } }, { 4, { { 0, 1 }, { 1, 3 }, { 2, 3 } }, 3, { 0, 0, 0, 1 } },
            { 4, { { 0, 1 }, { 2, 3 } }, 2, { 0, 1, 0, 1 } }, { 4, { { 0, 1 }, { 0, 2 }, { 0, 3 } }, 3, { 0, 1, 1, 1 } },
            { 4, { { 0, 1 } }, 1, { 0, 1, 1, 1 } }, { 4, {}, 0, { 1, 1, 1, 1 } } };
        return r[pump::clampv(a, 0, 7)];
    }
    void drawRoute(const Rect& r)
    {
        const Family f = fam();
        const int a = f == kFamOpl ? (int)value(kOplMode) : (f == kFamOpll ? 0 : (f == kFamOpn ? (int)value(kOpnAlg) : (int)value(kOpmAlg)));
        const bool four = f == kFamOpl && (chip() == kNkOpl3 || chip() == kYmOpl3);
        Route rt = routeOf(f, (f == kFamOpl && !four && a > 1) ? 0 : a);
        const float bw = 30, bh = 22, y = r.y + 38;
        const float step = (r.w - bw) / std::max(1, rt.n - 1);
        auto bx = [&](int i) { return r.x + (rt.n == 2 ? (r.w - bw) * (0.15f + 0.7f * i) : i * step); };
        for (int e = 0; e < rt.ne; ++e)
        {
            const int s = rt.edges[e][0], d = rt.edges[e][1];
            const float x0 = bx(s) + bw * 0.5f, x1 = bx(d) + bw * 0.5f;
            if (d == s + 1) { line(bx(s) + bw, y + bh * 0.5f, bx(d), y + bh * 0.5f, theme.ink, 1.5f); }
            else
            {
                const float lift = 10.0f + 8.0f * (d - s);
                beginPath(); moveTo(x0, y); bezierTo(x0, y - lift, x1, y - lift, x1, y); strokeColor(theme.ink); strokeWidth(1.5f); stroke();
            }
        }
        const float outY = r.b() - 12;
        line(r.x, outY, r.r(), outY, theme.dim, 1.0f);
        for (int i = 0; i < rt.n; ++i)
        {
            const Rect b(bx(i), y, bw, bh);
            const bool car = rt.out[i] != 0;
            fillRect(b, car ? theme.neon : theme.bg);
            strokeRect(b, theme.ink, 1.5f);
            char t[4]; std::snprintf(t, sizeof t, "%d", i + 1);
            textAt(b.cx(), b.cy() + 0.5f, t, kBold, 11.5f, theme.ink, ALIGN_CENTER | ALIGN_MIDDLE);
            if (car) line(b.cx(), b.b(), b.cx(), outY, theme.ink, 1.5f);
        }
        // feedback loop on operator 1
        if (f != kFamOpll || true)
        {
            const float fx = bx(0);
            beginPath(); moveTo(fx + 4, y); bezierTo(fx - 4, y - 18, fx + bw * 0.5f + 4, y - 18, fx + bw * 0.5f, y); strokeColor(theme.second); strokeWidth(1.2f); stroke();
        }
        textAt(r.r() - 2, outY + 1, "OUT", kMono, 8.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
    }

    void drawBody() override
    {
        auto panel = [&](const Rect& r, const char* c) { strokeRect(r, theme.dim, 1.0f); caption(r.x + 12, r.y + 13, c); };
        const Family f = fam();
        for (int k = 0; k < 4; ++k)
        {
            const bool shown = f == kFamOpl ? true : (f == kFamOpll ? k < 2 : true);
            if (!shown) continue;
            char t[40];
            const bool carrier = isCarrier(k);
            std::snprintf(t, sizeof t, "OPERATOR %d  %s", k + 1, carrier ? "CARRIER" : "MODULATOR");
            panel(opR[k], t);
        }
        const bool four = f == kFamOpl && (chip() == kNkOpl3 || chip() == kYmOpl3) && (int)value(kOplMode) >= 2;
        if (f == kFamOpl && !four)
        {
            textAt(opR[2].x + opR[2].w * 0.5f + 240, opR[2].cy(), "", kLabel, 10.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE);
        }
        panel(glR, f == kFamOpl ? "CONNECTION" : (f == kFamOpll ? "INSTRUMENT" : (f == kFamOpn ? "ALGORITHM" : "ALGORITHM · LFO")));
        panel(voiceR, "VOICE");
        drawRoute(routeR);
        // the channels: each of the chip's voices, lit while held, half lit while releasing
        panel(chanR, "CHANNELS");
        const int nv = plug ? plug->engine.channels() : 0;
        for (int v = 0; v < nv && v < 18; ++v)
        {
            const float w = 22, x = chanR.x + 110 + v * (w + 4), y = chanR.y + 12;
            const int s = plug ? plug->engine.voiceState(v) : 0;
            const Rect b(x, y, w, 20);
            fillRect(b, s == 1 ? theme.neon : theme.bg);
            if (s == 2) fillRect(Rect(x, y + 10, w, 10), pump::withAlpha(theme.neon, 0.45f));
            strokeRect(b, theme.ink, 1.0f);
            if (s) { char t[8]; std::snprintf(t, sizeof t, "%d", plug->engine.voiceNote(v)); textAt(b.cx(), b.cy() + 0.5f, t, kMono, 8.0f, theme.ink, ALIGN_CENTER | ALIGN_MIDDLE); }
        }
        screenBox(scopeR);
        textAt(scopeR.r() - 8, scopeR.y + 10, "OUTPUT", kLabel, 9.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE, 1.0f);
        drawWaveOverlay(overlay, scopeR, 1024, 0.40f);
        if (plug && !plug->engine.chipOk())
        {
            const std::string m = libMessage();
            textAt(chanR.x + 12, chanR.b() + 2, "", kLabel, 10.0f, theme.red, ALIGN_LEFT | ALIGN_MIDDLE);
            fillRect(Rect(routeR.x, routeR.b() - 28, routeR.w, 26), theme.bg);
            textAt(routeR.x + 4, routeR.b() - 15, m, kLabel, 9.0f, theme.red, ALIGN_LEFT | ALIGN_MIDDLE);
        }
        keyboard.draw(*this);
    }
    std::string libMessage() const
    {
        const int c = chip();
        if (!isNuked(c)) return "";
        const char* nm = c == kNkOpl3 ? "opl3" : (c == kNkOpn2 ? "opn2" : "opm");
        const NukedLib& L = nukedLib(nm);
        return L.loaded ? std::string("") : ("NUKED LIBRARY MISSING: " + nukedFileName(nm));
    }
    bool isCarrier(int k) const
    {
        const Family f = fam();
        if (f == kFamOpl) { const int mode = (int)value(kOplMode); const bool four = chip() == kNkOpl3 || chip() == kYmOpl3; return routeOf(f, (!four && mode > 1) ? 0 : mode).out[k] != 0; }
        if (f == kFamOpll) return k == 1;
        return routeOf(f, f == kFamOpn ? (int)value(kOpnAlg) : (int)value(kOpmAlg)).out[k] != 0;
    }

    bool bodyMouseDown(float x, float y, int button, uint, bool) override
    {
        if (button != kMouseButtonLeft) return false;
        if (keyboard.mouseDown(x, y)) { kbDown = true; return true; }
        return false;
    }
    void bodyMouseDrag(float x, float y, uint) override { if (kbDown) keyboard.mouseDrag(x, y); }
    void bodyMouseUp(float, float) override { if (kbDown) { keyboard.mouseUp(); kbDown = false; } }
    void bodyHover(float x, float y) override
    {
        if (routeR.contains(x, y)) setStatus("How the operators connect: modulators (outlined) feed carriers (filled), which reach the output; the curve on 1 is its feedback");
        else if (chanR.contains(x, y)) setStatus("The chip's channels: lit while a note is held, half lit while it releases. At the limit the oldest note is stolen");
        else if (scopeR.contains(x, y)) setStatus("The output (after the chip's DAC and the sinc resampler)");
        else if (keyboard.r.contains(x, y)) setStatus("Play CHIP");
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return { { "CHIP", "one chip per instance; the page changes with its family (OPL, OPLL, OPN, OPM)" }, { "PATCH", "one patch for every channel of the chip, as on the hardware" },
                 { "LFO", "the chip's LFO is shared by all voices" }, { "NUKED", "the three Nuked chips load their own library next to the plugin" } };
    }
    std::string footerInfo() override
    {
        char b[160];
        const ChipInfo& ci = chipInfo(chip());
        std::snprintf(b, sizeof b, "%s   %d / %d VOICES   %.1f kHz CHIP RATE", ci.tag, plug ? plug->engine.voicesNow() : 0, plug ? plug->engine.channels() : 0, ci.rate / 1000.0);
        return b;
    }

private:
    PluginChip* plug = nullptr;
    WaveOverlay overlay;
    MenuButton* chipMenu; Segmented* dacSeg; Button* softBtn;
    std::vector<Control*> opl[4], opn[4], opm[4], gl[4], voiceCtl;
    Rect opR[4], glR, voiceR, routeR, chanR, scopeR;
    KeyboardUI keyboard;
    bool kbDown = false;
    int lastChip = -1, lastMode = -1, lastInst = -1;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIChip)
};

UI* createUI() { return new UIChip(); }

END_NAMESPACE_DISTRHO
