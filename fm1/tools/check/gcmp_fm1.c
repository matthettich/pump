/* the FM-1's half of gcmp.cpp */
#include "../../app/dsp.c"
#include "cores.h"
int fm_np(void) { return GS_NPRESET; }
const char *fm_nm(int p) { return GS_PRESET[p].name; }
float fm_r[256 * 516];
float fm_v(int p, int i) { return GS_PRESET[p].v[i]; }
void fm_go(int p, float *o, int n, const int *ev, int ne)
{
    float A[256], B[256];
    int i, j, k;
    dsp_init(); dsp_set(ENG_GLOSS, GS_PRESET[p].v, 1); dsp_render(A, B, 256); gs.lph = gs.lheld = 0.0f;         /* (the plugin's begins with the first note) */
    for (i = 0; i + 256 <= n; i += 256) {
        for (k = 0; k < ne; k++) if (ev[3 * k] >= i && ev[3 * k] < i + 256) { int q = ev[3 * k + 1]; dsp_midi(q < 0 ? 0x80 : 0x90, q < 0 ? -q : q, ev[3 * k + 2]); }
        dsp_render(A, B, 256);
        for (j = 0; j < 256; j++) o[i + j] = A[j], fm_r[i + j] = B[j];
    }
}
