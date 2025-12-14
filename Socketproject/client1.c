// client1.c
// Sender (Client 1) - Windows (winsock)
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdint.h>

#pragma comment(lib, "ws2_32.lib")
#define SERVER_ADDR "127.0.0.1"
#define SERVER_PORT 8080

/* ---------- Utility / algorithms ---------- */

int compute_parity(const unsigned char *data, size_t len) {
    int ones = 0;
    for (size_t i=0;i<len;i++) {
        unsigned char c = data[i];
        for (int b=0;b<8;b++) if (c & (1<<b)) ones++;
    }
    return ones % 2; // 0 = even, 1 = odd
}

void compute_2d_parity(const unsigned char *data, size_t len, char *out, size_t outlen) {
    int cols = 8;
    int rows = (int)((len + cols - 1) / cols);
    unsigned char *buf = (unsigned char*)malloc(rows*cols);
    memset(buf, 0, rows*cols);
    for (size_t i=0;i<len;i++) buf[i] = data[i];

    // row parities then col parities as bits string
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

/* Hamming(7,4) encode a nibble (0..15) -> 7-bit code in low 7 bits */
unsigned char hamming74_encode_nibble(unsigned char d) {
    unsigned char d0=(d>>0)&1, d1=(d>>1)&1, d2=(d>>2)&1, d3=(d>>3)&1;
    unsigned char p1 = d0 ^ d1 ^ d3;
    unsigned char p2 = d0 ^ d2 ^ d3;
    unsigned char p3 = d1 ^ d2 ^ d3;
    unsigned char code = (p1<<6) | (p2<<5) | (d0<<4) | (p3<<3) | (d1<<2) | (d2<<1) | (d3<<0);
    return code;
}

void compute_hamming74(const unsigned char *data, size_t len, char *out, size_t outlen) {
    // produce hex string: for each byte produce two hex bytes (encoded nibble1, nibble2)
    char tmp[8192]; tmp[0]=0;
    for (size_t i=0;i<len;i++) {
        unsigned char b = data[i];
        unsigned char high = (b >> 4) & 0x0F;
        unsigned char low = b & 0x0F;
        unsigned char e1 = hamming74_encode_nibble(high);
        unsigned char e2 = hamming74_encode_nibble(low);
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
    if (s == INVALID_SOCKET) { printf("socket failed\n"); WSACleanup(); return 1; }

    struct sockaddr_in serv;
    serv.sin_family = AF_INET;
    serv.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, SERVER_ADDR, &serv.sin_addr);

    if (connect(s, (struct sockaddr*)&serv, sizeof(serv)) == SOCKET_ERROR) {
        printf("connect failed\n"); closesocket(s); WSACleanup(); return 1;
    }

    char data[1024];
    char method[32];
    char control[8192];
    memset(control,0,sizeof(control));
    printf("Metin gir: ");
    fflush(stdout);
    if (!fgets(data, sizeof(data), stdin)) { closesocket(s); WSACleanup(); return 1; }
    data[strcspn(data, "\r\n")] = 0;

    printf("Yontem sec (PARITY / 2DPARITY / CRC16 / HAMMING / ICHECK): ");
    if (!fgets(method, sizeof(method), stdin)) { closesocket(s); WSACleanup(); return 1; }
    method[strcspn(method, "\r\n")] = 0;

    if (_stricmp(method, "PARITY")==0) {
        int p = compute_parity((unsigned char*)data, strlen(data));
        sprintf(control, "%d", p);
    } else if (_stricmp(method, "2DPARITY")==0) {
        compute_2d_parity((unsigned char*)data, strlen(data), control, sizeof(control));
    } else if (_stricmp(method, "CRC16")==0) {
        uint16_t crc = crc16_ccitt((unsigned char*)data, strlen(data));
        sprintf(control, "%04X", crc);
    } else if (_stricmp(method, "HAMMING")==0) {
        compute_hamming74((unsigned char*)data, strlen(data), control, sizeof(control));
    } else if (_stricmp(method, "ICHECK")==0) {
        uint16_t cs = internet_checksum((unsigned char*)data, strlen(data));
        sprintf(control, "%04X", cs);
    } else {
        printf("Unknown method, defaulting PARITY.\n");
        int p = compute_parity((unsigned char*)data, strlen(data));
        sprintf(control, "%d", p);
        strcpy(method, "PARITY");
    }

    char packet[16384];
    snprintf(packet, sizeof(packet), "%s|%s|%s", data, method, control);
    int sent = send(s, packet, (int)strlen(packet), 0);
    if (sent == SOCKET_ERROR) printf("send failed\n");
    else printf("Gonderildi: %s\n", packet);

    closesocket(s);
    WSACleanup();
    return 0;
}


