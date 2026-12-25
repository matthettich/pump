# Third-party notices

…pump is © wake. It uses the following open-source components, under permissive licences (and Eigen, under the
Mozilla Public License 2.0, used unmodified):

## DPF — DISTRHO Plugin Framework (ISC)
Copyright (C) 2012-2025 Filipe Coelho <falktx@falktx.com>. https://github.com/DISTRHO/DPF
Permission to use, copy, modify, and/or distribute this software for any purpose with or without fee is hereby
granted, provided that the above copyright notice and this permission notice appear in all copies.
DPF's VST3 support uses its own "travesty" API definitions (ISC), not the Steinberg SDK. CLAP headers: MIT,
Copyright (c) 2014-2022 Alexandre Bique. DPF bundles NanoVG (zlib licence, Copyright (c) 2013 Mikko Mononen) and
pugl (ISC, Copyright 2012-2022 David Robillard).

## pffft (BSD-style FFTPACK licence)
Copyright (c) 2020 Dario Mambro, (c) 2019 Hayati Ayguen, (c) 2013 Julien Pommier, (c) 2004 the University
Corporation for Atmospheric Research ("UCAR"). Full text: common/third_party/pffft/LICENSE.txt.

## NAM core — NeuralAmpModelerCore (MIT), used by pump AMP
Copyright (c) 2023 Steven Atkinson. https://github.com/sdatkinson/NeuralAmpModelerCore
Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files, to deal in the Software without restriction, subject to including the copyright notice and this
permission notice in all copies or substantial portions of the Software. Full text:
third_party/NeuralAmpModelerCore/LICENSE. It includes nlohmann/json (MIT, Copyright (c) 2013-2025 Niels Lohmann).

## QR code generator for JavaScript (MIT), used by pump ROOM's PHONE MIC
Copyright (c) 2009 Kazuhiko Arase. https://github.com/kazuhikoarase/qrcode-generator (js/dist/qrcode.js, unmodified)
Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files, to deal in the Software without restriction, subject to including the copyright notice and this
permission notice in all copies or substantial portions of the Software. Full text: room/third_party/qrcode-LICENSE.txt.

## Eigen (Mozilla Public License 2.0), used by the NAM core
https://eigen.tuxfamily.org. Source: the NAM core's Dependencies/eigen submodule (unmodified). Full text:
https://www.mozilla.org/MPL/2.0/.

## Drum machine firmware (GPL-3.0-only with additional terms), used by pump MACHINE only
The LXR firmware's sound engine, Copyright (C) 2012-2026 Erica Synths, https://github.com/erica-synths/lxr-desktop-app,
compiled unchanged (plugins/machine/fw/firmware/, with its LICENSE and NOTICE.md). pump MACHINE is a modified version,
not official Erica Synths firmware or software, and pump is not affiliated with or endorsed by Erica Synths. pump
MACHINE as a whole, including the pump code compiled into it, is GPL-3.0-only with those terms: see
pump-MACHINE-NOTICE.md and pump-MACHINE-LICENSE-GPL-3.0.txt next to this file (plugins/machine/ in the source).

## pump CONVERT: FFmpeg (GPL / LGPL)
The pump CONVERT app runs a separate, unmodified FFmpeg program (static builds, with the SoX resampler and LAME) that
ships next to it in the app's resources (ffmpeg/<platform>-<arch>/, with its licence and the builder's README).
FFmpeg is free software under the GNU GPL / LGPL; its source is at https://ffmpeg.org. pump CONVERT's own code is
not part of FFmpeg and only starts it as a program.

## ymfm (BSD 3-Clause), used by pump CHIP (and its web build)
ymfm, Yamaha FM sound chip emulation, Copyright (c) 2021 Aaron Giles. https://github.com/aaronsgiles/ymfm (sources in
third_party/ymfm/src, pinned in third_party/PINS.md; ymfm_opz.cpp has a small marked change, three left shifts of negative values written as multiplications; compiled into the plugin). Licence text:

```
BSD 3-Clause License

Copyright (c) 2021, Aaron Giles
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## Nuked OPL3, Nuked OPN2, Nuked OPM (GNU LGPL 2.1 or later), used by pump CHIP's NUKED chips
Nuked OPL3 (YMF262) 1.8, Nuked OPN2 (YM2612 / YM3438) 1.0.9 and Nuked OPM (YM2151) 1.0, Copyright (C) Nuke.YKT.
https://github.com/nukeykt/Nuked-OPL3 , https://github.com/nukeykt/Nuked-OPN2 , https://github.com/nukeykt/Nuked-OPM . The sources are
in third_party/nuked-opl3, nuked-opn2 and nuked-opm (each with its COPYING / LICENSE text, pinned in
third_party/PINS.md). Nuked OPL3 and OPM are unchanged; **Nuked OPN2 is modified from upstream**: the chip type (DAC mode) is kept per
chip instance instead of in a library global, so two instances can render on different threads (marked at the top of ym3438.c / ym3438.h,
listed in PINS.md; ymfm's ymfm_opz.cpp has a small marked change too). They are free software under the GNU Lesser General Public License, version 2.1 or (at your option) any
later version, and are **not linked into the pump CHIP plugin**: each is built, with a small pump wrapper (plugins/chip/nuked/,
the interface is pump_nuked.h), as its own shared library that the plugin loads when it starts. You can replace any of them with a
build of your own changed Nuked source that has the same interface; nothing else in pump CHIP depends on them. Where they are:
- macOS: inside the bundle, Contents/Frameworks/libpump_nuked_{opl3,opn2,opm}.dylib (.vst3, .clap and .component alike)
- Windows: .vst3: next to pump-chip.dll in Contents/x86_64-win/ as pump_nuked_{opl3,opn2,opm}.dll; .clap (a single file): the same
  three .dll files in the folder beside pump-chip.clap
- Linux: .vst3: next to pump-chip.so in Contents/x86_64-linux/ as libpump_nuked_{opl3,opn2,opm}.so; .clap: beside pump-chip.clap
Every release download carries the LGPL-2.1 text (pump-CHIP-nuked-LICENSE-LGPL-2.1.txt) and the corresponding source of the libraries
(pump-CHIP-nuked-source/: the cores, the wrappers and the build line) beside them. The libraries are only ever loaded from the folders
above, never from the system's search path.
Setting the environment variable PUMP_CHIP_NUKED_DIR to a folder (an absolute path; a relative one is ignored) makes pump CHIP look there first.
A replacement must report the interface version pump CHIP expects from `pumpnk_abi()` (pump_nuked.h): 1 for OPL3 and OPM, 2 for OPN2 (a per-instance
DAC mode); a library with another version is not loaded and its chip stays silent. On Windows the library's own dependencies resolve only from its folder and System32. The pump wrappers are pump's code;
build the three libraries from the release's pump-CHIP-nuked-source/ folder with only make and a C compiler:
`make -C plugins/chip/nuked -f Makefile.libs` (result in plugins/chip/nuked/build/); in the full repository `make -C plugins/chip` (`nuked-vst3` / `nuked-clap` rules) builds them into the plugin bundles. The web build (Thunder Plus) contains ymfm only, no Nuked code.

## Fonts (SIL Open Font License 1.1)
Share Tech Mono — Copyright 2012 Carrois Type Design. JetBrains Mono — Copyright 2020 The JetBrains Mono Project
Authors. Full texts: common/fonts/OFL-*.txt.

## Methods
Filter design after M. Vicanek, "Matched Second Order Digital Filters" (2016); higher-order shelves after
M. Holters and U. Zölzer (2006); loudness to ITU-R BS.1770-4 and EBU R128 / Tech 3341-3342; noise-shaping
coefficients from S. Lipshitz et al. (1991). Pitch tracking after A. de Cheveigné
and H. Kawahara, "YIN, a fundamental frequency estimator for speech and music" (2002); linear prediction by the
Levinson-Durbin recursion; band-limited oscillators after V. Välimäki and A. Huovilainen (2007); pitch-synchronous overlap-add after E. Moulines and
F. Charpentier (1990). Phase-randomised time stretching (pump STRETCH) after N. Nasca's published description of extreme
sound stretching: written from the description, not from any code.

## fm1-base (Mozilla Public License 2.0) and felucca-bsp, used by the FM-1 firmware in fm1/
Copyright (c) 2026 Charles Vestal and contributors. https://github.com/charlesvestal/fm1-base (source, and its LICENSING.md
for felucca-bsp and the other parts). Used unmodified: the install files in fm1/firmware/ are built on it, and fm1/site/ is
its browser version with this firmware's text. They also carry start-up files from JieLi's AC79 SDK (Apache-2.0). Fonts:
Barlow and Barlow Semi Condensed, SIL Open Font License 1.1 (fm1/site/fonts/OFL.txt).
