// pump SUB: interface. The screen: the detector band and the sub that is generated from it, two thin plain lines over one
// another (the band in ink, the sub in the complementary colour), held still on a rising zero crossing of the sub, with the
// envelope and the gate threshold along the bottom. Beside it: the note the sub is playing (large, with its frequency, and the
// input's own pitch), the gate / hit indicator, MODE and OCTAVE, and the output level. Below: DETECT (the band, the envelope,
// the gate), the generator of the mode (DIVIDE: shape; TRACK: shape, glide; HIT: note, punch, punch time, decay) and the
// output (drive, tone, sub and dry levels, dry low cut).
#include "ui/PumpUI.hpp"
#include "PluginSub.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::sub;

class UISub : public PumpUI {
public:
    UISub() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::sub(), "SUB", 820, 440, kBypass)
    {
        modeSeg = addSegmented(kMode, { "DIVIDE", "TRACK", "HIT" });
        modeSeg->vertical = true;
        modeSeg->tip = "Mode: DIVIDE = analog-style octave divider (gritty), TRACK = clean pitch-tracked sine, HIT = a thump for every kick   (keys 1-3)";
        octSeg = addSegmented(kOctave, { "-1", "-2", "BOTH" });
        octSeg->vertical = true;
        octSeg->tip = "Octave below the input (DIVIDE and TRACK): one, two, or both mixed   (keys 4-6)";

        loDial = addDial(kRangeLo, "LOW");
        loDial->tip = "Detector band, low edge (12 dB/oct): the bass the sub listens to";
        hiDial = addDial(kRangeHi, "HIGH");
        hiDial->tip = "Detector band, high edge (24 dB/oct): keep it just above the fundamentals you want to follow";
        atkDial = addDial(kAttack, "ATTACK");
        atkDial->tip = "Envelope attack: how fast the sub's level follows the band coming up";
        relDial = addDial(kRelease, "RELEASE");
        relDial->tip = "Envelope release: how fast the sub's level follows the band going down";
        gateDial = addDial(kGate, "GATE");
        gateDial->tip = "Gate: below this level the sub fades out (OFF at the bottom). In HIT it is the quietest onset that triggers";
        loDial->tabGroup = hiDial->tabGroup = atkDial->tabGroup = relDial->tabGroup = gateDial->tabGroup = 1;

        for (int i = 0; i < 4; ++i) { gen[i] = addDial(kShape, "SHAPE"); gen[i]->tabGroup = 2; }

        driveRow = addRow(kDrive, "DRIVE");
        toneRow = addRow(kTone, "TONE");
        subRow = addRow(kSubLevel, "SUB", true);
        dryRow = addRow(kDryLevel, "DRY");
        cutRow = addRow(kDryLowCut, "DRY CUT");
        for (SliderRow* s : { driveRow, toneRow, subRow, dryRow, cutRow }) { s->labelW = 60; s->valueW = 52; }
        driveRow->tip = "Drive: saturation on the sub only, level-compensated";
        toneRow->tip = "Tone: low-pass on the sub, 40-400 Hz";
        subRow->tip = "Sub level";
        dryRow->tip = "Dry level (OFF: only the sub is heard)";
        cutRow->tip = "Dry low cut: high-pass on the dry signal (OFF at the bottom), so the sub can replace the original low end";

        if (auto* p = static_cast<PluginSub*>(pluginPtr())) plug = p;
        bindControls();
    }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[32];
        switch (i)
        {
        case kGate: if (!gateActive(v)) return "OFF"; break;
        case kDryLevel: if (!dryActive(v)) return "OFF"; break;
        case kDryLowCut: if (!dryLowCutActive(v)) return "OFF"; break;
        case kGlide: std::snprintf(b, sizeof b, "%.0f ms", v); return b;
        default: break;
        }
        return PumpUI::formatParam(i, v);
    }

    int mode() const { return pump::clampv((int)std::lround(value(kMode)), 0, kNumModes - 1); }

    // the generator's four dials follow the mode
    void bindControls()
    {
        static const int pDiv[4] = { kShape, -1, -1, -1 }, pTrk[4] = { kShape, kGlide, -1, -1 }, pHit[4] = { kNote, kPunch, kPunchTime, kDecay };
        static const char* const lDiv[4] = { "SHAPE", "", "", "" }, * const lTrk[4] = { "SHAPE", "GLIDE", "", "" }, * const lHit[4] = { "NOTE", "PUNCH", "PUNCH T", "DECAY" };
        const int m = mode();
        const int* ps = m == kHit ? pHit : (m == kTrack ? pTrk : pDiv);
        const char* const* ls = m == kHit ? lHit : (m == kTrack ? lTrk : lDiv);
        static const char* const tipDiv = "Shape: 0 = the raw square of the divider (all its grit), 100 = filtered to nearly a sine";
        static const char* const tipTrk = "Shape: 100 = a pure sine, 0 = a triangle (a few more harmonics, easier to hear on small speakers)";
        for (int i = 0; i < 4; ++i)
        {
            gen[i]->visible = ps[i] >= 0;
            if (ps[i] >= 0) { gen[i]->param = ps[i]; gen[i]->label = ls[i]; }
        }
        gen[0]->tip = m == kHit ? "Note of the thump (the pitch it settles on)" : (m == kTrack ? tipTrk : tipDiv);
        gen[1]->tip = m == kHit ? "Punch: how far above NOTE the pitch starts (up to 2.5 octaves), falling to it over PUNCH T" : "Glide: how fast the sub follows the tracked pitch (the last pitch is held through brief gaps)";
        gen[2]->tip = "Punch time: how long the pitch takes to fall to the note";
        gen[3]->tip = "Decay: the thump's level falls by 60 dB over this time";
        octSeg->enabled = m != kHit;
        gateDial->tip = m == kHit ? "Gate: the quietest onset that triggers a hit (OFF: any onset)" : "Gate: below this level the sub fades out (OFF at the bottom)";
    }
    void onParamChanged(int i, float) override { if (i == kMode) bindControls(); }
    void onPresetApplied() override { bindControls(); }

    void layout() override
    {
        scopeR = Rect(14, 56, 466, 204);
        readR = Rect(488, 56, 208, 204);
        modeP = Rect(704, 56, 84, 204);
        meterL = Rect(796, 56, 8, 204);
        meterR = Rect(806, 56, 8, 204);
        modeSeg->r = Rect(modeP.x + 4, modeP.y + 22, modeP.w - 8, 3 * 26.0f);
        octSeg->r = Rect(modeP.x + 4, modeP.y + 124, modeP.w - 8, 3 * 26.0f);
        const float y0 = 270, h = 144;
        detP = Rect(14, y0, 316, h);
        genP = Rect(338, y0, 256, h);
        outP = Rect(602, y0, 212, h);
        const float dy = y0 + 32;
        Dial* dd[5] = { loDial, hiDial, atkDial, relDial, gateDial };
        for (int i = 0; i < 5; ++i) dd[i]->r = Rect(detP.x + 8 + 60.0f * (float)i, dy, 60, Dial::heightFor(Dial::Medium));
        for (int i = 0; i < 4; ++i) gen[i]->r = Rect(genP.x + 8 + 60.0f * (float)i, dy, 60, Dial::heightFor(Dial::Medium));
        SliderRow* rr[5] = { driveRow, toneRow, subRow, dryRow, cutRow };
        for (int i = 0; i < 5; ++i) rr[i]->r = Rect(outP.x + 10, y0 + 30 + 22.0f * (float)i, outP.w - 20, 20);
    }

    void tick(float dt) override
    {
        if (!plug) return;
        Engine& e = plug->engine;
        outMeter.tick(plug->outPeak, dt);
        // both rings are written together, so one read end keeps the two lines aligned in time
        const uint32_t end = e.detRing.smoothPosition();
        float dpk = 0.0f, spk = 0.0f;
        for (int i = 0; i < kN; ++i)
        {
            det[i] = e.detRing.at(end - (uint32_t)kN + (uint32_t)i);
            sub[i] = e.subRing.at(end - (uint32_t)kN + (uint32_t)i);
        }
        for (int i = kN - kWin; i < kN; ++i) { dpk = std::max(dpk, std::fabs(det[i])); spk = std::max(spk, std::fabs(sub[i])); }
        // hold the picture still: start on a rising zero crossing of the sub (the band when the sub is silent)
        const float* ref = spk > 2e-3f ? sub : det;
        start = kN - kWin;
        for (int i = kN - kWin; i > kN - kWin - 2048 && i > 1; --i) if (ref[i - 1] < 0.0f && ref[i] >= 0.0f) { start = i; break; }
        auto follow = [&](float& sc, float pk) {
            const float want = 1.0f / std::max(pk, 1e-3f);
            sc = want < sc ? want : sc + (want - sc) * std::min(1.0f, dt * 3.0f);
        };
        follow(detScale, dpk); follow(subScale, spk);
        detShow += ((dpk > 3e-4f ? 1.0f : 0.0f) - detShow) * std::min(1.0f, dt * 8.0f);
        subShow += ((spk > 3e-4f ? 1.0f : 0.0f) - subShow) * std::min(1.0f, dt * 8.0f);
        envDb = e.envDb.load(std::memory_order_relaxed);
        const float g = e.gateState.load(std::memory_order_relaxed);
        gateShow = std::max(g, gateShow * std::exp(-dt / (mode() == kHit ? 0.25f : 0.05f)));
        const float hz = e.subHz.load(std::memory_order_relaxed);
        inHz = e.trackedHz.load(std::memory_order_relaxed);
        if (hz > 5.0f)
        {
            lastHz = lastHz > 0.0f ? std::exp(std::log(lastHz) + (std::log(hz) - std::log(lastHz)) * std::min(1.0f, dt * 25.0f)) : hz;
            alive = std::min(1.0f, alive + dt * 12.0f);
        }
        else alive = std::max(0.0f, alive - dt * 3.0f);
        const uint32_t h = e.hits.load(std::memory_order_relaxed);
        if (h != hitsSeen) { hitsSeen = h; hitFlash = 1.0f; }
        hitFlash = std::max(0.0f, hitFlash - dt * 5.0f);
    }

    void drawBody() override
    {
        drawScope();
        drawReadout();
        // mode and octave
        strokeRect(modeP, theme.dim, 1.0f);
        caption(modeP.x + 8, modeP.y + 14, "MODE");
        caption(modeP.x + 8, modeP.y + 112, "OCTAVE");
        drawOutMeter(outMeter, meterL, meterR);
        textAt(meterL.r() + 1, meterL.b() + 10, "OUT", kLabel, 9.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE, 0.8f);

        strokeRect(detP, theme.dim, 1.0f);
        strokeRect(genP, theme.dim, 1.0f);
        strokeRect(outP, theme.dim, 1.0f);
        caption(detP.x + 12, detP.y + 16, "DETECT");
        static const char* const names[3] = { "DIVIDE", "TRACK", "HIT" };
        caption(genP.x + 12, genP.y + 16, names[mode()]);
        caption(outP.x + 12, outP.y + 16, "OUTPUT");
        const int m = mode();
        if (m != kHit)
        {
            // the free dials' room: what this mode does
            const float tx = genP.x + 12.0f + 60.0f * (m == kDivide ? 1.0f : 2.0f) + 8.0f;
            const char* const dv[4] = { "A FLIP-FLOP DIVIDER:", "zero crossings of the band", "toggle a square at 1/2 (1/4)", "the pitch. Rough, by design." };
            const char* const tr[4] = { "A PITCH TRACKER:", "a clean sine at the", "pitch in the band; it", "holds it through gaps." };
            for (int i = 0; i < 4; ++i)
                textAt(tx, genP.y + 58 + 16.0f * (float)i, (m == kDivide ? dv : tr)[i], kLabel, 9.5f, i == 0 ? theme.ink : theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.3f);
        }
    }

    // ---- the screen ----
    void drawScope()
    {
        const Rect& r = scopeR;
        screenBox(r);
        const Rect p(r.x + 10, r.y + 28, r.w - 20, r.h - 62);
        // the zero line and a faint grid
        for (int k = 1; k < 8; ++k) line(p.x + p.w * (float)k / 8.0f, p.y, p.x + p.w * (float)k / 8.0f, p.b(), theme.grid, 1.0f);
        line(p.x, p.cy(), p.r(), p.cy(), withAlpha2(theme.ink, 0.30f), 1.0f);
        line(p.x, p.y, p.r(), p.y, theme.grid, 1.0f);
        line(p.x, p.b(), p.r(), p.b(), theme.grid, 1.0f);
        save();
        scissor(p.x, p.y - 2, p.w, p.h + 4);
        auto trace = [&](const float* w, float scale, float show, const Color& c, float width) {
            if (show < 0.02f) return;
            const int step = std::max(1, kWin / std::max(64, (int)p.w));
            beginPath();
            for (int i = 0; i < kWin; i += step)
            {
                const float x = p.x + p.w * (float)i / (float)(kWin - 1);
                const float y = p.cy() - pump::clampv(w[start + i] * scale, -1.1f, 1.1f) * p.h * 0.46f;
                if (i == 0) moveTo(x, y); else lineTo(x, y);
            }
            lineJoin(ROUND); lineCap(ROUND);
            strokeColor(withAlpha2(c, show)); strokeWidth(width); stroke();
        };
        trace(det, detScale, detShow, theme.ink, 1.3f);
        trace(sub, subScale, subShow, theme.second, 1.6f);
        restore();
        // the legend
        caption(r.x + 10, r.y + 14, "DETECTOR");
        line(r.x + 80, r.y + 14, r.x + 100, r.y + 14, theme.ink, 1.5f);
        caption(r.x + 118, r.y + 14, "SUB");
        line(r.x + 146, r.y + 14, r.x + 166, r.y + 14, theme.second, 1.8f);
        char t[96];
        std::snprintf(t, sizeof t, "BAND %s - %s", formatParam(kRangeLo, std::min(value(kRangeLo), value(kRangeHi) / 1.25f)).c_str(), formatParam(kRangeHi, value(kRangeHi)).c_str());
        textAt(r.r() - 10, r.y + 14, t, kMono, 10.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
        // the envelope with the gate threshold, along the bottom
        const Rect eb(r.x + 10, r.b() - 22, r.w - 120, 8);
        const float dbMin = -80.0f, dbMax = 0.0f;
        auto X = [&](float db) { return eb.x + eb.w * pump::clampv((db - dbMin) / (dbMax - dbMin), 0.0f, 1.0f); };
        fillRect(eb, withAlpha2(theme.ink, 0.10f));
        fillRect(Rect(eb.x, eb.y, X(envDb) - eb.x, eb.h), withAlpha2(theme.neon, 0.9f));
        strokeRect(eb, theme.ink, 1.0f);
        const float gdb = value(kGate);
        if (gateActive(gdb)) { line(X(gdb), eb.y - 3, X(gdb), eb.b() + 3, theme.second, 2.0f); }
        textAt(eb.r() + 10, eb.cy(), "ENV", kLabel, 9.0f, theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.8f);
        std::snprintf(t, sizeof t, "%.0f dB", std::max(envDb, -99.0f));
        textAt(r.r() - 10, eb.cy(), t, kMono, 10.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
    }

    // ---- the note the sub plays ----
    static std::string noteText(float hz, float* cents)
    {
        char b[16];
        const double midi = pump::pitch::hzToMidi((double)hz);
        const int n = (int)std::lround(midi);
        if (cents) *cents = (float)((midi - n) * 100.0);
        return pump::pitch::noteName(n, b, sizeof b);
    }
    void drawReadout()
    {
        const Rect& r = readR;
        screenBox(r);
        const int m = mode();
        caption(r.x + 10, r.y + 14, "SUB PLAYS");
        char t[64];
        const int oct = m == kHit ? 0 : (value(kOctave) < 0.5f ? 1 : (value(kOctave) < 1.5f ? 2 : 3));
        if (m == kHit) std::snprintf(t, sizeof t, "HIT");
        else std::snprintf(t, sizeof t, "%s  %s", m == kDivide ? "DIVIDE" : "TRACK", oct == 1 ? "-1" : (oct == 2 ? "-2" : "-1 + -2"));
        textAt(r.r() - 10, r.y + 14, t, kMono, 10.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
        // the note, big
        const float a = 0.18f + 0.82f * alive;
        float cents = 0.0f;
        const bool have = lastHz > 0.0f;
        const std::string nn = have ? noteText(lastHz, &cents) : std::string("--");
        textAt(r.cx(), r.y + 82, nn, kBold, 74.0f, withAlpha2(theme.ink, a), ALIGN_CENTER | ALIGN_MIDDLE, 1.0f);
        std::snprintf(t, sizeof t, have ? "%.1f Hz" : "-- Hz", lastHz);
        textAt(r.cx(), r.y + 132, t, kMono, 22.0f, withAlpha2(theme.ink, a), ALIGN_CENTER | ALIGN_MIDDLE);
        if (have) std::snprintf(t, sizeof t, "%+.0f CENTS", cents); else t[0] = 0;
        textAt(r.cx(), r.y + 152, t, kMono, 9.5f, withAlpha2(theme.ink2, a), ALIGN_CENTER | ALIGN_MIDDLE);
        // the input's own pitch
        if (m != kHit)
        {
            if (inHz > 5.0f) { float c2; std::snprintf(t, sizeof t, "INPUT  %s  %.1f Hz", noteText(inHz, &c2).c_str(), inHz); }
            else std::snprintf(t, sizeof t, "INPUT  NO PITCH");
        }
        else std::snprintf(t, sizeof t, "NOTE  %s", formatParam(kNote, value(kNote)).c_str());
        textAt(r.cx(), r.y + 170, t, kMono, 10.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE);
        // the gate / trigger lamp
        const Rect g(r.x + 10, r.b() - 28, r.w - 20, 20);
        const float lit = m == kHit ? std::max(hitFlash, gateShow * 0.6f) : gateShow;
        fillRect(g, withAlpha2(theme.neon, 0.10f + 0.90f * pump::clampv(lit, 0.0f, 1.0f)));
        strokeRect(g, theme.ink, 1.5f);
        const char* label = m == kHit ? (hitFlash > 0.1f ? "HIT" : "WAITING") : (gateShow > 0.5f ? "GATE OPEN" : (gateShow > 0.02f ? "FADING" : "GATE CLOSED"));
        textAt(g.cx(), g.cy(), label, kLabel, 11.0f, theme.dark && lit < 0.5f ? theme.ink : theme.neonInk, ALIGN_CENTER | ALIGN_MIDDLE, 2.0f);
    }

    void bodyHover(float x, float y) override
    {
        if (scopeR.contains(x, y)) setStatus("The detector band (ink) and the sub made from it (colour), held on a rising zero crossing of the sub. Along the bottom: the envelope and the gate");
        else if (readR.contains(x, y)) setStatus("The note and frequency the sub is playing now (the lowest octave when BOTH), the pitch of the input, and the gate (HIT: the trigger)");
    }
    bool keyPress(uint key, uint mod) override
    {
        if (cmdKey(mod)) return false;
        if (key >= '1' && key <= '3') { setParamGesture(kMode, (float)(key - '1')); return true; }
        if (key >= '4' && key <= '6') { if (mode() != kHit) setParamGesture(kOctave, (float)(key - '4')); return true; }
        return false;
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return {
            { "1 / 2 / 3", "mode: DIVIDE, TRACK, HIT" },
            { "4 / 5 / 6", "octave: -1, -2, both (DIVIDE and TRACK)" },
            { "DRY at OFF", "hear only the sub; with DRY CUT the sub replaces the original low end" },
        };
    }
    std::string footerInfo() override
    {
        char buf[128];
        const float effLo = std::min(value(kRangeLo), value(kRangeHi) / 1.25f);   // as the engine and the scope read it
        std::snprintf(buf, sizeof buf, "RANGE %s - %s   %s   LATENCY 0 MS", formatParam(kRangeLo, effLo).c_str(), formatParam(kRangeHi, value(kRangeHi)).c_str(),
                      mode() == kHit ? "HIT" : (value(kGate) > kGateOff + 0.05f ? ("GATE " + formatParam(kGate, value(kGate))).c_str() : "GATE OFF"));
        std::string s = buf;
        for (char& ch : s) ch = (char)std::toupper((unsigned char)ch);
        return s;
    }

private:
    static constexpr int kN = 8192, kWin = 4096;
    PluginSub* plug = nullptr;
    Rect scopeR, readR, modeP, meterL, meterR, detP, genP, outP;
    OutMeter outMeter;
    float det[kN] = {}, sub[kN] = {};
    int start = kN - kWin;
    float detScale = 1.0f, subScale = 1.0f, detShow = 0.0f, subShow = 0.0f;
    float envDb = -120.0f, gateShow = 0.0f, lastHz = 0.0f, alive = 0.0f, inHz = 0.0f, hitFlash = 0.0f;
    uint32_t hitsSeen = 0;

    Segmented *modeSeg, *octSeg;
    Dial *loDial, *hiDial, *atkDial, *relDial, *gateDial, *gen[4];
    SliderRow *driveRow, *toneRow, *subRow, *dryRow, *cutRow;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UISub)
};

UI* createUI() { return new UISub(); }

END_NAMESPACE_DISTRHO
