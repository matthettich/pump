# Pinned third-party sources for pump CHIP

Copied (byte for byte, apart from the local patches listed below) from the Thunder Plus chip branch (`dsp/…`), which vendored them from upstream. The
SHA-256 of each file is below; `tests/test_chip.cpp` checks them (so a re-vendor that touches a file is noticed).

| Library | Licence | Upstream | Pin |
| --- | --- | --- | --- |
| Nuked OPL3 (YMF262) v1.8, Nuke.YKT | LGPL-2.1-or-later | https://github.com/nukeykt/Nuked-OPL3 | opl3.c / opl3.h as below |
| Nuked OPN2 (YM2612 / YM3438) v1.0.9, Nuke.YKT | LGPL-2.1-or-later | https://github.com/nukeykt/Nuked-OPN2 | ym3438.c / ym3438.h as below |
| Nuked OPM (YM2151 / YM2164) v1.0, Nuke.YKT | LGPL-2.1-or-later | https://github.com/nukeykt/Nuked-OPM | opm.c / opm.h as below |
| ymfm, Aaron Giles | BSD-3-Clause | https://github.com/aaronsgiles/ymfm | commit 7c14828549bc ("master" on 17 Dec 2026), `src/` |

The Nuked libraries are **not** linked into pump CHIP's plugin binary: each is built as its own shared library
(`plugins/chip/nuked/`) and loaded when the plugin starts, so a user can replace it (see THIRD_PARTY_NOTICES.md).
ymfm (BSD) is compiled into the plugin.

## Local patches (the files below differ from upstream; each file says so at the top)

- `nuked-opn2/ym3438.c`, `ym3438.h` (LGPL-2.1-or-later, modified from upstream, 17 Dec 2026): the chip type (YM2612 / YM3438 DAC mode and
  status-read mode) was a process-wide global; it is now the field `chip_type` of `ym3438_t`, `OPN2_SetChipType(chip, type)` takes the chip,
  `OPN2_Reset` keeps the instance's type. Two instances in different modes can render on different threads at once; one instance sounds
  exactly as before. The source of the modified file is shipped with every release (pump-CHIP-nuked-source/).
- `ymfm/src/ymfm_opz.cpp` (BSD-3-Clause, 17 Dec 2026): three left shifts of possibly negative signed values in the OPZ LFO PM code are
  multiplications by the same power of two (undefined behaviour in C++17, found by UBSan); results are identical.

```
bb8b987c31760efe1a2d9da4a8815f1a66ef4567749d320f2bca0259ee5ff454  nuked-opl3/opl3.c
a84266b8d71a4929f15f573afbe407fd24310b77757d855835dacabf68763679  nuked-opl3/opl3.h
983beecc471aebd8884fcc3aa48c50b1a26d4280ddbf1025b5196b540cf24188  nuked-opm/opm.c
186e042d1cd80c8fdf2e1a07d7c123bbe9a0d42e39518c50889db140a9ec4c39  nuked-opm/opm.h
1da18e1e32f66383be172be35f6b3e28c8d31c948eec5935eff1cfa4c637bf12  nuked-opn2/ym3438.c
699c872e56ae5af3b4725a22e6bdc84a1a5bf0d5b8420be5a9fbea5e06deb542  nuked-opn2/ym3438.h
f5ab6fed63c8669abab8403e0e93132e1dad0ae4d8e4954e7836ab9e5b228405  ymfm/src/ymfm.h
d2767f26790d4ff68b6ef3c472d21de4838effbbe7cad4dc36f0b374c2b6359a  ymfm/src/ymfm_adpcm.cpp
b691d6bfd5d627561e5a8ee44dbf6a4a02cce37b43b8d7248228e6438e0a7811  ymfm/src/ymfm_adpcm.h
351b4cd0e9afc10d1a1b1285ad2dbfc56fd757dfe987f1a15e864bd611da1fe4  ymfm/src/ymfm_fm.h
a0b2af154f0e7b2521fc4306f79caf96e97c42078b2859c7019c0e81b972dde7  ymfm/src/ymfm_fm.ipp
a2113ec915bf55e23169d9524d9db93d6589f9b2aa000daeb495ff839b6282d9  ymfm/src/ymfm_misc.cpp
90739bd270a7b8b035275689e0f61ad4f8e0b9bcfd3f203816f97d54fe539b9d  ymfm/src/ymfm_misc.h
5385496aa4a12b7ffc422b367fcb62823cfcc406ffffbcf4b23888201d4c1adb  ymfm/src/ymfm_opl.cpp
4a3f9e49c333fd1eb2773e785fb425d7fc5023b3e880ca26224128a5817e0440  ymfm/src/ymfm_opl.h
c0ca57d42bdd5b4761b2dc9827d23cf53b9440a0d4e426ae3564d648a204a2ee  ymfm/src/ymfm_opm.cpp
cab750257fe757cdab52fcf01917777c2b926ffa4c0aa2c8c9c714784e9aee7b  ymfm/src/ymfm_opm.h
5dc345397c00c86e8313ba682e502f6fa8a0bf9998b11d406659481087d233ec  ymfm/src/ymfm_opn.cpp
1950990c3ea0c6d492a20f66a683a372a7367ef39f7830aa65b20a20d1bcbef5  ymfm/src/ymfm_opn.h
3c02b56e89fd8f07df0460b0795809cc1cd9d69a748bbc4f27861a9c1df39fde  ymfm/src/ymfm_opq.cpp
d2502d688f98004172b2b74065bd3a6a88dd517341ef14e90e2d8f936b02260b  ymfm/src/ymfm_opq.h
8264cafdb86e2e635e99bdc7cca712e5354a93008f50ce63c013a9cf822fe02b  ymfm/src/ymfm_opx.h
8bb4dd3d7c09ae8fc660936a027bd218e764cb7638643e48bd758fbf421765e6  ymfm/src/ymfm_opz.cpp
448eaebae814c8c398d708903ca1981a2724dbdbb0a51de949bb0b8a3832d9e6  ymfm/src/ymfm_opz.h
336cd0c227fe4f3ec7c8afe21e41323cca7e5913c2c284e4a01e4244f068c082  ymfm/src/ymfm_pcm.cpp
d738b45f9406da413d29334ec062f217c42811af68ffa599ae4a2dc839cc2200  ymfm/src/ymfm_pcm.h
73a3028a77f13f3769b7705079659eb8325431a67b8164ded25e12f324f42bfd  ymfm/src/ymfm_ssg.cpp
27966b0887fe98f2d06a96be2776c911107e2f2a13a64f9a349e1ffc19cf7584  ymfm/src/ymfm_ssg.h
