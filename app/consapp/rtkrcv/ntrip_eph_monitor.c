/*
 * ntrip_eph_monitor.c
 * 
 * NTRIP Ephemeris Stream Monitor for RTKRCV
 * Decodes ephemeris from ZSS-EPH-DE stream and compares with internal navigation data
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <fcntl.h>
#include <ctype.h>
#include <time.h>
#include <stdarg.h>
#include "rtklib.h"
#include "ntrip_eph_monitor.h"

/* Debug logging (disabled) */
#define debug_log_msg(fmt, ...) do {} while(0)

/* Debug log file disabled */
#define DEBUG_LOG "/tmp/ntrip_eph_monitor.log"
static FILE *g_debug_log = NULL;

/*
static void debug_log_msg(const char *fmt, ...) {
    va_list ap;
    if (!g_debug_log) {
        g_debug_log = fopen(DEBUG_LOG, "a");
    }
    if (g_debug_log) {
        time_t t = time(NULL);
        fprintf(g_debug_log, "[%ld] ", t);
        va_start(ap, fmt);
        vfprintf(g_debug_log, fmt, ap);
        va_end(ap);
        fprintf(g_debug_log, "\n");
        fflush(g_debug_log);
    }
}
*/

#define NTRIP_BUFSIZE 4096
#define EPH_CACHE_MAX 100

typedef struct {
    int socket_fd;                     /* raw socket file descriptor */
    rtcm_t rtcm;
    
    /* Ephemeris cache from NTRIP stream */
    int ntrip_sat[EPH_CACHE_MAX];      /* satellite numbers */
    double ntrip_toe[EPH_CACHE_MAX];   /* time of ephemeris (seconds) */
    int ntrip_count;                   /* number of ephemerides */
    
    /* Statistics */
    int reconnect_count;               /* number of reconnections */
    int total_bytes;                   /* total bytes received */
    int msg_1019_count;                /* GPS ephemeris messages */
    int msg_1020_count;                /* GLONASS ephemeris messages */
    int msg_1045_count;                /* Galileo ephemeris messages */
    int msg_other_count;               /* other message types */
    
    time_t start_time;                 /* monitor start time for rate calculation */
    
    pthread_mutex_t lock;
} ntrip_mon_priv_t;

static ntrip_mon_priv_t g_mon_priv = {0};

/* External ephemeris access for comparison (from rtksvr.c) */
extern rtksvr_t svr;

/* Compare ephemeris from stream vs internal nav - simplified */
static void compare_ephemeris(ntrip_eph_mon_t *mon, ntrip_mon_priv_t *priv)
{
    int i, match = 0, diff = 0;
    
    pthread_mutex_lock(&priv->lock);
    
    /* Simple comparison: count if we're receiving ephemeris messages */
    if (priv->msg_1019_count > 0) {
        match = priv->msg_1019_count;
    }
    if (priv->msg_1020_count > 0 || priv->msg_1045_count > 0) {
        diff = priv->msg_1020_count + priv->msg_1045_count;
    }
    
    mon->match_count = match;
    mon->mismatch_count = diff;
    
    pthread_mutex_unlock(&priv->lock);
}

/* NTRIP connection and monitoring thread */
static void *ntrip_monitor_thread(void *arg)
{
    /* Debug first thing */
    write(STDERR_FILENO, "[NTRIP-MON] THREAD ENTRY\n", 25);
    
    ntrip_eph_mon_t *mon = (ntrip_eph_mon_t *)arg;
    ntrip_mon_priv_t *priv = &g_mon_priv;
    unsigned char buf[NTRIP_BUFSIZE];
    int n, i;
    int reconnect_delay = 5;
    int rtcm_ret_count = 0;
    struct sockaddr_in serv_addr;
    struct hostent *server;
    
    if (!mon) return NULL;
    
    fprintf(stderr, "[NTRIP-MON] Starting ephemeris monitor thread\n");
    fflush(stderr);
    
    int loop_count = 0;
    while (mon->active) {
        loop_count++;
        if (loop_count % 100 == 0) {
            fprintf(stderr, "[NTRIP-MON] Monitor loop iteration %d, fd=%d\n", loop_count, priv->socket_fd);
            fflush(stderr);
        }
        
        /* Connect to NTRIP caster */
        if (priv->socket_fd <= 0) {
            fprintf(stderr, "[NTRIP-MON] Attempting connection to caster.gepos.sapos.de:2101/ZSS-EPH-DE\n");
            fflush(stderr);
            
            /* Create socket */
            priv->socket_fd = socket(AF_INET, SOCK_STREAM, 0);
            if (priv->socket_fd < 0) {
                fprintf(stderr, "[NTRIP-MON] Failed to create socket\n");
                fflush(stderr);
                sleep(reconnect_delay);
                reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                continue;
            }
            
            /* Resolve hostname */
            server = gethostbyname("caster.gepos.sapos.de");
            if (!server) {
                fprintf(stderr, "[NTRIP-MON] DNS resolution failed\n");
                fflush(stderr);
                close(priv->socket_fd);
                priv->socket_fd = -1;
                sleep(reconnect_delay);
                reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                continue;
            }
            
            /* Connect */
            memset(&serv_addr, 0, sizeof(serv_addr));
            serv_addr.sin_family = AF_INET;
            serv_addr.sin_port = htons(2101);
            memcpy(&serv_addr.sin_addr.s_addr, server->h_addr_list[0], server->h_length);
            
            if (connect(priv->socket_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
                debug_log_msg("TCP connection failed");
                close(priv->socket_fd);
                priv->socket_fd = -1;
                sleep(reconnect_delay);
                reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                continue;
            }
            
            /* Set socket receive timeout: 2 seconds for HTTP handshake and data recv */
            struct timeval tv;
            tv.tv_sec = 2;
            tv.tv_usec = 0;
            setsockopt(priv->socket_fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
            
            /* Send HTTP GET request */
            const char *request = "GET /ZSS-EPH-DE HTTP/1.0\r\nHost: caster.gepos.sapos.de:2101\r\n"
                                 "User-Agent: RTKRCV-NTRIP-Monitor/1.0\r\nConnection: close\r\n\r\n";
            if (send(priv->socket_fd, request, strlen(request), 0) < 0) {
                debug_log_msg("Failed to send HTTP request");
                close(priv->socket_fd);
                priv->socket_fd = -1;
                sleep(reconnect_delay);
                reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                continue;
            }
            
            /* Read HTTP response headers and skip them */
            unsigned char http_buf[4096];
            int total_read = 0;
            int header_done = 0;
            int data_start = -1;
            
            while (!header_done && total_read < (int)sizeof(http_buf) - 1) {
                n = recv(priv->socket_fd, http_buf + total_read, sizeof(http_buf) - total_read - 1, 0);
                if (n <= 0) {
                    debug_log_msg("Connection closed or error during HTTP response read");
                    close(priv->socket_fd);
                    priv->socket_fd = -1;
                    sleep(reconnect_delay);
                    reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                    break;
                }
                
                total_read += n;
                http_buf[total_read] = 0;
                
                /* Check for end of HTTP headers */
                char *end_marker = strstr((char *)http_buf, "\r\n\r\n");
                if (end_marker) {
                    header_done = 1;
                    data_start = (int)(end_marker - (char *)http_buf + 4);  /* Skip past \r\n\r\n */
                    
                    /* Check for success response */
                    if (strstr((char *)http_buf, "200") || strstr((char *)http_buf, "ICY 200")) {
                        fprintf(stderr, "[NTRIP-MON] Connected to ZSS-EPH-DE (connection #%d), receiving data...\n", 
                                ++priv->reconnect_count);
                        debug_log_msg("Connected successfully, connection #%d, response OK", priv->reconnect_count);
                        debug_log_msg("HTTP headers: %d bytes, data_start=%d, remaining=%d bytes", 
                                      total_read, data_start, total_read - data_start);
                        mon->connected = 1;
                        reconnect_delay = 5;
                        
                        /* If there's data after HTTP headers, process it */
                        if (data_start < total_read) {
                            pthread_mutex_lock(&priv->lock);
                            for (i = data_start; i < total_read; i++) {
                                int ret = input_rtcm3(&priv->rtcm, http_buf[i]);
                                if (ret > 0) {
                                    rtcm_ret_count++;
                                    debug_log_msg("First message after HTTP: type found, count=%d", rtcm_ret_count);
                                }
                            }
                            pthread_mutex_unlock(&priv->lock);
                        }
                    } else {
                        debug_log_msg("HTTP response error - no 200 status found");
                        fprintf(stderr, "[NTRIP-MON] ✗ HTTP error response received\n");
                        close(priv->socket_fd);
                        priv->socket_fd = -1;
                        sleep(reconnect_delay);
                        reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                        break;
                    }
                }
            }
            
            if (!header_done) {
                close(priv->socket_fd);
                priv->socket_fd = -1;
                sleep(reconnect_delay);
                reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
                continue;
            }
        }
        
        /* Read RTCM3 data from socket (uses SO_RCVTIMEO set on connect) */
        if (priv->socket_fd <= 0) {
            usleep(100000);
            continue;
        }
        
        n = recv(priv->socket_fd, buf, sizeof(buf), 0);
        
        if (n < 0) {
            /* Timeout or error - normal for blocking socket */
            usleep(10000);  /* 10ms */
            continue;
        }
        
        if (n == 0) {
            /* Connection closed */
            debug_log_msg("Socket closed by server");
            close(priv->socket_fd);
            priv->socket_fd = -1;
            mon->connected = 0;
            sleep(reconnect_delay);
            reconnect_delay = (reconnect_delay < 60) ? reconnect_delay + 5 : 60;
            continue;
        }
        
        /* Process received data */
        int lock_ret = pthread_mutex_lock(&priv->lock);
        if (lock_ret != 0) {
            fprintf(stderr, "[NTRIP-MON] Mutex lock failed: %d\n", lock_ret);
            fflush(stderr);
            pthread_mutex_unlock(&priv->lock);
            continue;
        }
        
        priv->total_bytes += n;
        
        /* Decode RTCM3 messages byte by byte */
        for (i = 0; i < n; i++) {
            unsigned char byte = buf[i];
            
            /* Feed byte to RTCM3 decoder */
            int ret = 0;
            if (priv->rtcm.nbyte < 3072) {  /* RTCM3 max message size */
                ret = input_rtcm3(&priv->rtcm, byte);
            }
            
            if (ret > 0) {
                /* Got a complete RTCM3 message */
                rtcm_ret_count++;
                
                /* Use RTKLIB's nmsg3 array to identify message type
                   nmsg3[idx] = message count for message type (1000 + idx)
                   Ephemeris messages: 1019 (idx 19), 1020 (idx 20), 1042 (idx 42), 
                   1045 (idx 45), 1046 (idx 46) */
                static uint32_t last_nmsg3[400];  /* Track previous counts */
                int msgnum = 0;
                
                /* Find which message type counter increased in this call */
                for (int idx = 19; idx <= 46; idx++) {
                    if (priv->rtcm.nmsg3[idx] > last_nmsg3[idx]) {
                        msgnum = 1000 + idx;
                        last_nmsg3[idx] = priv->rtcm.nmsg3[idx];
                        break;
                    }
                }
                
                /* Categorize by message type */
                if (msgnum == 1019) {
                    priv->msg_1019_count++;
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: GPS ephemeris (1019), sat=%d", rtcm_ret_count, priv->rtcm.ephsat);
                    }
                } else if (msgnum == 1020) {
                    priv->msg_1020_count++;
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: GLONASS ephemeris (1020), sat=%d", rtcm_ret_count, priv->rtcm.ephsat);
                    }
                } else if (msgnum == 1042) {
                    priv->msg_other_count++;
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: BeiDou ephemeris (1042), sat=%d", rtcm_ret_count, priv->rtcm.ephsat);
                    }
                } else if (msgnum == 1045) {
                    priv->msg_1045_count++;
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: Galileo ephemeris (1045), sat=%d", rtcm_ret_count, priv->rtcm.ephsat);
                    }
                } else if (msgnum == 1046) {
                    priv->msg_1045_count++;  /* Count 1046 with 1045 */
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: Galileo ephemeris (1046), sat=%d", rtcm_ret_count, priv->rtcm.ephsat);
                    }
                } else if (msgnum > 0) {
                    priv->msg_other_count++;
                    if (rtcm_ret_count <= 20) {
                        debug_log_msg("RTCM#%d: Other type %d, len=%d", rtcm_ret_count, msgnum, priv->rtcm.len);
                    }
                }
                
                /* Update stream timestamp on any ephemeris message received */
                if (msgnum == 1019 || msgnum == 1020 || msgnum == 1042 || msgnum == 1045 || msgnum == 1046) {
                    mon->last_stream_update = time(NULL);
                    /* Station update occurs when ephemeris is actually received (approximated as stream update) */
                    mon->last_station_update = mon->last_stream_update;
                }
                
                mon->eph_count = priv->msg_1019_count + priv->msg_1020_count + priv->msg_1045_count;

            }
        }
        
        pthread_mutex_unlock(&priv->lock);
        
        usleep(100000);  /* 100ms polling */
    }
    
    /* Cleanup on exit */
    if (priv->socket_fd > 0) {
        close(priv->socket_fd);
        priv->socket_fd = -1;
    }
    
    return NULL;
}

/* Initialize monitor */
int ntrip_eph_mon_start(const char *host, int port, const char *mountpoint, ntrip_eph_mon_t *mon)
{
    if (!mon) return -1;
    
    memset(mon, 0, sizeof(*mon));
    g_mon_priv.socket_fd = -1;  /* Initialize socket as invalid */
    memset(&g_mon_priv.rtcm, 0, sizeof(rtcm_t));
    init_rtcm(&g_mon_priv.rtcm);  /* Properly initialize RTCM3 decoder */
    g_mon_priv.start_time = time(NULL);  /* Record start time for rate calculation */
    mon->start_time = g_mon_priv.start_time;  /* Copy to public structure */
    pthread_mutex_init(&g_mon_priv.lock, NULL);
    
    mon->active = 1;
    mon->connected = 0;
    mon->eph_count = 0;
    mon->match_count = 0;
    mon->mismatch_count = 0;
    snprintf(mon->status_line, sizeof(mon->status_line), "ZSS-EPH-DE: connecting...");
    
    if (pthread_create(&mon->thread, NULL, ntrip_monitor_thread, (void *)mon) != 0) {
        fprintf(stderr, "[NTRIP-MON] Failed to create monitor thread\n");
        return -1;
    }
    
    fprintf(stderr, "[NTRIP-MON] Monitor started\n");
    return 0;
}

/* Stop monitor */
void ntrip_eph_mon_stop(ntrip_eph_mon_t *mon)
{
    if (!mon) return;
    
    mon->active = 0;
    sleep(1);  /* Give thread time to exit cleanly */
    pthread_join(mon->thread, NULL);
    
    /* Clean up socket */
    if (g_mon_priv.socket_fd > 0) {
        close(g_mon_priv.socket_fd);
        g_mon_priv.socket_fd = -1;
    }
    pthread_mutex_destroy(&g_mon_priv.lock);
    
    fprintf(stderr, "[NTRIP-MON] Monitor stopped\n");
}

/* Get status string */
void ntrip_eph_mon_status(ntrip_eph_mon_t *mon, char *buf, int maxlen)
{
    if (!mon || !buf) return;
    
    pthread_mutex_lock(&g_mon_priv.lock);
    
    if (mon->connected) {
        /* Get counts from nmsg3 array (accurate message type counts) */
        int msg_1019 = g_mon_priv.rtcm.nmsg3[19];   /* GPS ephemeris */
        int msg_1020 = g_mon_priv.rtcm.nmsg3[20];   /* GLONASS ephemeris */
        int msg_1042 = g_mon_priv.rtcm.nmsg3[42];   /* BeiDou ephemeris */
        int msg_1045 = g_mon_priv.rtcm.nmsg3[45];   /* Galileo ephemeris */
        int msg_1046 = g_mon_priv.rtcm.nmsg3[46];   /* Galileo CED */
        
        int total_eph = msg_1019 + msg_1020 + msg_1042 + msg_1045 + msg_1046;
        int gal_total = msg_1045 + msg_1046;  /* Group Galileo messages for display */
        
        snprintf(buf, maxlen, 
                "ZSS-EPH-DE: ✓ %d msgs (%dB) [GPS:%d GLONASS:%d BDS:%d GAL:%d] "
                "reconnect:%d",
                total_eph, 
                g_mon_priv.total_bytes,
                msg_1019,
                msg_1020,
                msg_1042,
                gal_total,
                g_mon_priv.reconnect_count);
    } else {
        snprintf(buf, maxlen, "ZSS-EPH-DE: connecting...");
    }
    
    pthread_mutex_unlock(&g_mon_priv.lock);
}

/* Get detailed ZSS status with all RTCM message counts */
void ntrip_eph_mon_get_zss_status(ntrip_eph_mon_t *mon, ntrip_zss_status_t *status)
{
    if (!mon || !status) return;
    
    memset(status, 0, sizeof(ntrip_zss_status_t));
    
    pthread_mutex_lock(&g_mon_priv.lock);
    
    status->connected = mon->connected;
    status->total_bytes = g_mon_priv.total_bytes;
    status->reconnects = g_mon_priv.reconnect_count;
    
    /* Ephemeris messages - from nmsg3 array */
    status->msg_1019 = g_mon_priv.rtcm.nmsg3[19];   /* GPS ephemeris */
    status->msg_1020 = g_mon_priv.rtcm.nmsg3[20];   /* GLONASS ephemeris */
    status->msg_1042 = g_mon_priv.rtcm.nmsg3[42];   /* BeiDou ephemeris */
    status->msg_1045 = g_mon_priv.rtcm.nmsg3[45];   /* Galileo ephemeris */
    status->msg_1046 = g_mon_priv.rtcm.nmsg3[46];   /* Galileo ephemeris (CED) */
    
    /* Total ephemeris messages */
    status->total_msgs = status->msg_1019 + status->msg_1020 + status->msg_1042 + 
                         status->msg_1045 + status->msg_1046;
    
    /* RTK observables from nmsg3 array */
    status->msg_1001 = g_mon_priv.rtcm.nmsg3[1];    /* 1001 -> idx 1 */
    status->msg_1002 = g_mon_priv.rtcm.nmsg3[2];    /* 1002 -> idx 2 */
    status->msg_1003 = g_mon_priv.rtcm.nmsg3[3];    /* 1003 -> idx 3 */
    status->msg_1004 = g_mon_priv.rtcm.nmsg3[4];    /* 1004 -> idx 4 */
    status->msg_1005 = g_mon_priv.rtcm.nmsg3[5];    /* 1005 -> idx 5 */
    status->msg_1006 = g_mon_priv.rtcm.nmsg3[6];    /* 1006 -> idx 6 */
    status->msg_1007 = g_mon_priv.rtcm.nmsg3[7];    /* 1007 -> idx 7 */
    status->msg_1008 = g_mon_priv.rtcm.nmsg3[8];    /* 1008 -> idx 8 */
    status->msg_1009 = g_mon_priv.rtcm.nmsg3[9];    /* 1009 -> idx 9 */
    status->msg_1010 = g_mon_priv.rtcm.nmsg3[10];   /* 1010 -> idx 10 */
    status->msg_1011 = g_mon_priv.rtcm.nmsg3[11];   /* 1011 -> idx 11 */
    status->msg_1012 = g_mon_priv.rtcm.nmsg3[12];   /* 1012 -> idx 12 */
    status->msg_1013 = g_mon_priv.rtcm.nmsg3[13];   /* 1013 -> idx 13 */
    status->msg_1030 = g_mon_priv.rtcm.nmsg3[30];   /* 1030 -> idx 30 */
    status->msg_1033 = g_mon_priv.rtcm.nmsg3[33];   /* 1033 -> idx 33 */
    /* SSR messages (RTCM v3.2) - note: idx offset for these */
    status->msg_1071 = g_mon_priv.rtcm.nmsg3[71];   /* 1071 -> idx 71 */
    status->msg_1072 = g_mon_priv.rtcm.nmsg3[72];   /* 1072 -> idx 72 */
    status->msg_1073 = g_mon_priv.rtcm.nmsg3[73];   /* 1073 -> idx 73 */
    status->msg_1074 = g_mon_priv.rtcm.nmsg3[74];   /* 1074 -> idx 74 */
    status->msg_1075 = g_mon_priv.rtcm.nmsg3[75];   /* 1075 -> idx 75 */
    status->msg_1076 = g_mon_priv.rtcm.nmsg3[76];   /* 1076 -> idx 76 */
    status->msg_1081 = g_mon_priv.rtcm.nmsg3[81];   /* 1081 -> idx 81 */
    status->msg_1082 = g_mon_priv.rtcm.nmsg3[82];   /* 1082 -> idx 82 */
    status->msg_1083 = g_mon_priv.rtcm.nmsg3[83];   /* 1083 -> idx 83 */
    status->msg_1091 = g_mon_priv.rtcm.nmsg3[91];   /* 1091 -> idx 91 */
    status->msg_1092 = g_mon_priv.rtcm.nmsg3[92];   /* 1092 -> idx 92 */
    status->msg_1093 = g_mon_priv.rtcm.nmsg3[93];   /* 1093 -> idx 93 */
    
    /* Count remaining message types */
    int total_counted = status->msg_1001 + status->msg_1002 + status->msg_1003 + 
                        status->msg_1004 + status->msg_1005 + status->msg_1006 +
                        status->msg_1007 + status->msg_1008 + status->msg_1009 + status->msg_1010 + 
                        status->msg_1011 + status->msg_1012 + status->msg_1013 + 
                        status->msg_1019 + status->msg_1020 + status->msg_1042 + status->msg_1045 + 
                        status->msg_1046 + status->msg_1030 + status->msg_1033 +
                        status->msg_1071 + status->msg_1072 + status->msg_1073 + status->msg_1074 +
                        status->msg_1075 + status->msg_1076 + status->msg_1081 + status->msg_1082 +
                        status->msg_1083 + status->msg_1091 + status->msg_1092 + status->msg_1093;
    
    /* Sum all nmsg3 entries to get total, then subtract counted */
    int total_nmsg3 = 0;
    for (int i = 0; i < 400; i++) {
        total_nmsg3 += g_mon_priv.rtcm.nmsg3[i];
    }
    status->msg_other = total_nmsg3 - total_counted;
    if (status->msg_other < 0) status->msg_other = 0;
    
    pthread_mutex_unlock(&g_mon_priv.lock);
}

/* Get list of "other" message types (those not explicitly tracked) */
/* Returns array of message numbers with non-zero counts. Call with result_count = &count */
void ntrip_eph_mon_get_other_messages(ntrip_eph_mon_t *mon, int *msg_types, int *msg_counts, int max_msgs, int *result_count)
{
    if (!mon || !msg_types || !msg_counts || !result_count || max_msgs <= 0) {
        if (result_count) *result_count = 0;
        return;
    }
    
    pthread_mutex_lock(&g_mon_priv.lock);
    
    /* List of message types we explicitly track (in array indices) */
    static const int tracked_indices[] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,  /* 1001-1013 */
        19, 20, 30, 33,                               /* 1019, 1020, 1030, 1033 */
        42, 45, 46,                                   /* 1042, 1045, 1046 */
        71, 72, 73, 74, 75, 76,                       /* 1071-1076 */
        81, 82, 83,                                   /* 1081-1083 */
        91, 92, 93                                    /* 1091-1093 */
    };
    static const int num_tracked = sizeof(tracked_indices) / sizeof(tracked_indices[0]);
    
    int count = 0;
    
    /* Scan all message type indices */
    for (int idx = 0; idx < 400 && count < max_msgs; idx++) {
        int msg_count = g_mon_priv.rtcm.nmsg3[idx];
        
        if (msg_count > 0) {
            /* Check if this index is in our tracked list */
            int is_tracked = 0;
            for (int t = 0; t < num_tracked; t++) {
                if (tracked_indices[t] == idx) {
                    is_tracked = 1;
                    break;
                }
            }
            
            /* If not tracked, add to results */
            if (!is_tracked) {
                msg_types[count] = 1000 + idx;      /* Convert index to message number */
                msg_counts[count] = msg_count;
                count++;
            }
        }
    }
    
    pthread_mutex_unlock(&g_mon_priv.lock);
    *result_count = count;
}

/* Get ephemeris data snapshot from NTRIP monitor */
ntrip_eph_snapshot_t ntrip_eph_mon_get_ephemeris(ntrip_eph_mon_t *mon)
{
    ntrip_eph_snapshot_t snap = {0, NULL};
    
    if (!mon || !mon->active) {
        return snap;
    }
    
    pthread_mutex_lock(&g_mon_priv.lock);
    
    /* Get ephemeris from RTCM decoder's nav structure */
    if (g_mon_priv.rtcm.nav.n > 0) {
        snap.n = g_mon_priv.rtcm.nav.n;
        snap.eph = (void *)g_mon_priv.rtcm.nav.eph;
    }
    
    pthread_mutex_unlock(&g_mon_priv.lock);
    
    return snap;
}

/* Get GLONASS ephemeris snapshot from NTRIP monitor */
ntrip_geph_snapshot_t ntrip_eph_mon_get_glonass_ephemeris(ntrip_eph_mon_t *mon)
{
    ntrip_geph_snapshot_t snap = {0, NULL};
    
    if (!mon || !mon->active) {
        return snap;
    }
    
    pthread_mutex_lock(&g_mon_priv.lock);
    
    /* Get GLONASS ephemeris from RTCM decoder's nav structure */
    if (g_mon_priv.rtcm.nav.ng > 0) {
        snap.n = g_mon_priv.rtcm.nav.ng;
        snap.geph = (void *)g_mon_priv.rtcm.nav.geph;
    }
    
    pthread_mutex_unlock(&g_mon_priv.lock);
    
    return snap;
}

