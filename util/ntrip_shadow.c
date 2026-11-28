/*
 * NTRIP Shadow Ephemeris Lookup
 * 
 * Connects to ZSS-EPH-DE NTRIP stream and compares ephemeris data
 * with RTKLIB's internal ephemeris store for debugging.
 * 
 * Compile:
 *   gcc -o ntrip_shadow ntrip_shadow.c ../src/rtcm3.c ../src/rtcm.c \
 *       ../src/stream.c ../src/rtkcmn.c ../src/ephemeris.c ../src/trace.c \
 *       -I../src -lm -lpthread
 * 
 * Usage:
 *   ./ntrip_shadow localhost:2103/VRS
 *   ./ntrip_shadow caster.gepos.sapos.de:2101/ZSS-EPH-DE
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include "../src/rtklib.h"

#define MAXSAT 256
#define MAXEPH 1000
#define BUFFSIZE 8192

typedef struct {
    int sat;
    eph_t eph_ntrip;
    eph_t eph_internal;
    int match;
    double toe_diff;  /* seconds */
    double week_diff;
} eph_compare_t;

typedef struct {
    stream_t stream;
    rtcm_t rtcm;
    nav_t nav;
    eph_compare_t comparisons[MAXSAT];
    int n_comparisons;
    pthread_mutex_t lock;
} shadow_state_t;

/* Read NTRIP stream and decode ephemeris */
void* ntrip_reader_thread(void *arg) {
    shadow_state_t *state = (shadow_state_t *)arg;
    unsigned char buff[BUFFSIZE];
    int len;
    
    printf("[NTRIP-SHADOW] Starting ephemeris reader thread...\n");
    
    while (1) {
        len = strread(state->stream.port, buff, BUFFSIZE);
        
        if (len > 0) {
            pthread_mutex_lock(&state->lock);
            
            /* Decode RTCM3 messages */
            for (int i = 0; i < len; i++) {
                if (input_rtcm3(&state->rtcm, buff[i]) == 1) {
                    /* Complete message received */
                    
                    /* Extract ephemeris from decoded message */
                    if (state->rtcm.msgtype[0] == '1' && 
                        state->rtcm.msgtype[1] == '0' &&
                        state->rtcm.msgtype[2] == '1' &&
                        state->rtcm.msgtype[3] == '9') {
                        
                        /* GPS Ephemeris (MT1019) */
                        printf("[NTRIP-EPH] MT1019 (GPS) decoded\n");
                        
                        /* Ephemeris data is in state->nav.eph[] */
                        for (int sat_idx = 0; sat_idx < state->nav.n; sat_idx++) {
                            int sat = state->nav.eph[sat_idx].sat;
                            if (sat >= 1 && sat <= 32) {
                                printf("[NTRIP-SAT] G%02d: toe=%d week=%d\n",
                                    sat, (int)state->nav.eph[sat_idx].toe, 
                                    (int)state->nav.eph[sat_idx].week);
                            }
                        }
                    }
                }
            }
            
            pthread_mutex_unlock(&state->lock);
        } else if (len < 0) {
            printf("[NTRIP-ERROR] Stream read error: %d\n", len);
            sleep(1);
        }
        
        usleep(10000);  /* 10ms */
    }
    
    return NULL;
}

/* Compare ephemeris from two sources */
void compare_ephemeris(const eph_t *eph_ntrip, const eph_t *eph_internal) {
    if (eph_ntrip->sat != eph_internal->sat) {
        printf("[COMPARE] ERROR: Satellite mismatch\n");
        return;
    }
    
    int sat = eph_ntrip->sat;
    double toe_diff = fabs(eph_ntrip->toe - eph_internal->toe);
    double week_diff = fabs((double)eph_ntrip->week - (double)eph_internal->week);
    
    printf("[COMPARE-G%02d]\n", sat);
    printf("  NTRIP:    week=%4d toe=%6d (%.0f hours old)\n",
        eph_ntrip->week, (int)eph_ntrip->toe,
        (604800.0 - eph_ntrip->toe) / 3600.0);
    printf("  Internal: week=%4d toe=%6d (%.0f hours old)\n",
        eph_internal->week, (int)eph_internal->toe,
        (604800.0 - eph_internal->toe) / 3600.0);
    printf("  Diff:     week=%+.0f toe=%+.0f seconds\n",
        week_diff, toe_diff);
    
    /* Check Keplerian elements */
    double sqrt_a_diff = fabs(eph_ntrip->A - eph_internal->A);
    double e_diff = fabs(eph_ntrip->e - eph_internal->e);
    double m0_diff = fabs(eph_ntrip->M0 - eph_internal->M0);
    
    if (sqrt_a_diff > 0.1) printf("  ⚠ sqrt(a) differs: %.3f m\n", sqrt_a_diff);
    if (e_diff > 1e-6) printf("  ⚠ e differs: %.2e\n", e_diff);
    if (m0_diff > 1e-6) printf("  ⚠ M0 differs: %.2e\n", m0_diff);
    
    if (toe_diff < 1.0 && week_diff < 0.5 && sqrt_a_diff < 0.1) {
        printf("  ✓ MATCH\n");
    } else {
        printf("  ✗ MISMATCH\n");
    }
}

int main(int argc, char *argv[]) {
    shadow_state_t state;
    pthread_t tid;
    char url[256];
    
    if (argc < 2) {
        printf("Usage: ntrip_shadow <url>\n");
        printf("Example: ntrip_shadow localhost:2103/VRS\n");
        printf("Example: ntrip_shadow caster.gepos.sapos.de:2101/ZSS-EPH-DE\n");
        return 1;
    }
    
    snprintf(url, sizeof(url), "ntrip://%s", argv[1]);
    
    printf("[NTRIP-SHADOW] Connecting to %s\n", url);
    
    /* Initialize state */
    memset(&state, 0, sizeof(state));
    pthread_mutex_init(&state.lock, NULL);
    
    /* Initialize RTCM decoder */
    init_rtcm(&state.rtcm);
    state.nav.n = 0;
    state.nav.ng = 0;
    state.nav.ne = 0;
    state.nav.ns = 0;
    
    /* Connect to stream */
    if (stropen(&state.stream, STR_NTRIP, STR_MODE_R, url) < 0) {
        printf("[ERROR] Failed to connect to %s\n", url);
        return 1;
    }
    
    printf("[NTRIP-SHADOW] Connected! Now monitoring ephemeris...\n");
    printf("[NTRIP-SHADOW] Press Ctrl+C to exit\n\n");
    
    /* Start reader thread */
    pthread_create(&tid, NULL, ntrip_reader_thread, &state);
    
    /* Main thread: periodic status output */
    int count = 0;
    while (1) {
        sleep(10);
        
        pthread_mutex_lock(&state.lock);
        printf("\n[NTRIP-SHADOW] Status (iteration %d):\n", ++count);
        printf("  Ephemerides received: %d GPS, %d GLONASS, %d Galileo\n",
            state.nav.n, state.nav.ng, state.nav.ne);
        printf("  Last RTCM msg type: %s\n", state.rtcm.msgtype);
        printf("  Last RTCM message ID: %d\n", state.rtcm.len);
        pthread_mutex_unlock(&state.lock);
    }
    
    strclose(&state.stream);
    return 0;
}
