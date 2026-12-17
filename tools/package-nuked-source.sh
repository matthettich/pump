#!/bin/sh
# Puts what the LGPL-2.1 asks for next to the pump CHIP Nuked libraries into a release folder: the licence text, and the complete
# corresponding source (the Nuked cores, with the one local change listed in third_party/PINS.md, pump's wrappers and interface header, and the build rules) so the libraries can be
# rebuilt and replaced. Usage: sh tools/package-nuked-source.sh <release folder>
set -e
dest="$1/pump-CHIP-nuked-source"
[ -n "$1" ] || { echo "usage: $0 <release folder>" >&2; exit 2; }
mkdir -p "$dest/plugins/chip" "$dest/third_party"
cp third_party/nuked-opl3/LICENSE "$1/pump-CHIP-nuked-LICENSE-LGPL-2.1.txt"
cp -R third_party/nuked-opl3 third_party/nuked-opn2 third_party/nuked-opm "$dest/third_party/"
cp -R plugins/chip/nuked "$dest/plugins/chip/"
cp plugins/chip/Makefile "$dest/plugins/chip/Makefile"   # the plugin's own rules (they need DPF, which is not part of this folder)
cp THIRD_PARTY_NOTICES.md "$dest/"
cat > "$dest/README.txt" <<'T'
Corresponding source of the three pump CHIP libraries (libpump_nuked_opl3 / _opn2 / _opm, LGPL-2.1-or-later):
third_party/nuked-*  the Nuked cores (nuked-opn2/ym3438.c is modified from upstream, see third_party/PINS.md and the top of that file);
plugins/chip/nuked  pump's wrappers, the interface (pump_nuked.h) and Makefile.libs, the build rules for the three libraries alone.
Build all three with make and a C compiler (no other tools or frameworks are needed):
  make -C plugins/chip/nuked -f Makefile.libs
The libraries land in plugins/chip/nuked/build/. Put them where the plugin looks (see THIRD_PARTY_NOTICES.md), or point
PUMP_CHIP_NUKED_DIR at that folder. (plugins/chip/Makefile is the plugin's own build, which also needs the DPF framework.)
T
