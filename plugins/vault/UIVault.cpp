// pump VAULT: interface. The response: its waveform as one thin line, and under it its decay over frequency and time
// (every cell is how loud that band still is at that moment of the response, as shaped by the controls below).
// SOURCE (right): the built-in spaces or a file; LOAD, previous / next in the folder, CLEAR. Below: SHAPE (what the
// response is made of: START, LENGTH, STRETCH, REVERSE, ATTACK, DECAY, the cuts and TILT), SPACE (PRE-DELAY or its
// note division, WIDTH, MOD), DYNAMICS (FREEZE, DUCK, GATE) and OUTPUT (MIX and the output level).
#include "ui/PumpUI.hpp"
#include "PluginVault.hpp"
#include <algorithm>

START_NAMESPACE_DISTRHO

using namespace pump::vault;

class UIVault : public PumpUI {
public:
    UIVault() : PumpUI(params().data(), kNumParams, &presets(), pump::accents::vault(), "VAULT", 900, 524, kBypass)
    {
        srcSeg = addSegmented(kSource);
        srcSeg->options = { "LIBRARY", "FILE" };
        srcSeg->tip = "Source: one of pump's own built-in spaces, or an impulse response file (.wav / .aiff; mono, stereo or four channels)   (L)";
        srcSeg->getFn = [this] { return (int)value(kSource); };
        srcSeg->setFn = [this](int i) { if (i == 1 && ir.path.empty()) browse(); else setParamGesture(kSource, (float)i); };
        libMenu = addMenu(-1);
        libMenu->arrows = true;
        libMenu->tip = "The built-in space (also the one used when a file is missing). Arrows or the wheel step through them";
        buildLibraryMenu();
        libMenu->itemsFn = [this] { return libItems; };
        libMenu->getFn = [this] { return libRow[(size_t)pump::clampv((int)value(kLibrary), 0, kNumLib - 1)]; };
        libMenu->setFn = [this](int row) {
            if (row < 0 || row >= (int)rowLib.size() || rowLib[(size_t)row] < 0) return;
            setParamGesture(kLibrary, (float)rowLib[(size_t)row]);
            if ((int)value(kSource) != kFromLibrary) setParamGesture(kSource, (float)kFromLibrary);
        };
        libMenu->textFn = [this] { return std::string(kLibNames[pump::clampv((int)value(kLibrary), 0, kNumLib - 1)]); };
        loadBtn = addButton("LOAD", [this] { browse(); });
        prevBtn = addButton("<", [this] { step(-1); });
        nextBtn = addButton(">", [this] { step(+1); });
        clearBtn = addButton("CLEAR", [this] { setState(kVaultStateKey, ""); if ((int)value(kSource) == kFromFile) setParamGesture(kSource, (float)kFromLibrary); });
        for (Button* b : { loadBtn, prevBtn, nextBtn, clearBtn }) b->small = true;
        loadBtn->tip = "Load an impulse response file (.wav, .aiff)   (L)";
        prevBtn->tip = nextBtn->tip = "Previous / next file in the same folder (or the previous / next built-in space)";
        clearBtn->tip = "Forget the file and go back to the built-in space";

        startDial = addDial(kStart, "START");
        startDial->tip = "Start: trim the beginning of the response (a share of its length)";
        lengthDial = addDial(kLength, "LENGTH");
        lengthDial->tip = "Length: keep this much of the response (its end fades out); ALL keeps everything";
        stretchDial = addDial(kStretch, "STRETCH");
        stretchDial->tip = "Stretch: play the response slower (more than 1) or faster (less than 1): a bigger or smaller space, deeper or brighter";
        attackDial = addDial(kAttack, "ATTACK");
        attackDial->tip = "Attack: fade the response in (a swell instead of an instant start)";
        decayDial = addDial(kDecay, "DECAY");
        decayDial->tip = "Decay: an added envelope, 60 dB down over this time (OFF = the response's own)";
        lowDial = addDial(kLowCut, "LOW CUT");
        lowDial->tip = "Low cut on the response (24 dB/oct)";
        highDial = addDial(kHighCut, "HIGH CUT");
        highDial->tip = "High cut on the response (24 dB/oct)";
        tiltDial = addDial(kTilt, "TILT", Dial::Medium, true);
        tiltDial->tip = "Tilt: darker (minus) to brighter (plus) around 1 kHz";
        for (Dial* d : { startDial, lengthDial, stretchDial, attackDial, decayDial, lowDial, highDial, tiltDial }) d->tabGroup = 1;
        revBtn = addToggle(kReverse, "REVERSE");
        revBtn->small = true;
        revBtn->tip = "Reverse: play the response backwards (a reverse reverb that swells into the sound)   (R)";

        preDial = addDial(kPredelay, "PRE-DELAY");
        widthDial = addDial(kWidth, "WIDTH");
        widthDial->tip = "Width of the reverb: 0 = mono, 100 % = as the response is, up to 200 %";
        modDial = addDial(kMod, "MOD");
        modDial->tip = "Mod: slow random movement on each side, so a static response never sounds frozen";
        preDial->tabGroup = widthDial->tabGroup = modDial->tabGroup = 2;
        syncBtn = addToggle(kSync, "SYNC");
        syncBtn->small = true;
        syncBtn->tip = "Sync: the pre-delay is a note division of the host tempo (120 BPM without a host tempo; at most 1 s)   (S)";

        duckDial = addDial(kDuck, "DUCK");
        duckDial->tip = "Duck: the reverb gives way (up to 30 dB) while the dry input is loud, and comes back after the release";
        relDial = addDial(kDuckRelease, "RELEASE");
        relDial->tip = "Release: how fast the reverb comes back after a duck";
        threshDial = addDial(kThresh, "THRESH");
        threshDial->tip = "Threshold: the dry level where ducking begins and a gate opens";
        gateDial = addDial(kGate, "GATE");
        gateDial->tip = "Gate: each attack in the dry input opens the reverb for this long, then it shuts quickly (gated reverb); OFF = always open";
        for (Dial* d : { duckDial, relDial, threshDial, gateDial }) d->tabGroup = 3;
        freezeBtn = addToggle(kFreeze, "FREEZE");
        freezeBtn->tip = "Freeze: hold the last two seconds of the reverb as an endless loop (MOD keeps it alive)   (F)";

        mixDial = addDial(kMix, "MIX");
        mixDial->tip = "Mix: dry to wet, equal power; 0 is the dry signal untouched";
        outDial = addDial(kOutGain, "OUTPUT", Dial::Medium, true);
        outDial->tip = "Output gain";
        mixDial->tabGroup = outDial->tabGroup = 4;

        if (auto* p = static_cast<PluginVault*>(pluginPtr())) plug = p;
        bindControls();
    }

protected:
    std::string formatParam(int i, float v) const override
    {
        char b[32];
        switch (i)
        {
        case kLength: if (lengthIsAll(v)) return "ALL"; std::snprintf(b, sizeof b, v < 1.0f ? "%.0f ms" : (v < 10.0f ? "%.2f s" : "%.1f s"), v < 1.0f ? v * 1000.0f : v); return b;
        case kDecay: if (decayIsOff(v)) return "OFF"; std::snprintf(b, sizeof b, v < 10.0f ? "%.2f s" : "%.1f s", v); return b;
        case kStretch: std::snprintf(b, sizeof b, "x%.2f", v); return b;
        case kStart: std::snprintf(b, sizeof b, "%.0f%%", v); return b;
        case kLowCut: if (!lowCutActive(v)) return "OFF"; break;
        case kHighCut: if (!highCutActive(v)) return "OFF"; break;
        case kGate: if (!gateActive(v)) return "OFF"; break;
        case kThresh: std::snprintf(b, sizeof b, "%.0f dB", v); return b;
        default: break;
        }
        return PumpUI::formatParam(i, v);
    }
    // SYNC turns PRE-DELAY into a note division
    void bindControls()
    {
        const bool sync = value(kSync) >= 0.5f;
        preDial->param = sync ? kDivision : kPredelay;
        preDial->label = sync ? "DIVISION" : "PRE-DELAY";
        preDial->tip = sync ? "Division: the pre-delay is this note at the host tempo (up to a half note)" : "Pre-delay: the reverb starts this long after the dry sound (0 - 500 ms)";
    }
    void onParamChanged(int, float) override { bindControls(); }
    void onPresetApplied() override { bindControls(); }

    // ---- the library menu: families as headings ----
    void buildLibraryMenu()
    {
        libItems.clear(); rowLib.clear(); libRow.assign((size_t)kNumLib, 0);
        for (int f = 0; f < 10; ++f)
        {
            libItems.push_back(std::string("#") + kLibFamilies[f]); rowLib.push_back(-1);
            for (int l = 0; l < kNumLib; ++l)
                if (libFamily(l) == f) { libRow[(size_t)l] = (int)libItems.size(); libItems.push_back(kLibNames[l]); rowLib.push_back(l); }
        }
    }

    // ---- files ----
    void browse()
    {
        FileBrowserOptions o;
        o.title = "Load an impulse response (.wav, .aiff)";
        std::string dir;
        if (!ir.path.empty()) dir = pump::pathUtf8(pump::utf8Path(ir.path).parent_path());
        if (!dir.empty()) o.startDir = dir.c_str();
        openFileBrowser(o);
    }
    void uiFileBrowserSelected(const char* filename) override
    {
        if (!filename || !*filename) return;
        setState(kVaultStateKey, filename);
        if ((int)value(kSource) != kFromFile) setParamGesture(kSource, (float)kFromFile);
    }
    // previous / next response file in the folder of the current one; with the built-in spaces, the previous / next space
    void step(int dir)
    {
        if ((int)value(kSource) != kFromFile)
        {
            const int cur = pump::clampv((int)value(kLibrary), 0, kNumLib - 1);
            setParamGesture(kLibrary, (float)((cur + dir + kNumLib) % kNumLib));
            return;
        }
        if (ir.path.empty()) { browse(); return; }
        std::error_code ec;
        const std::filesystem::path p = pump::utf8Path(ir.path);
        std::vector<std::string> files;
        // error codes throughout (a UI callback must not throw), UTF-8 names (pump::utf8Path)
        std::filesystem::directory_iterator it(p.parent_path(), ec), end;
        for (; !ec && it != end; it.increment(ec))
        {
            std::error_code fe;
            if (!it->is_regular_file(fe)) continue;
            if (pump::vault::isIrExtension(pump::pathUtf8(it->path().extension()))) files.push_back(pump::pathUtf8(it->path()));
        }
        if (files.empty()) return;
        std::sort(files.begin(), files.end());
        auto it2 = std::find(files.begin(), files.end(), pump::pathUtf8(p));
        int i = it2 == files.end() ? 0 : (int)(it2 - files.begin());
        i = (i + dir + (int)files.size()) % (int)files.size();
        setState(kVaultStateKey, files[(size_t)i].c_str());
    }

    void layout() override
    {
        dispR = Rect(14, 58, 640, 176);
        srcR = Rect(668, 58, 218, 176);
        const float x0 = srcR.x + 10, w = srcR.w - 20;
        srcSeg->r = Rect(x0, srcR.y + 24, w, 24);
        nameR = Rect(x0, srcR.y + 54, w, 30);
        libMenu->r = Rect(x0, srcR.y + 90, w, 26);
        loadBtn->r = Rect(x0, srcR.y + 122, 62, 22);
        prevBtn->r = Rect(x0 + 68, srcR.y + 122, 28, 22);
        nextBtn->r = Rect(x0 + 100, srcR.y + 122, 28, 22);
        clearBtn->r = Rect(x0 + 134, srcR.y + 122, w - 134, 22);
        infoR = Rect(x0, srcR.y + 150, w, 22);

        const float y1 = 246, dh = Dial::heightFor(Dial::Medium);
        shapeP = Rect(14, y1, 640, 118);
        Dial* sd[8] = { startDial, lengthDial, stretchDial, attackDial, decayDial, lowDial, highDial, tiltDial };
        for (int i = 0; i < 8; ++i) sd[i]->r = Rect(22.0f + 78.0f * (float)i, y1 + 30, 74, dh);
        revBtn->r = Rect(shapeP.r() - 86, y1 + 6, 76, 20);
        spaceP = Rect(668, y1, 218, 118);
        preDial->r = Rect(672, y1 + 30, 70, dh);
        widthDial->r = Rect(745, y1 + 30, 70, dh);
        modDial->r = Rect(818, y1 + 30, 66, dh);
        syncBtn->r = Rect(spaceP.r() - 62, y1 + 6, 54, 20);

        const float y2 = 376;
        dynP = Rect(14, y2, 640, 118);
        duckDial->r = Rect(22, y2 + 30, 74, dh);
        relDial->r = Rect(100, y2 + 30, 74, dh);
        threshDial->r = Rect(178, y2 + 30, 74, dh);
        gateDial->r = Rect(256, y2 + 30, 74, dh);
        freezeBtn->r = Rect(350, y2 + 40, 112, 44);
        monR = Rect(476, y2 + 34, 166, 74);
        outP = Rect(668, y2, 218, 118);
        mixDial->r = Rect(676, y2 + 30, 74, dh);
        outDial->r = Rect(754, y2 + 30, 74, dh);
        meterL = Rect(outP.r() - 34, y2 + 32, 9, 76);
        meterR = Rect(outP.r() - 23, y2 + 32, 9, 76);
    }

    void tick(float dt) override
    {
        if (!plug) return;
        for (int c = 0; c < 2; ++c) outMeter.tickDb(c, pump::gainToDbF(plug->outPeak[c].exchange(0.0f)), dt);
        const float go = plug->engine.gateOpenNow.load(std::memory_order_relaxed), dk = plug->engine.duckNow.load(std::memory_order_relaxed);
        gateShow += (go - gateShow) * std::min(1.0f, dt * 25.0f);
        duckShow += (dk - duckShow) * std::min(1.0f, dt * 25.0f);
        const unsigned s = plug->irSerial();
        if (s != seenSerial)
        {
            seenSerial = s;
            ir = plug->irInfo();
            disp = plug->irDisplay();
            imgDirty = true;
        }
        const bool fileMode = (int)value(kSource) == kFromFile;
        prevBtn->enabled = nextBtn->enabled = true;
        clearBtn->enabled = !ir.path.empty() || fileMode;
        (void)fileMode;
    }

    // the decay picture: columns = time along the response, rows = frequency (bottom = low), brighter = louder
    void buildImage()
    {
        pix.assign((size_t)kImgW * kImgH * 4, 0);
        imgDark = theme.dark;
        if (!disp || disp->tcols <= 0) return;
        const Color lo = theme.screen, mid = theme.neon, hi = theme.dark ? pump::mixColor(theme.neon, hexWhite(), 0.55f) : theme.ink;
        for (int y = 0; y < kImgH; ++y)
            for (int x = 0; x < kImgW; ++x)
            {
                const int tc = std::min(disp->tcols - 1, x * disp->tcols / kImgW);
                const int fr = std::min(disp->frows - 1, (kImgH - 1 - y) * disp->frows / kImgH);
                const float v = disp->spec[(size_t)fr * (size_t)disp->tcols + (size_t)tc] / 255.0f;
                Color c = v < 0.55f ? pump::mixColor(lo, mid, v / 0.55f) : pump::mixColor(mid, hi, std::min(1.0f, (v - 0.55f) / 0.45f) * (theme.dark ? 0.9f : 0.85f));
                uint8_t* p = &pix[((size_t)y * kImgW + (size_t)x) * 4];
                p[0] = (uint8_t)(c.red * 255); p[1] = (uint8_t)(c.green * 255); p[2] = (uint8_t)(c.blue * 255); p[3] = 255;
            }
        imgDirty = true;
    }
    static Color hexWhite() { return pump::hexColor(0xFFFFFF); }

    void drawResponse()
    {
        const Rect& r = dispR;
        screenBox(r);
        caption(r.x + 10, r.y + 14, "RESPONSE");
        char b[96];
        if (disp && disp->columns > 0)
        {
            std::snprintf(b, sizeof b, "%.2f S  ·  %s  ·  %.1f KHZ", disp->seconds, disp->channels == 4 ? "TRUE STEREO" : (disp->channels == 2 ? "STEREO" : "MONO"), plug ? plug->engine.sampleRate() / 1000.0 : 48.0);
            textAt(r.r() - 10, r.y + 14, b, kLabel, 9.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE, 0.6f);
        }
        else textAt(r.r() - 10, r.y + 14, "RENDERING...", kLabel, 9.5f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE, 0.6f);
        const Rect wv(r.x + 10, r.y + 24, r.w - 20, 60);
        const Rect sp(r.x + 10, wv.b() + 6, r.w - 20, r.b() - wv.b() - 16);
        if (!disp || disp->columns <= 0) { strokeRect(wv, theme.dim, 1.0f); strokeRect(sp, theme.dim, 1.0f); return; }
        // the spectrogram
        if (pix.empty() || imgDark != theme.dark || imgDirty)
        {
            if (imgDark != theme.dark || pix.empty() || imgBuiltFor != disp.get()) { buildImage(); imgBuiltFor = disp.get(); }
            if (!img.isValid()) img = createImageFromRGBA((uint)kImgW, (uint)kImgH, pix.data(), 0);
            else img.update(pix.data());
            imgDirty = false;
        }
        if (img.isValid()) { const Paint pt = imagePattern(sp.x, sp.y, sp.w, sp.h, 0.0f, img, 1.0f); beginPath(); rect(sp.x, sp.y, sp.w, sp.h); fillPaint(pt); fill(); }
        strokeRect(sp, theme.dim, 1.0f);
        // frequency marks (log, 40 Hz .. top) and time marks
        const double fLo = disp->fLo, fHi = disp->fHi;
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            if (f >= fHi) continue;
            const float y = sp.b() - (float)(std::log(f / fLo) / std::log(fHi / fLo)) * sp.h;
            line(sp.x, y, sp.x + 4, y, theme.ink, 1.0f);
            textAt(sp.x + 7, y, f >= 1000.0 ? (f >= 10000.0 ? "10K" : "1K") : "100", kMono, 8.0f, theme.ink, ALIGN_LEFT | ALIGN_MIDDLE);
        }
        const double secs = disp->seconds;
        double tick = 0.1;
        while (secs / tick > 10.0) tick *= (tick < 0.15 ? 2.0 : (tick < 0.35 ? 2.5 : 2.0));
        for (double t = tick; t < secs - tick * 0.3; t += tick)
        {
            const float x = sp.x + (float)(t / secs) * sp.w;
            line(x, sp.b() - 4, x, sp.b(), theme.ink, 1.0f);
            std::snprintf(b, sizeof b, tick < 1.0 ? "%.1f" : "%.0f", t);
            textAt(x + 2, sp.b() - 7, b, kMono, 8.0f, theme.ink, ALIGN_LEFT | ALIGN_MIDDLE);
        }
        // the response itself: one thin line (the louder sign of each column), no outline
        line(wv.x, wv.cy(), wv.r(), wv.cy(), withAlpha2(theme.ink, 0.18f), 1.0f);
        save();
        scissor(wv.x, wv.y, wv.w, wv.h);
        beginPath();
        const float half = wv.h * 0.5f - 2.0f;
        for (int c = 0; c < disp->columns; ++c)
        {
            const float lo = disp->lo[(size_t)c], hi = disp->hi[(size_t)c];
            const float v = hi >= -lo ? hi : lo;
            const float x = wv.x + (float)c / (float)(disp->columns - 1) * wv.w, y = wv.cy() - v * half;
            if (c == 0) moveTo(x, y); else lineTo(x, y);
        }
        strokeColor(theme.second); strokeWidth(1.0f); stroke();
        restore();
    }

    void drawSource()
    {
        const Rect& r = srcR;
        strokeRect(r, theme.dim, 1.0f);
        caption(r.x + 12, r.y + 15, "SOURCE");
        const bool fileMode = (int)value(kSource) == kFromFile;
        const bool usingFile = fileMode && ir.fileLoaded && ir.error.empty();
        std::string n = ir.name.empty() ? std::string(kLibNames[pump::clampv((int)value(kLibrary), 0, kNumLib - 1)]) : ir.name;
        if (!fileMode) n = kLibNames[pump::clampv((int)value(kLibrary), 0, kNumLib - 1)];
        for (char& c : n) c = (char)std::toupper((unsigned char)c);
        fillRect(nameR, usingFile || !fileMode ? theme.neon : theme.panel);
        strokeRect(nameR, theme.ink, 1.5f);
        const float maxW = nameR.w - 14;
        float size = 14.0f;
        while (size > 9.0f && textWidth(n, kBold, size, 0.6f) > maxW) size -= 0.5f;
        while (n.size() > 4 && textWidth(n, kBold, size, 0.6f) > maxW) n = n.substr(0, n.size() - 4) + "...";
        textAt(nameR.x + 7, nameR.cy(), n, kBold, size, usingFile || !fileMode ? theme.neonInk : theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.6f);
        // what is in use, and why not the file
        std::string line1;
        if (fileMode && !ir.error.empty()) line1 = ir.error;
        else if (disp && disp->seconds > 0.0)
        {
            char b[64]; std::snprintf(b, sizeof b, "%s  %s", kLibFamilies[libFamily(pump::clampv((int)value(kLibrary), 0, kNumLib - 1))], usingFile ? "FILE" : "BUILT IN");
            line1 = fileMode ? (usingFile ? std::string("FILE: ") + std::to_string((int)(ir.fileRate + 0.5)) + " HZ, " + std::to_string(ir.channels) + " CH" : std::string(b)) : std::string(b);
        }
        for (char& c : line1) c = (char)std::toupper((unsigned char)c);
        const bool bad = fileMode && !ir.error.empty();
        float s2 = 9.0f;
        while (s2 > 7.0f && textWidth(line1, kLabel, s2, 0.4f) > infoR.w) s2 -= 0.5f;
        while (line1.size() > 6 && textWidth(line1, kLabel, s2, 0.4f) > infoR.w) line1 = line1.substr(0, line1.size() - 4) + "...";
        textAt(infoR.x, infoR.y + 4, line1, kLabel, s2, bad ? theme.red : theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.4f);
        std::string line2;
        if (bad) line2 = "USING " + std::string(kLibNames[pump::clampv((int)value(kLibrary), 0, kNumLib - 1)]);
        else if (!ir.path.empty() && fileMode) line2 = "";
        for (char& c : line2) c = (char)std::toupper((unsigned char)c);
        if (!line2.empty()) textAt(infoR.x, infoR.y + 17, line2, kLabel, 9.0f, theme.ink2, ALIGN_LEFT | ALIGN_MIDDLE, 0.4f);
    }

    void drawMonitors()
    {
        const Rect& r = monR;
        caption(r.x, r.y + 2, "GATE");
        const Rect gb(r.x, r.y + 10, r.w, 12);
        fillRect(gb, theme.panel2);
        fillRect(Rect(gb.x, gb.y, gb.w * std::min(1.0f, gateShow), gb.h), gateActive(value(kGate)) ? theme.neon : theme.dim);
        strokeRect(gb, theme.ink, 1.0f);
        caption(r.x, r.y + 34, "DUCK");
        const Rect db(r.x, r.y + 42, r.w, 12);
        fillRect(db, theme.panel2);
        // the reduction, in dB, across 30 dB
        const float red = std::min(1.0f, std::max(0.0f, -pump::gainToDbF(std::max(duckShow, 1e-4f)) / 30.0f));
        fillRect(Rect(db.x, db.y, db.w * red, db.h), value(kDuck) > 0.5f ? theme.second : theme.dim);
        strokeRect(db, theme.ink, 1.0f);
        textAt(r.r(), r.y + 34, red > 0.02f ? (std::to_string((int)(red * 30.0f + 0.5f)) + " DB").c_str() : "", kMono, 9.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
        textAt(r.r(), r.y + 2, gateActive(value(kGate)) ? (gateShow > 0.5f ? "OPEN" : "SHUT") : "", kMono, 9.0f, theme.ink2, ALIGN_RIGHT | ALIGN_MIDDLE);
    }

    void drawBody() override
    {
        drawResponse();
        drawSource();
        for (const Rect* p : { &shapeP, &spaceP, &dynP, &outP }) strokeRect(*p, theme.dim, 1.0f);
        caption(shapeP.x + 12, shapeP.y + 16, "SHAPE");
        caption(spaceP.x + 12, spaceP.y + 16, "SPACE");
        caption(dynP.x + 12, dynP.y + 16, "DYNAMICS");
        caption(outP.x + 12, outP.y + 16, "OUTPUT");
        drawMonitors();
        drawOutMeter(outMeter, meterL, meterR);
    }

    bool keyPress(uint key, uint mod) override
    {
        if (cmdKey(mod)) return false;
        const uint k = key >= 'A' && key <= 'Z' ? key + 32 : key;
        if (k == 'r') { setParamGesture(kReverse, value(kReverse) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 'f') { setParamGesture(kFreeze, value(kFreeze) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 's') { setParamGesture(kSync, value(kSync) >= 0.5f ? 0.0f : 1.0f); return true; }
        if (k == 'l') { browse(); return true; }
        return false;
    }
    void bodyHover(float x, float y) override
    {
        if (dispR.contains(x, y)) setStatus("The response as shaped: its waveform (line) and its decay over frequency and time (picture; brighter = louder)");
        else if (nameR.contains(x, y)) setStatus(!ir.path.empty() && (int)value(kSource) == kFromFile ? ir.path : "The space in use");
        else if (monR.contains(x, y)) setStatus("GATE: open or shut now · DUCK: how far the reverb is pulled down now");
    }
    std::vector<std::pair<std::string, std::string>> helpLines() override
    {
        return {
            { "LIBRARY / FILE", "32 built-in spaces pump renders itself, or any .wav / .aiff (LOAD, < > in the folder)" },
            { "SHAPE", "reshapes the response without touching the file; it is rebuilt off the audio thread and faded in" },
            { "R / F / S / L", "reverse, freeze, sync, load" },
            { "Latency", "none: the convolution has no delay, and the dry and wet paths line up" },
        };
    }
    std::string footerInfo() override
    {
        std::string s = (int)value(kSource) == kFromFile && ir.fileLoaded ? ir.name : std::string(kLibNames[pump::clampv((int)value(kLibrary), 0, kNumLib - 1)]);
        for (char& c : s) c = (char)std::toupper((unsigned char)c);
        if (disp && disp->seconds > 0.0) { char b[48]; std::snprintf(b, sizeof b, "   %.2f S", disp->seconds); s += b; }
        return s + "   LATENCY 0";
    }

private:
    static constexpr int kImgW = 240, kImgH = 72;
    PluginVault* plug = nullptr;
    IrManager::Info ir;
    std::shared_ptr<const Display> disp;
    const Display* imgBuiltFor = nullptr;
    unsigned seenSerial = ~0u;
    std::vector<std::string> libItems;
    std::vector<int> rowLib, libRow;
    std::vector<uint8_t> pix;
    NanoImage img;
    bool imgDirty = true, imgDark = false;
    Rect dispR, srcR, nameR, infoR, shapeP, spaceP, dynP, outP, monR, meterL, meterR;
    OutMeter outMeter;
    float gateShow = 1.0f, duckShow = 1.0f;
    Segmented* srcSeg;
    MenuButton* libMenu;
    Button *loadBtn, *prevBtn, *nextBtn, *clearBtn, *revBtn, *syncBtn, *freezeBtn;
    Dial *startDial, *lengthDial, *stretchDial, *attackDial, *decayDial, *lowDial, *highDial, *tiltDial;
    Dial *preDial, *widthDial, *modDial, *duckDial, *relDial, *threshDial, *gateDial, *mixDial, *outDial;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIVault)
};

UI* createUI() { return new UIVault(); }

END_NAMESPACE_DISTRHO
