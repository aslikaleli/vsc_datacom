// server.c
// Corruptor / intermediate node - Windows
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <time.h>

#pragma comment(lib, "ws2_32.lib")
#define LISTEN_PORT 8080

/* ---------- error injection methods ---------- */

void inject_bit_flip(char *data) {
    int len = (int)strlen(data); if (len==0) return;
    int pos = rand()%len;
    int bit = rand()%8;
    unsigned char c = data[pos];
    c ^= (1<<bit);
    data[pos] = c;
    printf("[INJECT] bit flip at pos %d bit %d\n", pos, bit);
}

void inject_substitution(char *data) {
    int len = (int)strlen(data); if (len==0) return;
    int pos = rand()%len;
    char r = (char)(33 + rand()%94);
    printf("[INJECT] substitution at %d: %c -> %c\n", pos, data[pos], r);
    data[pos] = r;
}

void inject_deletion(char *data) {
    int len = (int)strlen(data); if (len<=1) return;
    int pos = rand()%len;
    memmove(&data[pos], &data[pos+1], len - pos);
    printf("[INJECT] deletion at %d\n", pos);
}

void inject_insertion(char *data) {
    int len = (int)strlen(data); if (len+1 >= 4095) return;
    int pos = rand()%(len+1);
    char r = (char)(33 + rand()%94);
    memmove(&data[pos+1], &data[pos], len - pos + 1);
    data[pos] = r;
    printf("[INJECT] insertion at %d char %c\n", pos, r);
}

void inject_swap(char *data) {
    int len = (int)strlen(data); if (len<2) return;
    int pos = rand()%(len-1);
    char t = data[pos]; data[pos] = data[pos+1]; data[pos+1] = t;
    printf("[INJECT] swap at %d\n", pos);
}

void inject_multiple_bit_flips(char *data) {
    int len = (int)strlen(data); if (len==0) return;
    int flips = 1 + rand()%3;
    for (int i=0;i<flips;i++) {
        int pos = rand()%len;
        int bit = rand()%8;
        data[pos] ^= (1<<bit);
    }
    printf("[INJECT] multiple bit flips (%d)\n", flips);
}

void inject_burst(char *data) {
    int len = (int)strlen(data); if (len<3) return;
    int burst = 3 + rand()%6; // 3..8
    int pos = rand()%len;
    for (int i=0;i<burst && (pos+i)<len;i++) data[pos+i] = (char)(33 + rand()%94);
    printf("[INJECT] burst at %d len %d\n", pos, burst);
}

void inject_random(char *data) {
    int n = rand()%7;
    switch(n) {
        case 0: inject_bit_flip(data); break;
        case 1: inject_substitution(data); break;
        case 2: inject_deletion(data); break;
        case 3: inject_insertion(data); break;
        case 4: inject_swap(data); break;
        case 5: inject_multiple_bit_flips(data); break;
        case 6: inject_burst(data); break;
    }
}

/* ---------- main ---------- */

int main() {
    srand((unsigned)time(NULL));
    WSADATA w;
    if (WSAStartup(MAKEWORD(2,2), &w) != 0) { printf("WSAStartup failed\n"); return 1; }

    SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_sock == INVALID_SOCKET) { printf("socket failed\n"); WSACleanup(); return 1; }

    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(LISTEN_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(listen_sock, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) { perror("bind"); closesocket(listen_sock); WSACleanup(); return 1; }
    if (listen(listen_sock, 2) == SOCKET_ERROR) { perror("listen"); closesocket(listen_sock); WSACleanup(); return 1; }

    printf("Server dinliyor (port %d). Sırayla sender ve receiver baglanacak.\n", LISTEN_PORT);

    // 1) accept sender (client1)
    struct sockaddr_in cli; int cli_len = sizeof(cli);
    SOCKET c1 = accept(listen_sock, (struct sockaddr*)&cli, &cli_len);
    if (c1 == INVALID_SOCKET) { perror("accept1"); closesocket(listen_sock); WSACleanup(); return 1; }

    char packet[16384]; memset(packet,0,sizeof(packet));
    int r = recv(c1, packet, sizeof(packet)-1, 0);
    if (r <= 0) { printf("recv failed from client1\n"); closesocket(c1); closesocket(listen_sock); WSACleanup(); return 1; }
    packet[r] = '\0';
    printf("Gelen paket (sender): %s\n", packet);

    // parse
    char data[8192], method[128], control[8192];
    data[0]=method[0]=control[0]=0;
    sscanf(packet, "%[^|]|%[^|]|%s", data, method, control);
    printf("Orijinal Data: %s\nMethod: %s\nControl: %s\n", data, method, control);

    // corrupt DATA only
    inject_random(data);
    printf("Bozulmus Data: %s\n", data);

    // 2) accept receiver (client2)
    printf("Receiver baglanmasini bekliyor...\n");
    SOCKET c2 = accept(listen_sock, (struct sockaddr*)&cli, &cli_len);
    if (c2 == INVALID_SOCKET) { perror("accept2"); closesocket(c1); closesocket(listen_sock); WSACleanup(); return 1; }

    char forward[16384];
    snprintf(forward, sizeof(forward), "%s|%s|%s", data, method, control);

    int s = send(c2, forward, (int)strlen(forward), 0);
    if (s == SOCKET_ERROR) printf("send to client2 failed\n");
    else printf("Forwarded to client2: %s\n", forward);

    closesocket(c1); closesocket(c2); closesocket(listen_sock);
    WSACleanup();
    return 0;
}

