#!/bin/sh
# Puts what the LGPL-2.1 asks for next to the pump CHIP Nuked libraries into a release folder: the licence text, and the complete
# corresponding source (the unchanged Nuked cores, pump's wrappers and interface header, and the build rules) so the libraries can be
# rebuilt and replaced. Usage: sh tools/package-nuked-source.sh <release folder>
set -e
dest="$1/pump-CHIP-nuked-source"
[ -n "$1" ] || { echo "usage: $0 <release folder>" >&2; exit 2; }
mkdir -p "$dest/plugins/chip" "$dest/third_party"
cp third_party/nuked-opl3/LICENSE "$1/pump-CHIP-nuked-LICENSE-LGPL-2.1.txt"
cp -R third_party/nuked-opl3 third_party/nuked-opn2 third_party/nuked-opm "$dest/third_party/"
cp -R plugins/chip/nuked "$dest/plugins/chip/"
cp plugins/chip/Makefile "$dest/plugins/chip/Makefile"
cp THIRD_PARTY_NOTICES.md "$dest/"
cat > "$dest/README.txt" <<'T'
Corresponding source of the three pump CHIP libraries (libpump_nuked_opl3 / _opn2 / _opm, LGPL-2.1-or-later):
third_party/nuked-*  the Nuked cores, unchanged;  plugins/chip/nuked  pump's wrappers and interface (pump_nuked.h);
plugins/chip/Makefile  the build rules (the NK_RULE section). Build one with a C compiler:
  cc -O2 -fPIC -fvisibility=hidden -Iplugins/chip/nuked -Ithird_party/nuked-opl3 -shared -o libpump_nuked_opl3.so \
     plugins/chip/nuked/pump_nuked_opl3.c third_party/nuked-opl3/opl3.c
and put the result where the plugin looks (see THIRD_PARTY_NOTICES.md), or point PUMP_CHIP_NUKED_DIR at its folder.
T
