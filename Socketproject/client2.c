// client2.c
// Receiver + error checker - Windows
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdint.h>

#pragma comment(lib, "ws2_32.lib")
#define SERVER_ADDR "127.0.0.1"
#define SERVER_PORT 8080

/* ---------- same algorithms as client1 (for checking) ---------- */

int compute_parity(const unsigned char *data, size_t len) {
    int ones = 0;
    for (size_t i=0;i<len;i++) {
        unsigned char c = data[i];
        for (int b=0;b<8;b++) if (c & (1<<b)) ones++;
    }
    return ones % 2;
}

void compute_2d_parity(const unsigned char *data, size_t len, char *out, size_t outlen) {
    int cols = 8;
    int rows = (int)((len + cols - 1) / cols);
    unsigned char *buf = (unsigned char*)malloc(rows*cols);
    memset(buf, 0, rows*cols);
    for (size_t i=0;i<len;i++) buf[i] = data[i];

    char tmp[4096]; tmp[0]=0;
    for (int r=0;r<rows;r++) {
        int ones=0;
        for (int c=0;c<cols;c++) {
            unsigned char x = buf[r*cols + c];
            for (int b=0;b<8;b++) if (x & (1<<b)) ones++;
        }
        char t[3]; sprintf(t, "%d", ones%2); strcat(tmp,t);
    }
    for (int c=0;c<cols;c++) {
        int ones=0;
        for (int r=0;r<rows;r++) {
            unsigned char x = buf[r*cols + c];
            for (int b=0;b<8;b++) if (x & (1<<b)) ones++;
        }
        char t[3]; sprintf(t, "%d", ones%2); strcat(tmp,t);
    }
    free(buf);
    strncpy(out, tmp, outlen-1); out[outlen-1]=0;
}

uint16_t crc16_ccitt(const unsigned char *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i=0;i<len;i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j=0;j<8;j++) {
            if (crc & 0x8000) crc = (crc << 1) ^ 0x1021;
            else crc <<= 1;
        }
    }
    return crc & 0xFFFF;
}

uint16_t internet_checksum(const unsigned char *data, size_t len) {
    uint32_t sum = 0;
    size_t i = 0;
    for (; i+1 < len; i+=2) {
        uint16_t w = (data[i] << 8) | data[i+1];
        sum += w;
        if (sum & 0x10000) sum = (sum & 0xFFFF) + 1;
    }
    if (i < len) {
        uint16_t w = (data[i] << 8);
        sum += w;
        if (sum & 0x10000) sum = (sum & 0xFFFF) + 1;
    }
    return (uint16_t)(~sum & 0xFFFF);
}

unsigned char hamming74_encode_nibble(unsigned char d) {
    unsigned char d0=(d>>0)&1, d1=(d>>1)&1, d2=(d>>2)&1, d3=(d>>3)&1;
    unsigned char p1 = d0 ^ d1 ^ d3;
    unsigned char p2 = d0 ^ d2 ^ d3;
    unsigned char p3 = d1 ^ d2 ^ d3;
    unsigned char code = (p1<<6) | (p2<<5) | (d0<<4) | (p3<<3) | (d1<<2) | (d2<<1) | (d3<<0);
    return code;
}

void compute_hamming74_hex(const unsigned char *data, size_t len, char *out, size_t outlen) {
    char tmp[8192]; tmp[0]=0;
    for (size_t i=0;i<len;i++) {
        unsigned char b = data[i];
        unsigned char h = (b>>4)&0x0F, l = b & 0x0F;
        unsigned char e1 = hamming74_encode_nibble(h);
        unsigned char e2 = hamming74_encode_nibble(l);
        char s[6]; sprintf(s, "%02X%02X", e1, e2);
        strcat(tmp, s);
    }
    strncpy(out, tmp, outlen-1); out[outlen-1]=0;
}

/* ---------- main ---------- */

int main() {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2,2), &w) != 0) { printf("WSAStartup failed\n"); return 1; }

    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) { printf("socket fail\n"); WSACleanup(); return 1; }

    struct sockaddr_in serv;
    serv.sin_family = AF_INET;
    serv.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, SERVER_ADDR, &serv.sin_addr);

    if (connect(s, (struct sockaddr*)&serv, sizeof(serv)) == SOCKET_ERROR) {
        printf("connect failed\n"); closesocket(s); WSACleanup(); return 1;
    }

    char packet[16384]; memset(packet,0,sizeof(packet));
    int n = recv(s, packet, sizeof(packet)-1, 0);
    if (n <= 0) { printf("recv failed or no data\n"); closesocket(s); WSACleanup(); return 1; }
    packet[n] = '\0';

    char data[8192], method[128], incomingControl[8192];
    data[0]=method[0]=incomingControl[0]=0;
    sscanf(packet, "%[^|]|%[^|]|%s", data, method, incomingControl);

    printf("Gelen paket: %s\n", packet);
    printf("Received Data : %s\n", data);
    printf("Method : %s\n", method);
    printf("Sent Check Bits : %s\n", incomingControl);

    char computed[16384]; computed[0]=0;

    if (_stricmp(method, "PARITY")==0) {
        sprintf(computed, "%d", compute_parity((unsigned char*)data, strlen(data)));
    } else if (_stricmp(method, "2DPARITY")==0) {
        compute_2d_parity((unsigned char*)data, strlen(data), computed, sizeof(computed));
    } else if (_stricmp(method, "CRC16")==0) {
        sprintf(computed, "%04X", crc16_ccitt((unsigned char*)data, strlen(data)));
    } else if (_stricmp(method, "HAMMING")==0) {
        compute_hamming74_hex((unsigned char*)data, strlen(data), computed, sizeof(computed));
    } else if (_stricmp(method, "ICHECK")==0) {
        sprintf(computed, "%04X", internet_checksum((unsigned char*)data, strlen(data)));
    } else {
        // unknown: treat as parity
        sprintf(computed, "%d", compute_parity((unsigned char*)data, strlen(data)));
    }

    printf("Computed Check Bits : %s\n", computed);

    if (strcmp(incomingControl, computed) == 0) printf("Status : DATA CORRECT\n");
    else printf("Status : DATA CORRUPTED\n");

    closesocket(s);
    WSACleanup();
    return 0;
}
