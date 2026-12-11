// pump MIST: interface. The mist: a cloud of soft discs whose number follows DENSITY, whose size follows SCALE and
// whose glow follows the level of the wash, with the eight chorus voices as lines running from the input to where each
// voice sits in time (its delay, moving with the real modulation), placed across the field by SPREAD and fading in as
// DENSITY adds voices; the output as one thin line. Drag it: left/right = DECAY, up/down = DENSITY. NETWORK: the eight
// delay lines of the reverb, each as long as its delay and swaying with its own modulation. STEREO: the output's image
// and correlation. Below: the haze (decay, density, scale, spread, FREEZE), the movement (motion, SYNC and its division,
// disperse, resonance) and tone and output.
#include "ui/PumpUI.hpp"
#include "PluginMist.hpp"

START_NAMESPACE_DISTRHO

using namespace pump::mist;
using pump::kNoteNames;
using pump::kNumNotes;

class UIMist : public PumpUI {
public:
    UIMist() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::mist(), "MIST", 900, 448, kBypass)
    {
        decayDial = addDial(kDecay, "DECAY", Dial::Small);
        decayDial->tip = "Decay: how long the wash rings (time to -60 dB), from the chorus alone to INF (or drag the mist left/right)";
        densityDial = addDial(kDensity, "DENSITY", Dial::Small);
        densityDial->tip = "Density: sparse, airy chorus voices (two) to a dense bank (eight) and a thicker network (or drag the mist up/down)";
        scaleDial = addDial(kScale, "SCALE", Dial::Small);
        scaleDial->tip = "Scale: the size of the network, the delay lengths of the voices and the lines, from tight and tape-like to a huge hall (glides)";
        spreadDial = addDial(kSpread, "SPREAD", Dial::Small);
        spreadDial->tip = "Spread: stereo width. 0 = a mono wash, 100 = every voice and line placed apart and decorrelated";
        decayDial->tabGroup = densityDial->tabGroup = scaleDial->tabGroup = spreadDial->tabGroup = 1;
        freezeBtn = addToggle(kFreeze, "FREEZE");
        freezeBtn->small = true;
        freezeBtn->tip = "Freeze: close the input and hold the wash where it is (the chorus is muted while it holds)   (F)";

        motionDial = addDial(kMotion, "MOTION", Dial::Small);
        motionDial->tip = "Motion: the modulation, rate and depth together, from still to seasick (synced: the depth only)";
        disperseDial = addDial(kDisperse, "DISPERSE", Dial::Small);
        disperseDial->tip = "Disperse: the swept phaser stages and the long dispersive all-passes: chirpy, smeared, phasey";
        resDial = addDial(kResonance, "RESONANCE", Dial::Small, true);
        resDial->tip = "Resonance: regeneration around the chorus and the dispersion, for swirling resonant phasing (negative inverts)";
        motionDial->tabGroup = disperseDial->tabGroup = resDial->tabGroup = 2;
        syncBtn = addToggle(kSync, "SYNC");
        syncBtn->small = true;
        syncBtn->tip = "Sync: the modulation cycle is a note division of the host tempo and follows the song position   (S)";
        divMenu = addMenu(kDivision);
        divMenu->arrows = true;
        divMenu->tip = "Length of one modulation cycle when synced";

        toneDial = addDial(kTone, "TONE", Dial::Small, true);
        toneDial->tip = "Tone: a tilt of the wash and the darkness of the network's loop, dark to bright";
        lowDial = addDial(kLowCut, "LOW CUT", Dial::Small);
        lowDial->tip = "Low cut on the wash (12 dB/oct; 20 Hz only removes DC)";
        mixDial = addDial(kMix, "MIX", Dial::Small);
        mixDial->tip = "Mix: the dry signal stays at full level up to 50 %, the wash reaches full level at 50 %";
        outDial = addDial(kOutGain, "OUTPUT", Dial::Small, true);
        outDial->tip = "Output gain";
        toneDial->tabGroup = lowDial->tabGroup = mixDial->tabGroup = outDial->tabGroup = 3;

        if (auto* p = static_cast<PluginMist*>(pluginPtr())) plug = p;
        for (int k = 0; k < kClouds; ++k)
        {
            uint32_t h = 0x9E3779B1u * (uint32_t)(k + 1);
            auto rnd = [&]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return (float)(h & 0xFFFFFF) / 16777216.0f; };
            cx0[k] = rnd(); cy0[k] = rnd(); crad[k] = rnd(); cspd[k] = 0.5f + rnd(); cph[k] = rnd() * 6.2832f; cvis[k] = rnd();
        }
    }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[32];
        switch (i)
        {
        case kDecay:
            if (decayIsInf(v)) return "INF";
            if (v < 0.995f) std::snprintf(b, sizeof b, "%.0f ms", v * 1000.0f);
            else std::snprintf(b, sizeof b, v < 9.95f ? "%.2f s" : "%.1f s", v);
            return b;
        case kTone: case kResonance:
            if (std::fabs(v) < 0.5f) return "0%";
            std::snprintf(b, sizeof b, "%+.0f%%", v); return b;
        default: break;
        }
        return PumpUI::formatParam(i, v);
    }

    void layout() override
    {
        mistR = Rect(14, 58, 552, 232);
        netR = Rect(578, 58, 280, 112);
        stereoR = Rect(578, 178, 280, 112);
        meterL = Rect(866, 58, 9, 232);
        meterR = Rect(877, 58, 9, 232);
        const float y0 = 302, dy = y0 + 30;
        hazePanel = Rect(14, y0, 300, 112);
        motionPanel = Rect(322, y0, 252, 112);
        outPanel = Rect(582, y0, 304, 112);
        Dial* hd[4] = { decayDial, densityDial, scaleDial, spreadDial };
        for (int i = 0; i < 4; ++i) hd[i]->r = Rect(22.0f + 72.0f * (float)i, dy, 68, Dial::heightFor(Dial::Small));
        freezeBtn->r = Rect(hazePanel.r() - 66, y0 + 6, 56, 20);
        Dial* md[3] = { motionDial, disperseDial, resDial };
        for (int i = 0; i < 3; ++i) md[i]->r = Rect(332.0f + 76.0f * (float)i, dy, 68, Dial::heightFor(Dial::Small));
        syncBtn->r = Rect(motionPanel.r() - 166, y0 + 6, 46, 20);
        divMenu->r = Rect(motionPanel.r() - 114, y0 + 6, 104, 20);
        Dial* od[4] = { toneDial, lowDial, mixDial, outDial };
        for (int i = 0; i < 4; ++i) od[i]->r = Rect(590.0f + 74.0f * (float)i, dy, 68, Dial::heightFor(Dial::Small));
    }

    void tick(float dt) override
    {
        const bool sync = value(kSync) >= 0.5f;
        divMenu->enabled = sync;
        motionDial->tip = sync ? "Motion: the depth of the modulation (the rate is the division)" : "Motion: the modulation, rate and depth together, from still to seasick";
        if (!plug) return;
        outMeter.tick(plug->outPeak, dt);
        const Engine::Viz& z = plug->engine.viz;
        const float rate = z.rate.load(std::memory_order_relaxed);
        anim += dt * (0.25f + 0.55f * std::min(1.0f, rate * 0.6f));
        slow += dt;
        for (int v = 0; v < kVoices; ++v)
        {
            vMs[v] = z.voiceMs[v].load(std::memory_order_relaxed);
            vMod[v] = z.voiceMod[v].load(std::memory_order_relaxed);
            vLv[v] += (z.voiceLevel[v].load(std::memory_order_relaxed) - vLv[v]) * std::min(1.0f, dt * 8.0f);
            vPan[v] = z.voicePan[v].load(std::memory_order_relaxed);
        }
        for (int j = 0; j < kLines; ++j) { lMs[j] = z.lineMs[j].load(std::memory_order_relaxed); lMod[j] = z.lineMod[j].load(std::memory_order_relaxed); }
        send = z.send.load(std::memory_order_relaxed);
        frozen = z.freeze.load(std::memory_order_relaxed);
        t60 = z.t60.load(std::memory_order_relaxed);
        depthMs = z.depthMs.load(std::memory_order_relaxed);
        rateHz = rate;
        const float lv = pump::clampv((std::max(outMeter.lvl[0], outMeter.lvl[1]) + 54.0f) / 48.0f, 0.0f, 1.0f);
        glow += (lv - glow) * std::min(1.0f, dt * 2.5f);
        wave.capture(plug->outL, dt);
        const uint32_t end = plug->outL.smoothPosition();
        for (int i = 0; i < kGonioN; ++i)
        {
            const uint32_t idx = end - (uint32_t)kGonioN + (uint32_t)i;
            gl[i] = plug->outL.at(idx); gr[i] = plug->outR.at(idx);
        }
        double lr = 0, ll = 0, rr = 0;
        for (int i = 0; i < kGonioN; ++i) { lr += (double)gl[i] * gr[i]; ll += (double)gl[i] * gl[i]; rr += (double)gr[i] * gr[i]; }
        const float c = (ll > 1e-9 && rr > 1e-9) ? (float)(lr / std::sqrt(ll * rr)) : 1.0f;
        corr += (c - corr) * std::min(1.0f, dt * 6.0f);
    }

    void drawBody() override
    {
        drawMist();
        drawNetwork();
        drawStereo();
        drawOutMeter(outMeter, meterL, meterR);
        textAt(meterL.r() + 1, mistR.b() - 7, "OUT", kLabel, 9.0f, rd(), ALIGN_CENTER | ALIGN_MIDDLE, 0.8f);
        strokeRect(hazePanel, theme.dim, 1.0f);
        strokeRect(motionPanel, theme.dim, 1.0f);
        strokeRect(outPanel, theme.dim, 1.0f);
        caption(hazePanel.x + 12, hazePanel.y + 16, "HAZE");
        caption(motionPanel.x + 12, motionPanel.y + 16, "MOTION");
        caption(outPanel.x + 12, outPanel.y + 16, "TONE AND OUTPUT");
    }

    // ---- the mist ----
    void drawMist()
    {
        const Rect& r = mistR;
        screenBox(r);
        caption(r.x + 10, r.y + 14, "MIST");
        const float dens = value(kDensity) * 0.01f, scale = value(kScale) * 0.01f, spread = value(kSpread) * 0.01f;
        const float nAct = 2.0f + 6.0f * dens;
        char t[96];
        std::snprintf(t, sizeof t, "%.1f VOICES", nAct);
        textAt(r.r() - 10, r.y + 14, t, kLabel, 10.5f, rd(), ALIGN_RIGHT | ALIGN_MIDDLE, 0.8f);
        const Rect f(r.x + 6, r.y + 24, r.w - 12, r.h - 48);
        save();
        scissor(f.x, f.y, f.w, f.h);
        // the discs: more of them with DENSITY, larger with SCALE, brighter with the wash; they drift and breathe
        const int count = 8 + (int)(dens * (float)(kClouds - 8));
        const float hold = frozen;
        for (int k = 0; k < count; ++k)
        {
            const float sp = 0.006f + 0.014f * cspd[k];
            const float ph = cx0[k] + anim * sp * (k & 1 ? 1.0f : -0.6f);
            const float u = ph - std::floor(ph);
            const float rad = (12.0f + 46.0f * crad[k]) * (0.55f + 0.9f * scale);
            const float x = f.x - rad + (f.w + 2.0f * rad) * u;
            const float y = f.y + f.h * (0.12f + 0.76f * cy0[k]) + 7.0f * std::sin(anim * (0.5f + cspd[k]) + cph[k]);
            const float breathe = 0.6f + 0.4f * std::sin(anim * 0.8f * cspd[k] + cph[k] * 2.0f);
            const float a = (theme.dark ? 0.05f : 0.09f) * (0.35f + 1.3f * glow * (0.5f + 0.5f * cvis[k]) + 0.25f * hold) * breathe;
            beginPath(); circle(x, y, rad);
            fillColor(withAlpha2(k % 5 == 0 ? theme.second : theme.neon, std::min(0.4f, a)));
            fill();
        }
        // the voices: a line from the input (left) out to the voice's delay, wavering with the modulation
        const float maxMs = 62.0f;
        for (int v = 0; v < kVoices; ++v)
        {
            const float lv = vLv[v];
            if (lv < 0.02f) continue;
            const float baseY = f.cy() + vPan[v] * f.h * 0.38f + 0.0f;
            const float endX = f.x + 16.0f + (f.w - 40.0f) * pump::clampv(vMs[v] / maxMs, 0.0f, 1.0f);
            const float amp = 2.0f + 9.0f * pump::clampv(depthMs / 5.0f, 0.0f, 1.0f) * (0.4f + 0.6f * spread);
            const float yEnd = baseY + vMod[v] * 12.0f * (0.3f + 0.7f * spread);
            beginPath();
            const int seg = std::max(8, (int)((endX - f.x) / 5.0f));
            for (int s = 0; s <= seg; ++s)
            {
                const float u = (float)s / (float)seg;
                const float x = f.x + (endX - f.x) * u;
                const float y = baseY + (yEnd - baseY) * u * u + amp * std::sin(u * (5.0f + 0.9f * (float)v) - anim * (1.2f + 0.3f * (float)v) + (float)v * 1.7f) * std::sin(u * 3.14159f);
                if (s == 0) moveTo(x, y); else lineTo(x, y);
            }
            lineJoin(ROUND); lineCap(ROUND);
            strokeColor(withAlpha2(theme.ink, 0.12f + 0.62f * lv)); strokeWidth(1.3f); stroke();
            const Rect nd(endX - 3.5f, yEnd - 3.5f, 7.0f, 7.0f);
            fillRect(Rect(nd.x + 2.0f, nd.y + 2.0f, nd.w, nd.h), withAlpha2(theme.ink, 0.25f * lv));
            fillRect(nd, mixed(theme.screen, theme.neon, lv));
            strokeRect(nd, withAlpha2(theme.ink, 0.35f + 0.65f * lv), 1.2f);
        }
        // the input: a short bar at the left edge
        line(f.x + 1.5f, f.y + 6.0f, f.x + 1.5f, f.b() - 6.0f, theme.ink, 2.0f);
        // the output, one thin line
        drawWaveOverlay(wave, Rect(f.x + 4, f.y, f.w - 8, f.h), 1536, 0.30f);
        restore();
        // the read-outs
        std::snprintf(t, sizeof t, "RATE %.2f HZ   DEPTH %.1f MS", rateHz, depthMs);
        textAt(r.x + 10, r.b() - 12, t, kMono, 10.0f, rd(), ALIGN_LEFT | ALIGN_MIDDLE);
        const std::string d = formatParam(kDecay, decayIsInf(value(kDecay)) ? value(kDecay) : (float)t60);
        std::snprintf(t, sizeof t, "%s  %s", frozen > 0.5f ? "FROZEN" : "DECAY", frozen > 0.5f ? "" : d.c_str());
        textAt(r.r() - 10, r.b() - 12, t, kMono, 10.0f, frozen > 0.5f ? theme.ink : rd(), ALIGN_RIGHT | ALIGN_MIDDLE);
        (void)spread;
    }
    Color rd() const { return theme.dark ? theme.ink2 : theme.ink; }   // readout text: full ink in light mode (contrast)
    static Color mixed(const Color& a, const Color& b, float t) { return pump::mixColor(a, b, t); }

    // ---- the network: the eight delay lines ----
    void drawNetwork()
    {
        const Rect& r = netR;
        screenBox(r);
        caption(r.x + 10, r.y + 14, "NETWORK");
        char t[64];
        std::snprintf(t, sizeof t, "%.0f-%.0f MS", lMs[0], lMs[kLines - 1]);
        textAt(r.r() - 10, r.y + 14, t, kLabel, 10.5f, rd(), ALIGN_RIGHT | ALIGN_MIDDLE, 0.8f);
        const Rect f(r.x + 12, r.y + 26, r.w - 24, r.h - 36);
        const float maxMs = (float)(kLineMs[kLines - 1] * 3.0 * 1.05);
        const float rowH = f.h / (float)kLines;
        const float act = 0.25f + 0.75f * pump::clampv(send + frozen, 0.0f, 1.0f);
        for (int j = 0; j < kLines; ++j)
        {
            const float y = f.y + rowH * ((float)j + 0.5f);
            const float x1 = f.x + f.w * pump::clampv(lMs[j] / maxMs, 0.0f, 1.0f);
            line(f.x, y, f.r(), y, theme.grid, 1.0f);
            fillRect(Rect(f.x, y - 2.5f, x1 - f.x, 5.0f), withAlpha2(theme.neon, (theme.dark ? 0.25f : 0.45f) * act + 0.1f));
            const float sway = lMod[j] * 3.0f;
            fillRect(Rect(x1 - 3.0f + sway, y - 4.5f, 6.0f, 9.0f), theme.ink);
        }
    }

    // ---- the stereo image ----
    void drawStereo()
    {
        const Rect& r = stereoR;
        screenBox(r);
        caption(r.x + 10, r.y + 14, "STEREO");
        const float s = 38.0f;
        const float cx = r.x + 66.0f, cy = r.y + 28.0f + s + 4.0f;
        beginPath(); moveTo(cx, cy - s); lineTo(cx + s, cy); lineTo(cx, cy + s); lineTo(cx - s, cy); closePath();
        strokeColor(theme.grid); strokeWidth(1.0f); stroke();
        line(cx, cy - s, cx, cy + s, theme.grid, 1.0f);
        line(cx - s, cy, cx + s, cy, theme.grid, 1.0f);
        float mx = 1e-4f;
        for (int i = 0; i < kGonioN; ++i) mx = std::max(mx, std::max(std::fabs(gl[i]), std::fabs(gr[i])));
        const float want = 0.7f / mx;
        gScale = want < gScale ? want : gScale + (want - gScale) * 0.04f;
        save();
        scissor(cx - s - 2, cy - s - 2, 2 * s + 4, 2 * s + 4);
        const Color c = withAlpha2(pump::mixColor(theme.neon, theme.ink, theme.dark ? 0.0f : 0.4f), 0.55f);
        for (int i = 0; i < kGonioN; i += 2)
        {
            const float m = (gl[i] + gr[i]) * 0.7071f * gScale, sd = (gr[i] - gl[i]) * 0.7071f * gScale;
            fillRect(Rect(cx + sd * s - 0.8f, cy - m * s - 0.8f, 1.6f, 1.6f), c);
        }
        restore();
        const Rect cb(r.x + 142, r.y + 52, r.w - 154, 8);
        caption(cb.x, cb.y - 12, "CORRELATION");
        char t[24]; std::snprintf(t, sizeof t, "%+.2f", corr);
        textAt(cb.r(), cb.y - 12, t, kMono, 10.0f, theme.ink, ALIGN_RIGHT | ALIGN_MIDDLE);
        fillRect(cb, theme.panel2);
        const float x0 = cb.cx(), xv = cb.x + (corr + 1.0f) * 0.5f * cb.w;
        fillRect(Rect(std::min(x0, xv), cb.y, std::fabs(xv - x0), cb.h), corr < 0.0f ? theme.red : theme.neon);
        line(x0, cb.y - 2, x0, cb.b() + 2, theme.ink, 1.0f);
        strokeRect(cb, theme.ink, 1.0f);
        textAt(cb.x, cb.b() + 9, "-1", kMono, 8.5f, rd(), ALIGN_LEFT | ALIGN_MIDDLE);
        textAt(cb.r(), cb.b() + 9, "+1", kMono, 8.5f, rd(), ALIGN_RIGHT | ALIGN_MIDDLE);
        std::snprintf(t, sizeof t, "SPREAD %.0f%%", value(kSpread));
        textAt(cb.x, r.b() - 26, t, kMono, 10.0f, rd(), ALIGN_LEFT | ALIGN_MIDDLE);
        std::snprintf(t, sizeof t, "SEND %.0f%%", 100.0f * send);
        textAt(cb.x, r.b() - 11, t, kMono, 10.0f, rd(), ALIGN_LEFT | ALIGN_MIDDLE);
    }

    // ---- the mist is a control: left/right = DECAY, up/down = DENSITY ----
    bool bodyMouseDown(float x, float y, int button, uint mod, bool dbl) override
    {
        if (mistR.contains(x, y) && button == kMouseButtonLeft)
        {
            if (dbl || cmdKey(mod)) { beginGroup(); setParamGesture(kDecay, spec(kDecay).def); setParamGesture(kDensity, spec(kDensity).def); endGroup(); return false; }
            dragging = true; wasShift = (mod & kModifierShift) != 0; dragX = x; dragY = y; dragDecay = norm(kDecay); dragDens = norm(kDensity);
            beginEdit(kDecay); beginEdit(kDensity);
            return true;
        }
        return false;
    }
    void bodyMouseDrag(float x, float y, uint mod) override
    {
        if (!dragging) return;
        const bool shift = (mod & kModifierShift) != 0;
        if (shift != wasShift) { wasShift = shift; dragDecay = norm(kDecay); dragDens = norm(kDensity); dragX = x; dragY = y; }   // rebase when Shift changes
        const float f = shift ? 0.15f : 1.0f;
        setParamNorm(kDecay, dragDecay + (x - dragX) * 0.0025f * f);
        setParamNorm(kDensity, dragDens + (dragY - y) * 0.004f * f);
        if (shift) { dragDecay = norm(kDecay); dragDens = norm(kDensity); dragX = x; dragY = y; }
        setStatus(paramStatus(kDecay) + "    " + paramStatus(kDensity));
    }
    void bodyMouseUp(float, float) override
    {
        if (!dragging) return;
        dragging = false;
        endEdit(kDensity); endEdit(kDecay);
    }
    void bodyHover(float x, float y) override
    {
        if (mistR.contains(x, y)) setStatus("Drag: left/right = decay, up/down = density (Shift = fine, double-click = reset). The lines are the chorus voices, the line across is the output");
        else if (netR.contains(x, y)) setStatus("The network: the eight delay lines of the reverb, as long as their delays, swaying with their own modulation");
        else if (stereoR.contains(x, y)) setStatus("Stereo: the output's left/right image and correlation (+1 mono, 0 wide, below 0 out of phase)");
    }

    bool keyPress(uint key, uint mod) override
    {
        if (cmdKey(mod)) return false;
        const uint k = key >= 'A' && key <= 'Z' ? key + 32 : key;
        if (k == 's') { setParamGesture(kSync, value(kSync) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 'f') { setParamGesture(kFreeze, value(kFreeze) >= 0.5f ? 0.0f : 1.0f); return true; }
        return false;
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return {
            { "Drag the mist", "left/right = decay, up/down = density (Shift = fine, double-click resets both)" },
            { "FREEZE / F", "close the input and hold the wash where it is" },
            { "SYNC / S", "lock the modulation to the host tempo and song position" },
        };
    }
    std::string footerInfo() override
    {
        return value(kFreeze) >= 0.5f ? "FROZEN" : "CHORUS HAZE";
    }

private:
    static constexpr int kClouds = 56;
    static constexpr int kGonioN = 1024;
    PluginMist* plug = nullptr;
    Rect mistR, netR, stereoR, meterL, meterR, hazePanel, motionPanel, outPanel;
    OutMeter outMeter;
    WaveOverlay wave;
    float cx0[kClouds], cy0[kClouds], crad[kClouds], cspd[kClouds], cph[kClouds], cvis[kClouds];
    float vMs[kVoices] = {}, vMod[kVoices] = {}, vLv[kVoices] = {}, vPan[kVoices] = {};
    float lMs[kLines] = { 23, 30, 37, 44, 53, 62, 71, 84 }, lMod[kLines] = {};
    float anim = 0.0f, slow = 0.0f, glow = 0.0f, send = 0.0f, frozen = 0.0f, t60 = 4.0f, depthMs = 0.0f, rateHz = 0.0f;
    float gl[kGonioN] = {}, gr[kGonioN] = {}, gScale = 1.0f, corr = 1.0f;
    bool dragging = false, wasShift = false;
    float dragX = 0, dragY = 0, dragDecay = 0, dragDens = 0;
    Button *syncBtn, *freezeBtn;
    MenuButton* divMenu;
    Dial *decayDial, *densityDial, *scaleDial, *spreadDial, *motionDial, *disperseDial, *resDial, *toneDial, *lowDial, *mixDial, *outDial;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIMist)
};

UI* createUI() { return new UIMist(); }

END_NAMESPACE_DISTRHO
