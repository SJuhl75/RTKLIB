/*------------------------------------------------------------------------------
* ubx_fwquery.c : u-blox firmware version query utility
*
*                 Queries u-blox receiver firmware via USB/serial connection
*
* usage : ubx_fwquery <device_path> [baudrate]
*
* examples:
*   ubx_fwquery /dev/ttyUSB0
*   ubx_fwquery /dev/ttyACM0 115200
*
* Copyright (C) 2026 by Stefan, All rights reserved.
*-----------------------------------------------------------------------------*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/time.h>

/* UBX protocol constants */
#define UBX_SYNC1           0xB5
#define UBX_SYNC2           0x62
#define UBX_CLASS_MON       0x0A
#define UBX_ID_MON_VER      0x04
#define UBX_CLASS_ACK       0x05
#define UBX_ID_ACK_ACK      0x01
#define UBX_ID_ACK_NAK      0x00

#define BUFLEN              512
#define TIMEOUT             3000  /* milliseconds */

/* Open serial port */
int open_serial(const char *port, int baudrate)
{
    int fd;
    struct termios tio;
    
    fd = open(port, O_RDWR | O_NOCTTY);
    if (fd < 0) {
        perror("open");
        return -1;
    }
    
    /* Get current termios settings */
    if (tcgetattr(fd, &tio) < 0) {
        perror("tcgetattr");
        close(fd);
        return -1;
    }
    
    /* Configure: 8N1, no flow control */
    tio.c_cflag = CS8 | CREAD | CLOCAL;
    tio.c_iflag = IGNBRK;
    tio.c_oflag = 0;
    tio.c_lflag = 0;
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    
    /* Set baud rate */
    switch (baudrate) {
        case 9600:   cfsetspeed(&tio, B9600); break;
        case 19200:  cfsetspeed(&tio, B19200); break;
        case 38400:  cfsetspeed(&tio, B38400); break;
        case 57600:  cfsetspeed(&tio, B57600); break;
        case 115200: cfsetspeed(&tio, B115200); break;
        default:
            fprintf(stderr, "Unsupported baud rate: %d\n", baudrate);
            close(fd);
            return -1;
    }
    
    if (tcsetattr(fd, TCSANOW, &tio) < 0) {
        perror("tcsetattr");
        close(fd);
        return -1;
    }
    
    /* Flush buffers */
    tcflush(fd, TCIOFLUSH);
    
    return fd;
}

/* Calculate UBX checksum */
void calc_checksum(unsigned char *buff, int len, unsigned char *cka, unsigned char *ckb)
{
    int i;
    *cka = 0;
    *ckb = 0;
    for (i = 2; i < len - 2; i++) {
        *cka += buff[i];
        *ckb += *cka;
    }
}

/* Build UBX MON-VER request */
int build_mon_ver_request(unsigned char *buff)
{
    int len = 8;  /* header(2) + class(1) + id(1) + length(2) + checksum(2) */
    
    buff[0] = UBX_SYNC1;
    buff[1] = UBX_SYNC2;
    buff[2] = UBX_CLASS_MON;
    buff[3] = UBX_ID_MON_VER;
    buff[4] = 0;  /* length low byte */
    buff[5] = 0;  /* length high byte */
    
    calc_checksum(buff, len, &buff[6], &buff[7]);
    
    return len;
}

/* Read with timeout */
int read_timeout(int fd, unsigned char *buff, int maxlen, int timeout_ms)
{
    struct timeval tv, tv_start;
    fd_set readfds;
    int nread = 0;
    
    gettimeofday(&tv_start, NULL);
    
    while (1) {
        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);
        
        /* Calculate remaining timeout */
        struct timeval tv_now;
        gettimeofday(&tv_now, NULL);
        long elapsed = (tv_now.tv_sec - tv_start.tv_sec) * 1000 +
                       (tv_now.tv_usec - tv_start.tv_usec) / 1000;
        
        if (elapsed >= timeout_ms) {
            break;
        }
        
        long remaining = timeout_ms - elapsed;
        tv.tv_sec = remaining / 1000;
        tv.tv_usec = (remaining % 1000) * 1000;
        
        int ret = select(fd + 1, &readfds, NULL, NULL, &tv);
        if (ret <= 0) {
            break;
        }
        
        int n = read(fd, buff + nread, maxlen - nread);
        if (n <= 0) {
            break;
        }
        
        nread += n;
        if (nread >= maxlen) {
            break;
        }
    }
    
    return nread;
}

/* Parse UBX MON-VER response */
int parse_mon_ver(unsigned char *buff, int len)
{
    unsigned char cka, ckb;
    int payload_len;
    int i;
    
    /* Check minimum length: header(2) + class(1) + id(1) + len(2) + data + checksum(2) */
    if (len < 10) {
        fprintf(stderr, "Response too short: %d bytes\n", len);
        return -1;
    }
    
    /* Verify sync bytes */
    if (buff[0] != UBX_SYNC1 || buff[1] != UBX_SYNC2) {
        fprintf(stderr, "Invalid sync bytes: 0x%02X 0x%02X\n", buff[0], buff[1]);
        return -1;
    }
    
    /* Verify class and id */
    if (buff[2] != UBX_CLASS_MON || buff[3] != UBX_ID_MON_VER) {
        fprintf(stderr, "Unexpected message: class=0x%02X id=0x%02X\n", buff[2], buff[3]);
        return -1;
    }
    
    /* Extract payload length (little-endian) */
    payload_len = buff[4] | (buff[5] << 8);
    
    /* Verify total length */
    if (len < 8 + payload_len) {
        fprintf(stderr, "Incomplete response: got %d, expected %d\n", len, 8 + payload_len);
        return -1;
    }
    
    /* Verify checksum */
    calc_checksum(buff, 8 + payload_len, &cka, &ckb);
    if (cka != buff[6 + payload_len] || ckb != buff[7 + payload_len]) {
        fprintf(stderr, "Checksum error\n");
        return -1;
    }
    
    /* Parse response */
    unsigned char *payload = buff + 6;
    
    printf("\n=== u-blox Receiver Firmware Information ===\n\n");
    
    /* Software version (30 bytes): "s/w version: HHR.LL.BBBBB" */
    printf("Software Version: ");
    for (i = 0; i < 30 && payload[i] != '\0'; i++) {
        printf("%c", payload[i]);
    }
    printf("\n");
    
    /* Hardware version (10 bytes) */
    printf("Hardware Version: ");
    for (i = 30; i < 40 && payload[i] != '\0'; i++) {
        printf("%c", payload[i]);
    }
    printf("\n");
    
    /* ROM version (30 bytes) - if present */
    if (payload_len > 40) {
        printf("ROM Version: ");
        for (i = 40; i < 70 && i - 40 < payload_len - 40 && payload[i] != '\0'; i++) {
            printf("%c", payload[i]);
        }
        printf("\n");
    }
    
    /* Product ID (30 bytes) - if present */
    if (payload_len > 70) {
        printf("Product ID: ");
        for (i = 70; i < 100 && i - 70 < payload_len - 70 && payload[i] != '\0'; i++) {
            printf("%c", payload[i]);
        }
        printf("\n");
    }
    
    /* Extended fields (if present) */
    if (payload_len > 100) {
        printf("Extended Info (%d bytes): ", payload_len - 100);
        for (i = 100; i < payload_len && i < 100 + 20; i++) {
            printf("%02X ", payload[i]);
        }
        if (payload_len - 100 > 20) {
            printf("...");
        }
        printf("\n");
    }
    
    printf("\nPayload length: %d bytes\n", payload_len);
    printf("\n");
    
    return 0;
}

int main(int argc, char *argv[])
{
    int fd, ret;
    int baudrate = 115200;  /* Default baud rate */
    unsigned char txbuff[BUFLEN], rxbuff[BUFLEN];
    int txlen, rxlen;
    
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <device_path> [baudrate]\n", argv[0]);
        fprintf(stderr, "Example: %s /dev/ttyUSB0 115200\n", argv[0]);
        fprintf(stderr, "\nSupported baud rates: 9600, 19200, 38400, 57600, 115200\n");
        return 1;
    }
    
    if (argc >= 3) {
        baudrate = atoi(argv[2]);
    }
    
    printf("Opening %s at %d baud...\n", argv[1], baudrate);
    
    fd = open_serial(argv[1], baudrate);
    if (fd < 0) {
        fprintf(stderr, "Failed to open serial port\n");
        return 1;
    }
    
    /* Give device time to stabilize */
    usleep(500000);  /* 500ms */
    
    printf("Sending MON-VER query...\n");
    
    /* Build and send request */
    txlen = build_mon_ver_request(txbuff);
    if (write(fd, txbuff, txlen) != txlen) {
        perror("write");
        close(fd);
        return 1;
    }
    
    printf("Waiting for response...\n");
    
    /* Read response */
    rxlen = read_timeout(fd, rxbuff, sizeof(rxbuff), TIMEOUT);
    close(fd);
    
    if (rxlen <= 0) {
        fprintf(stderr, "No response from device (timeout after %d ms)\n", TIMEOUT);
        fprintf(stderr, "\nTroubleshooting:\n");
        fprintf(stderr, "  1. Check device is connected: lsusb\n");
        fprintf(stderr, "  2. Verify device path: ls -la %s\n", argv[1]);
        fprintf(stderr, "  3. Check permissions: sudo ubx_fwquery %s\n", argv[1]);
        fprintf(stderr, "  4. Try different baud rate: ubx_fwquery %s 9600\n", argv[1]);
        return 1;
    }
    
    printf("Received %d bytes\n", rxlen);
    
    /* Parse response */
    ret = parse_mon_ver(rxbuff, rxlen);
    
    if (ret < 0) {
        fprintf(stderr, "Failed to parse response\n");
        printf("Raw data (%d bytes):\n", rxlen);
        for (int i = 0; i < rxlen && i < 128; i++) {
            printf("%02X ", rxbuff[i]);
            if ((i + 1) % 16 == 0) printf("\n");
        }
        printf("\n");
        return 1;
    }
    
    return 0;
}
