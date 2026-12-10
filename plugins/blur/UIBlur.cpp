// pump BLUR: interface. The screen: the delay of every frequency (time down, frequency across, one thin line for the left
// channel, a fainter one for the right when WIDTH spreads them), the loop gain across frequency (dashed), over a live waterfall of
// the wet signal (newest at the top). Drag it: up/down = TIME, left/right = the SHAPE's amount; the wheel = FEEDBACK. Right of
// it: FREEZE, SHAPE, PHASE, the range's OUTSIDE and the FFT size. Below: the delay (TIME / DIVISION, the shape's amount, WIDTH,
// SYNC, RESEED), the feedback loop (FEEDBACK, FB TILT, DAMP, SHIFT, BLUR), the range (LOW, HIGH) and the output.
#include "ui/PumpUI.hpp"
#include "PluginBlur.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::blur;

class UIBlur : public PumpUI {
public:
    UIBlur() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::blur(), "BLUR", 888, 404, kBypass)
    {
        freezeBtn = addToggle(kFreeze, "FREEZE");
        freezeBtn->tip = "Freeze: hold the delay lines, endless (the loop gain goes to 1 and the input stops; a short fade)  (F)";
        shapeSeg = addSegmented(kShape, { "FLAT", "TILT", "SCAT", "STEP", "ZIG" });
        shapeSeg->tip = "Shape: how the delay is spread across frequency: flat, tilt (lows or highs later), scatter (a random time per bin), steps (bands with stepped times), zigzag   (keys 1-5)";
        phaseSeg = addSegmented(kPhase, { "KEEP", "DRIFT", "RANDOM" });
        phaseSeg->tip = "Phase of the repeats: keep, drift (wandering) or random (a new phase every pass: washy, dreamy)   (P)";
        outsideSeg = addSegmented(kOutside, { "PASS", "MUTE" });
        outsideSeg->tip = "Outside the LOW-HIGH range: the signal passes (aligned with the dry) or is muted   (O)";
        fftSeg = addSegmented(kFftSize, { "512", "1K", "2K", "4K", "8K" });
        fftSeg->tip = "FFT size: small = tight in time and gritty, big = fine in pitch and smeared. Switching fades out and in; the latency is the size";

        timeDial = addDial(kTime, "TIME", Dial::Small);
        amountDial = addDial(kTilt, "AMOUNT", Dial::Small);
        widthDial = addDial(kWidth, "WIDTH", Dial::Small);
        widthDial->tip = "Width: the right channel gets the mirrored curve and a longer time, the left a shorter one (0 = both alike)";
        timeDial->tabGroup = amountDial->tabGroup = widthDial->tabGroup = 1;
        syncBtn = addToggle(kSync, "SYNC");
        syncBtn->small = true;
        syncBtn->tip = "Sync: TIME is a note division of the host tempo (120 BPM without a host tempo; at most 4 s)  (S)";
        reseedBtn = addButton("RESEED", [this]() { reseed(); });
        reseedBtn->small = true;
        reseedBtn->tip = "Reseed: new random delays for SCATTER (the seed is saved with the session)  (R)";

        fbDial = addDial(kFeedback, "FEEDBACK", Dial::Small);
        fbDial->tip = "Feedback: how much of the repeats is fed back, 0-110 %. Above 100 the loop soft-limits per bin and as a whole: it self-oscillates but stays bounded";
        fbTiltDial = addDial(kFbTilt, "FB TILT", Dial::Small, true);
        fbTiltDial->tip = "Feedback tilt: + the highs ring longer than the lows, - the highs die sooner";
        dampDial = addDial(kDamp, "DAMP", Dial::Small);
        dampDial->tip = "Damp: a low-pass in the loop, every repeat loses more of its highs";
        shiftDial = addDial(kShift, "SHIFT", Dial::Small, true);
        shiftDial->tip = "Shift: the repeats' bins move up or down in semitones every pass (a phase vocoder in the loop), so they climb or fall";
        blurDial = addDial(kBlur, "BLUR", Dial::Small);
        blurDial->tip = "Blur: smears the repeats' magnitudes across time in the loop";
        fbDial->tabGroup = fbTiltDial->tabGroup = dampDial->tabGroup = shiftDial->tabGroup = blurDial->tabGroup = 2;

        lowDial = addDial(kLow, "LOW", Dial::Small);
        lowDial->tip = "Low: the delay only works above this frequency";
        highDial = addDial(kHigh, "HIGH", Dial::Small);
        highDial->tip = "High: the delay only works below this frequency";
        lowDial->tabGroup = highDial->tabGroup = 3;

        mixDial = addDial(kMix, "MIX", Dial::Small);
        mixDial->tip = "Mix: the dry signal is delayed to line up with the wet one (the FFT size, reported as latency)";
        outDial = addDial(kOutGain, "OUTPUT", Dial::Small, true);
        outDial->tip = "Output gain";
        mixDial->tabGroup = outDial->tabGroup = 4;

        for (int g = 0; g < kGrid; ++g) { dly[0][g] = dly[1][g] = 0.0f; fbc[g] = 0.0f; }
        for (auto& v : hist) v = -120.0f;
        if (auto* p = static_cast<PluginBlur*>(pluginPtr())) plug = p;
        bindControls();
    }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[32];
        switch (i)
        {
        case kTime:
            if (v >= 1000.0f) std::snprintf(b, sizeof b, v < 9950.0f ? "%.2f s" : "%.1f s", v / 1000.0f);
            else std::snprintf(b, sizeof b, "%.0f ms", v);
            return b;
        case kTilt: case kFbTilt:
            if (std::fabs(v) < 0.5f) return i == kTilt ? "FLAT" : "OFF";
            std::snprintf(b, sizeof b, "%+.0f %%", v); return b;
        case kShift: if (std::fabs(v) < 0.05f) return "OFF"; std::snprintf(b, sizeof b, "%+.1f st", v); return b;
        case kBlur: case kDamp: if (v < 0.5f) return "OFF"; break;
        case kFeedback: std::snprintf(b, sizeof b, "%.0f %%", v); return b;
        case kLow: if (v <= kLowMin + 0.5f) return "OPEN"; break;
        case kHigh: if (v >= kHighMax - 0.5f) return "OPEN"; break;
        case kFftSize: std::snprintf(b, sizeof b, "%d", sizeFor(rate(), (int)std::lround(v))); return b;
        default: break;
        }
        return PumpUI::formatParam(i, v);
    }

    // SYNC turns TIME into a note division; the AMOUNT dial follows the SHAPE
    void bindControls()
    {
        const bool sync = value(kSync) >= 0.5f;
        timeDial->param = sync ? kDivision : kTime;
        timeDial->label = sync ? "DIVISION" : "TIME";
        timeDial->tip = sync ? "Division: the longest delay is this note at the host tempo (straight, dotted, triplet), at most 4 s"
                             : "Time: the longest delay, 10 ms - 4 s. Delays are whole hops of the FFT (a quarter of its size): changes glide";
        const int shape = (int)std::lround(value(kShape));
        static const int ps[kNumShapes] = { kTilt, kTilt, kScatter, kSteps, kZigzag };
        static const char* const names[kNumShapes] = { "AMOUNT", "TILT", "SCATTER", "STEPS", "ZIGZAG" };
        static const char* const tips[kNumShapes] = {
            "Flat: every bin gets TIME (no amount)",
            "Tilt: + highs are later than lows, - lows later than highs (drag the screen left/right)",
            "Scatter: how far each bin's own random delay is spread (drag the screen left/right)",
            "Steps: the number of bands with stepped times (drag the screen left/right)",
            "Zigzag: the teeth of the triangle across frequency (drag the screen left/right)" };
        amountDial->param = ps[shape];
        amountDial->label = names[shape];
        amountDial->tip = tips[shape];
        amountDial->enabled = shape != kFlat;
        amountDial->bipolar = shape == kTiltShape;
        reseedBtn->enabled = shape == kScatterShape;
    }
    void onParamChanged(int, float) override { bindControls(); }
    void onPresetApplied() override { bindControls(); }

    void layout() override
    {
        screenR = Rect(14, 54, 626, 214);
        meterL = Rect(862, 54, 9, 214);
        meterR = Rect(873, 54, 9, 214);
        const float cx = 654, cw = 198;
        freezeBtn->r = Rect(cx, 54, cw, 36);
        shapeCapY = 101; shapeSeg->r = Rect(cx, 108, cw, 24);
        phaseCapY = 145; phaseSeg->r = Rect(cx, 152, cw, 24);
        outsideCapY = 189; outsideSeg->r = Rect(cx, 196, cw, 24);
        fftCapY = 233; fftSeg->r = Rect(cx, 240, cw, 24);

        const float y0 = 276, dy = y0 + 22, dh = Dial::heightFor(Dial::Small);
        delayPanel = Rect(14, y0, 252, 100);
        timeDial->r = Rect(20, dy, 56, dh); amountDial->r = Rect(80, dy, 56, dh); widthDial->r = Rect(140, dy, 56, dh);
        syncBtn->r = Rect(204, y0 + 30, 56, 22);
        reseedBtn->r = Rect(204, y0 + 58, 56, 22);
        loopPanel = Rect(274, y0, 312, 100);
        Dial* ld[5] = { fbDial, fbTiltDial, dampDial, shiftDial, blurDial };
        for (int i = 0; i < 5; ++i) ld[i]->r = Rect(280.0f + 60.0f * (float)i, dy, 56, dh);
        rangePanel = Rect(594, y0, 126, 100);
        lowDial->r = Rect(599, dy, 56, dh); highDial->r = Rect(659, dy, 56, dh);
        outPanel = Rect(728, y0, 124, 100);
        mixDial->r = Rect(733, dy, 56, dh); outDial->r = Rect(793, dy, 56, dh);
    }

    double rate() const { return plug && plug->getSampleRate() > 0.0 ? plug->getSampleRate() : 48000.0; }
    double latencyMs() const { return plug ? 1000.0 * plug->engine.latency() / rate() : 0.0; }
    double hopMs() const { return plug ? 1000.0 * plug->engine.hop() / rate() : 0.0; }

    void reseed()
    {
        if (!plug) return;
        plug->reseed();
        setStatus("New scatter seed");
    }

    void tick(float dt) override
    {
        if (!plug) return;
        outMeter.tick(plug->outPeak, dt);
        const Engine& e = plug->engine;
        const double sr = rate();
        if (sr != fftRate)
        {
            fftRate = sr;
            fftSeg->options.clear();
            for (int i = 0; i < kNumSizes; ++i) { const int n = sizeFor(sr, i); fftSeg->options.push_back(n >= 1024 ? std::to_string(n / 1024) + "K" : std::to_string(n)); }
        }
        const uint32_t v = e.dispVersion();
        if (v != lastVer)
        {
            lastVer = v;
            const float k = 0.5f;
            float mx = 0.0f;
            for (int g = 0; g < kGrid; ++g)
            {
                for (int c = 0; c < 2; ++c) { dly[c][g] += (e.dispDelay(c, g) - dly[c][g]) * k; mx = std::max(mx, dly[c][g]); }
                fbc[g] += (e.dispFeedback(g) - fbc[g]) * k;
            }
            // the waterfall: a new row on top
            std::memmove(hist + kGrid, hist, sizeof(float) * (size_t)kGrid * (size_t)(kRows - 1));
            for (int g = 0; g < kGrid; ++g) hist[g] = e.dispWet(g);
            histDirty = true;
            // the time axis: the next of 0.25 .. 4 s that holds the curve
            const float need = mx * 1.12f * 0.001f;
            float t = 0.25f;
            while (t < need && t < 4.0f) t *= 2.0f;
            axisTarget = t;
        }
        axisT += (axisTarget - axisT) * std::min(1.0f, dt * 6.0f);
        frozen = e.freezeNow();
        timeNow = e.timeNowMs();
    }

    // ---- the screen ----
    Color rampColor(float t) const
    {
        t = pump::clampv(t, 0.0f, 1.0f);
        return t < 0.6f ? pump::mixColor(theme.screen, theme.neon, t / 0.6f) : pump::mixColor(theme.neon, theme.ink, (t - 0.6f) / 0.4f);
    }
    void buildImage()
    {
        Color lut[256];
        for (int i = 0; i < 256; ++i) lut[i] = rampColor((float)i / 255.0f);
        for (int r = 0; r < kRows; ++r)
            for (int g = 0; g < kGrid; ++g)
            {
                const float db = hist[(size_t)r * kGrid + (size_t)g];
                const float t = pump::clampv((db + 90.0f) / 75.0f, 0.0f, 1.0f);
                const Color& c = lut[(int)(t * t * 255.0f)];
                uchar* p = &px[((size_t)r * kGrid + (size_t)g) * 4u];
                p[0] = (uchar)(c.red * 255.0f + 0.5f); p[1] = (uchar)(c.green * 255.0f + 0.5f); p[2] = (uchar)(c.blue * 255.0f + 0.5f); p[3] = 255;
            }
        if (!img.isValid()) img = createImageFromRGBA((uint)kGrid, (uint)kRows, px.data(), 0);
        else img.update(px.data());
    }

    float freqX(const Rect& p, double f) const { return p.x + (float)(gridPos(f) / (double)(kGrid - 1)) * p.w; }
    int topCell() const { return pump::clampv((int)std::lround(gridPos(rate() * 0.5)), 8, kGrid - 1); }

    void drawBody() override
    {
        drawScreen();
        drawOutMeter(outMeter, meterL, meterR);
        textAt(meterL.r() + 1, meterL.b() + 10, "OUT", kLabel, 9.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE, 0.8f);
        caption(shapeSeg->r.x, shapeCapY, "SHAPE");
        caption(phaseSeg->r.x, phaseCapY, "PHASE");
        caption(outsideSeg->r.x, outsideCapY, "OUTSIDE LOW-HIGH");
        caption(fftSeg->r.x, fftCapY, "FFT SIZE");
        char t[64];
        std::snprintf(t, sizeof t, "%.1f MS", latencyMs());
        textAt(fftSeg->r.r(), fftCapY, t, kMono, 9.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);

        strokeRect(delayPanel, theme.dim, 1.0f);
        strokeRect(loopPanel, theme.dim, 1.0f);
        strokeRect(rangePanel, theme.dim, 1.0f);
        strokeRect(outPanel, theme.dim, 1.0f);
        caption(delayPanel.x + 12, delayPanel.y + 12, "DELAY");
        caption(loopPanel.x + 12, loopPanel.y + 12, "FEEDBACK LOOP");
        caption(rangePanel.x + 12, rangePanel.y + 12, "RANGE");
        caption(outPanel.x + 12, outPanel.y + 12, "OUTPUT");
    }

    void drawScreen()
    {
        const Rect& r = screenR;
        screenBox(r);
        // the legend
        float lx = r.x + 10;
        auto key = [&](const char* s, int kind) {
            if (kind == 0) { fillRect(Rect(lx, r.y + 11, 14, 2), theme.second); }
            else if (kind == 1) { for (int i = 0; i < 3; ++i) fillRect(Rect(lx + (float)i * 5.0f, r.y + 11, 3, 2), theme.second); }
            else { for (int i = 0; i < 14; ++i) fillRect(Rect(lx + (float)i, r.y + 7, 1, 10), rampColor((float)i / 13.0f)); }
            textAt(lx + 20, r.y + 12, s, kLabel, 9.5f, theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.8f);
            lx += 26 + textWidth(s, kLabel, 9.5f) + 8;
        };
        key("DELAY", 0);
        key("LOOP GAIN", 1);
        key("WET", 2);
        char t[96];
        const bool sync = value(kSync) >= 0.5f;
        std::snprintf(t, sizeof t, "%s%.0f MS  HOP %.1f MS", sync ? "SYNC  " : "", timeNow, hopMs());
        textAt(r.r() - 10, r.y + 12, t, kMono, 10.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE, 0.5f);

        const Rect p(r.x + 40, r.y + 24, r.w - 40 - 40, r.h - 24 - 18);
        const int top = topCell();
        const float pw = p.w * (float)(kGrid - 1) / (float)top;   // (the grid reaches 24 kHz: the plot stops at Nyquist)
        auto X = [&](int i) { return p.x + (float)i / (float)(kGrid - 1) * pw; };
        const float T = std::max(0.1f, axisT) * 1000.0f;           // the axis in ms
        auto Y = [&](float ms) { return p.y + pump::clampv(ms / T, 0.0f, 1.0f) * p.h; };
        save();
        scissor(p.x, p.y, p.w, p.h);
        fillRect(p, theme.screen);
        // the waterfall: row 0 (now) at the top, every row ~25 ms
        if (histDirty || !img.isValid()) { buildImage(); histDirty = false; }
        if (img.isValid())
        {
            const float ih = p.h * (float)kRows * 0.025f / (T * 0.001f);
            const Paint pt = imagePattern(p.x, p.y, pw, ih, 0.0f, img, theme.dark ? 0.85f : 0.95f);
            beginPath(); rect(p.x, p.y, pw, std::min(ih, p.h)); fillPaint(pt); fill();
        }
        // grid: time and frequency
        for (int i = 1; i < 4; ++i) line(p.x, p.y + p.h * (float)i / 4.0f, p.r(), p.y + p.h * (float)i / 4.0f, theme.grid, 1.0f);
        for (double f : { 100.0, 1000.0, 10000.0 }) { const float x = freqX(Rect(p.x, p.y, pw, p.h), f); line(x, p.y, x, p.b(), theme.grid, 1.0f); }
        // the loop gain: dashed, 0 at the bottom, 120 % at the top
        {
            const float dash = 5.0f;
            float run = 0.0f; bool on = true; float px0 = 0, py0 = 0;
            for (int i = 0; i <= top; ++i)
            {
                const float x = X(i), y = p.b() - pump::clampv(fbc[i] / 1.2f, 0.0f, 1.0f) * p.h;
                if (i > 0)
                {
                    const float seg = std::hypot(x - px0, y - py0);
                    if (on) line(px0, py0, x, y, theme.second, 1.0f);
                    run += seg;
                    if (run >= dash) { run = 0.0f; on = !on; }
                }
                px0 = x; py0 = y;
            }
        }
        // the delay curves: the right channel fainter, only when WIDTH separates them
        if (value(kWidth) > 1.0f)
        {
            beginPath();
            for (int i = 0; i <= top; ++i) { if (i == 0) moveTo(X(i), Y(dly[1][i])); else lineTo(X(i), Y(dly[1][i])); }
            strokeColor(withAlpha2(theme.second, 0.5f)); strokeWidth(1.0f); lineJoin(ROUND); stroke();
        }
        beginPath();
        for (int i = 0; i <= top; ++i) { if (i == 0) moveTo(X(i), Y(dly[0][i])); else lineTo(X(i), Y(dly[0][i])); }
        strokeColor(theme.second); strokeWidth(1.6f); lineJoin(ROUND); stroke();
        restore();
        // scales: time on the left (down), the loop gain on the right
        for (int i = 0; i <= 4; ++i)
        {
            const float ms = T * (float)i / 4.0f;
            if (ms >= 1000.0f) std::snprintf(t, sizeof t, std::fmod(ms, 1000.0f) > 1.0f ? "%.1fs" : "%.0fs", ms * 0.001f); else std::snprintf(t, sizeof t, "%.0f", ms);
            textAt(p.x - 4, std::min(p.b() - 4, std::max(p.y + 4, p.y + p.h * (float)i / 4.0f)), t, kMono, 8.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
        }
        for (int i = 0; i <= 2; ++i)
        {
            std::snprintf(t, sizeof t, "%d", i * 50);
            textAt(p.r() + 4, p.b() - p.h * (float)i * 50.0f / 120.0f, t, kMono, 8.5f, theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE);
        }
        textAt(p.x - 4, p.y - 6, "MS", kLabel, 8.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE, 0.8f);
        textAt(p.r() + 4, p.y - 6, "FB %", kLabel, 8.5f, theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.8f);
        struct L { double f; const char* t; };
        for (const L& l : { L{ 50, "50" }, L{ 100, "100" }, L{ 200, "200" }, L{ 500, "500" }, L{ 1000, "1K" }, L{ 2000, "2K" }, L{ 5000, "5K" }, L{ 10000, "10K" }, L{ 20000, "20K" } })
            if (gridPos(l.f) <= (double)top) textAt(freqX(Rect(p.x, p.y, pw, p.h), l.f), r.b() - 8, l.t, kMono, 9.0f, theme.ink2, ALIGN_CENTER | ALIGN_MIDDLE);
        // the LOW-HIGH range: the part outside it is shaded
        const float lo = value(kLow), hi = value(kHigh);
        if (lo > kLowMin + 0.5f || hi < kHighMax - 0.5f)
        {
            save(); scissor(p.x, p.y, p.w, p.h);
            const float xl = freqX(Rect(p.x, p.y, pw, p.h), lo), xh = freqX(Rect(p.x, p.y, pw, p.h), hi);
            if (lo > kLowMin + 0.5f) fillRect(Rect(p.x, p.y, xl - p.x, p.h), withAlpha2(theme.bg, 0.55f));
            if (hi < kHighMax - 0.5f) fillRect(Rect(xh, p.y, p.r() - xh, p.h), withAlpha2(theme.bg, 0.55f));
            restore();
        }
        // frozen: a frame
        if (frozen > 0.01f) strokeRect(r.inset(1.5f), withAlpha2(theme.ink, frozen), 3.0f);
        plotR = p; plotW = pw;
    }

    // drag the screen: up/down = TIME, left/right = the shape's amount
    bool bodyMouseDown(float x, float y, int button, uint mod, bool dbl) override
    {
        if (!screenR.contains(x, y)) return false;
        const int ap = amountDial->param;
        if (dbl || cmdKey(mod))
        {
            beginGroup(); setParamGesture(kTime, spec(kTime).def); if (amountDial->enabled) setParamGesture(ap, spec(ap).def); endGroup();
            return false;
        }
        dragging_ = true; dragX = x; dragY = y; dragF = 1.0f; dragParam = ap;
        dragA = norm(kTime); dragB = norm(ap);
        beginEdit(kTime); if (amountDial->enabled) beginEdit(dragParam);
        return true;
    }
    void bodyMouseDrag(float x, float y, uint mod) override
    {
        if (!dragging_) return;
        const float f = (mod & kModifierShift) ? 0.15f : 1.0f;
        if (f != dragF) { dragF = f; dragX = x; dragY = y; dragA = norm(kTime); dragB = norm(dragParam); }
        if (value(kSync) < 0.5f) setParamNorm(kTime, dragA + (y - dragY) * 0.004f * f);
        if (amountDial->enabled) setParamNorm(dragParam, dragB + (x - dragX) * 0.003f * f);
        setStatus(paramStatus(kTime) + (amountDial->enabled ? "    " + paramStatus(dragParam) : std::string()));
    }
    void bodyMouseUp(float, float) override
    {
        if (!dragging_) return;
        if (amountDial->enabled) endEdit(dragParam);
        endEdit(kTime);
        dragging_ = false;
    }
    void bodyHover(float x, float y) override
    {
        if (screenR.contains(x, y)) setStatus("Drag the screen: up/down = time, left/right = the shape's amount (Shift = fine, double-click = reset; wheel = feedback)");
    }
    bool bodyScroll(float x, float y, float dy, uint mod) override
    {
        if (!screenR.contains(x, y)) return false;
        const float step = (mod & kModifierShift) ? 0.004f : 0.03f;
        beginEdit(kFeedback); setParamNorm(kFeedback, norm(kFeedback) + (dy > 0 ? step : -step)); endEdit(kFeedback);
        setStatus(paramStatus(kFeedback));
        return true;
    }
    bool keyPress(uint key, uint mod) override
    {
        if (cmdKey(mod)) return false;
        const uint k = key >= 'A' && key <= 'Z' ? key + 32 : key;
        if (k == 'f') { setParamGesture(kFreeze, value(kFreeze) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 's') { setParamGesture(kSync, value(kSync) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 'r') { reseed(); return true; }
        if (k == 'p') { setParamGesture(kPhase, (float)(((int)std::lround(value(kPhase)) + 1) % 3)); return true; }
        if (k == 'o') { setParamGesture(kOutside, value(kOutside) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k >= '1' && k <= '5') { setParamGesture(kShape, (float)(k - '1')); return true; }
        return false;
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return {
            { "Drag the screen", "up/down = time, left/right = the shape's amount (double-click resets both; wheel = feedback)" },
            { "FREEZE / F", "hold the delay lines, endless" },
            { "1-5", "shape: flat, tilt, scatter, steps, zigzag" },
            { "RESEED / R", "new random delays for scatter (saved with the session)" },
            { "S / P / O", "sync, phase (keep, drift, random), outside the range (pass, mute)" },
        };
    }
    std::string footerInfo() override
    {
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s   FFT %d   LATENCY %.1f MS", value(kFreeze) >= 0.5f ? "FROZEN" : "SPECTRAL DELAY",
                      sizeFor(rate(), (int)value(kFftSize)), latencyMs());
        return buf;
    }

private:
    static constexpr int kRows = 128;
    PluginBlur* plug = nullptr;
    Rect screenR, meterL, meterR, delayPanel, loopPanel, rangePanel, outPanel, plotR;
    float plotW = 0;
    OutMeter outMeter;
    float dly[2][kGrid], fbc[kGrid];
    float hist[(size_t)kRows * kGrid];
    std::vector<uchar> px = std::vector<uchar>((size_t)kRows * kGrid * 4u, 0);
    NanoImage img;
    bool histDirty = true, dragging_ = false;
    uint32_t lastVer = 0;
    float axisT = 0.5f, axisTarget = 0.5f, frozen = 0.0f, timeNow = 400.0f;
    float shapeCapY = 0, phaseCapY = 0, outsideCapY = 0, fftCapY = 0;
    double fftRate = 0.0;
    float dragX = 0, dragY = 0, dragA = 0, dragB = 0, dragF = 1.0f;
    int dragParam = kTilt;

    Button *freezeBtn, *syncBtn, *reseedBtn;
    Segmented *shapeSeg, *phaseSeg, *outsideSeg, *fftSeg;
    Dial *timeDial, *amountDial, *widthDial, *fbDial, *fbTiltDial, *dampDial, *shiftDial, *blurDial, *lowDial, *highDial, *mixDial, *outDial;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIBlur)
};

UI* createUI() { return new UIBlur(); }

END_NAMESPACE_DISTRHO
