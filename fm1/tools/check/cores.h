/* the platform's calls dsp.c makes, for the checks: the second core as a thread of its own (THREADS), or its job done at once */
#pragma once
#include <stdint.h>
uint32_t plat_ticks24(void) { return 0u; }
int plat_cpu2_on(void) { return 1; }
#ifdef THREADS
#include <pthread.h>
#include <semaphore.h>
static sem_t c2_go, c2_done;
static void (*c2_fn)(uint32_t);
static uint32_t c2_arg;
static void *c2_loop(void *x) { for (;;) { sem_wait(&c2_go); c2_fn(c2_arg); sem_post(&c2_done); } return x; }
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    static int up;
    static pthread_t t;
    if (up < 0) return 0;                /* (it could not be started: the render does both halves) */
    if (!up) up = !sem_init(&c2_go, 0, 0) && !sem_init(&c2_done, 0, 0) && !pthread_create(&t, 0, c2_loop, 0) ? 1 : -1;
    if (up < 0) return 0;
    c2_fn = fn; c2_arg = arg; sem_post(&c2_go);
    return 1;
}
int plat_cpu2_wait(void) { sem_wait(&c2_done); return 0; }
#else
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg) { fn(arg); return 1; }
int plat_cpu2_wait(void) { return 0; }
#endif
