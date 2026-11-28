/*
 * ntrip_eph_monitor.h
 * 
 * NTRIP Ephemeris Stream Monitor for RTKRCV
 * Monitors ZSS-EPH-DE stream and compares with internal ephemeris
 */

#ifndef NTRIP_EPH_MONITOR_H
#define NTRIP_EPH_MONITOR_H

#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int sat;              /* satellite number (1-32 for GPS) */
    int week;             /* GPS week */
    double toe;           /* time of ephemeris (seconds of week) */
    double toc;           /* clock data reference time (seconds of week) */
    double a;             /* semi-major axis (m) */
    int source;           /* 0:internal, 1:ntrip */
} eph_snapshot_t;

typedef struct {
    pthread_t thread;
    int active;
    int connected;
    int eph_count;        /* ephemerides received from NTRIP */
    int match_count;      /* ephemerides matching internal nav */
    int mismatch_count;   /* ephemerides different from internal */
    time_t start_time;    /* monitor start time for rate calculation */
    time_t last_station_update;  /* dP: last physical station update time */
    time_t last_stream_update;   /* dS: last stream update time */
    double total_fitness_score;  /* cumulative fitness score across all satellites */
    int total_satellites;        /* count of satellites in last calculation */
    double quality_percentage;   /* Ephemeris Quality as percentage (0-100) */
    char status_line[256];
} ntrip_eph_mon_t;

/* Initialize NTRIP ephemeris monitor */
int ntrip_eph_mon_start(const char *host, int port, const char *mountpoint, ntrip_eph_mon_t *mon);

/* Stop monitor and cleanup */
void ntrip_eph_mon_stop(ntrip_eph_mon_t *mon);

/* Get current status as formatted string */
void ntrip_eph_mon_status(ntrip_eph_mon_t *mon, char *buf, int maxlen);

/* Get detailed ZSS status information including all RTCM message types */
typedef struct {
    int connected;
    int total_msgs;
    int total_bytes;
    /* Ephemeris messages */
    int msg_1019;      /* GPS ephemeris */
    int msg_1020;      /* GLONASS ephemeris */
    int msg_1042;      /* BeiDou ephemeris */
    int msg_1045;      /* Galileo ephemeris */
    int msg_1046;      /* Galileo ephemeris (CED) */
    /* RTK observables */
    int msg_1001;      /* GPS RTK observables */
    int msg_1002;      /* GPS extended RTK */
    int msg_1003;      /* GPS network RTK */
    int msg_1004;      /* GPS network extended RTK */
    int msg_1009;      /* GLONASS RTK observables */
    int msg_1010;      /* GLONASS extended RTK */
    int msg_1011;      /* GLONASS network RTK */
    int msg_1012;      /* GLONASS network extended RTK */
    /* Additional common message types */
    int msg_1005;      /* Stationary RTK reference station */
    int msg_1006;      /* Stationary RTK reference station with height */
    int msg_1007;      /* Antenna descriptor */
    int msg_1008;      /* Antenna descriptor record */
    int msg_1013;      /* System parameters */
    int msg_1030;      /* Network RTK GPS geometric correction */
    int msg_1033;      /* Network RTK GPS control message */
    int msg_1071;      /* Full GPS raw observation data */
    int msg_1072;      /* Extended GPS raw observation data */
    int msg_1073;      /* GPS signal data */
    int msg_1074;      /* Full GLONASS raw observation data */
    int msg_1075;      /* Extended GLONASS raw observation data */
    int msg_1076;      /* GLONASS signal data */
    int msg_1081;      /* Full Galileo raw observation data */
    int msg_1082;      /* Extended Galileo raw observation data */
    int msg_1083;      /* Galileo signal data */
    int msg_1091;      /* Full BeiDou raw observation data */
    int msg_1092;      /* Extended BeiDou raw observation data */
    int msg_1093;      /* BeiDou signal data */
    /* Aggregate counters */
    int msg_other;     /* All other message types not explicitly tracked */
    int reconnects;
} ntrip_zss_status_t;

void ntrip_eph_mon_get_zss_status(ntrip_eph_mon_t *mon, ntrip_zss_status_t *status);

/* Get list of "other" message types (those not explicitly tracked) */
/* Returns arrays of message type numbers and their counts. Call with max_msgs to limit results */
void ntrip_eph_mon_get_other_messages(ntrip_eph_mon_t *mon, int *msg_types, int *msg_counts, int max_msgs, int *result_count);

/* Get ephemeris data snapshot from NTRIP monitor (nav_t structure for display) */
typedef struct {
    int n;              /* number of ephemerides */
    void *eph;          /* pointer to ephemeris array (eph_t) */
} ntrip_eph_snapshot_t;

ntrip_eph_snapshot_t ntrip_eph_mon_get_ephemeris(ntrip_eph_mon_t *mon);

/* Get GLONASS ephemeris data snapshot from NTRIP monitor */
typedef struct {
    int n;              /* number of GLONASS ephemerides */
    void *geph;         /* pointer to GLONASS ephemeris array (geph_t) */
} ntrip_geph_snapshot_t;

ntrip_geph_snapshot_t ntrip_eph_mon_get_glonass_ephemeris(ntrip_eph_mon_t *mon);

#ifdef __cplusplus
}
#endif

#endif /* NTRIP_EPH_MONITOR_H */
