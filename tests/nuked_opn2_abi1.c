/* test stand-in for an OLD (interface version 1) replacement of the OPN2 library: exports the whole pumpnk interface, does nothing.
 * test_chip checks that the loader refuses it (OPN2 is version 2). Not part of the product. */
#include "pump_nuked.h"
int pumpnk_abi(void) { return 1; }
const char* pumpnk_name(void) { return "old opn2"; }
double pumpnk_rate(void) { return 53267.0; }
pumpnk_chip* pumpnk_create(void) { return (pumpnk_chip*)0; }
void pumpnk_destroy(pumpnk_chip* c) { (void)c; }
void pumpnk_reset(pumpnk_chip* c, uint32_t a) { (void)c; (void)a; }
void pumpnk_write(pumpnk_chip* c, uint32_t r, uint32_t v) { (void)c; (void)r; (void)v; }
void pumpnk_flush(pumpnk_chip* c) { (void)c; }
void pumpnk_dac(pumpnk_chip* c, uint32_t m) { (void)c; (void)m; }
void pumpnk_frames(pumpnk_chip* c, float* o, uint32_t n) { (void)c; (void)o; (void)n; }
