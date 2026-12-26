/* load <engine 0-6> <preset> <notes 0-6> <blocks>: renders that much, for a profiler
 * gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include load.c ../../app/dsp.c ../../app/zip_frames.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include "../../app/dsp.h"
#include "cores.h"
int main(int c, char **v)
{
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
    static const int N[NENG] = {OR_NPRESET, MO_NPRESET, WO_NPRESET, ZI_NPRESET, CO_NPRESET, AC_NPRESET, OL_NPRESET, GS_NPRESET}, NOTE[6] = {48, 55, 60, 63, 67, 70};
    float L[256], R[256];
    int a[4], i, b;
    for (i = 0; i < 4; i++) {
        char *end = 0;
        a[i] = c == 5 ? (int)strtol(v[i + 1], &end, 10) : -1;
        if (c != 5 || end == v[i + 1] || *end || a[i] < 0) { fprintf(stderr, "load <engine 0-6> <preset> <notes 0-6> <blocks>\n"); return 2; }
    }
    if (a[0] >= NENG || a[1] >= N[a[0]] || a[2] > 6) { fprintf(stderr, "no such engine, preset or number of notes\n"); return 2; }
    dsp_init(); dsp_set(a[0], T[a[0]][a[1]].v, 1); dsp_render(L, R, 256);
    for (i = 0; i < a[2]; i++) dsp_midi(0x90, (uint32_t)NOTE[i], 100);
    for (b = 0; b < a[3]; b++) dsp_render(L, R, 256);
    printf("%s v%d\n", T[a[0]][a[1]].name, dsp_view.voices);
    return 0;
}
