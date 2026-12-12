// GRID0+ Toolbox, finding a GRID0+ LAN relay on the home network. See relay.h.
#include "relay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef GRID0PLUS_HOST_TEST
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <switch.h>
#endif

#define HEADER "GRID0PLUS-RELAY! v1\n"

// Copies the value of `key=` from the answer's lines into dst, or leaves dst empty.
static void field(const char *data, size_t len, const char *key, char *dst, size_t cap) {
    size_t kl = strlen(key);
    dst[0] = '\0';
    size_t i = 0;
    while (i < len) {
        size_t j = i;
        while (j < len && data[j] != '\n') j++;
        if (j - i > kl && memcmp(data + i, key, kl) == 0 && data[i + kl] == '=') {
            size_t n = j - i - kl - 1;
            if (n >= cap) n = cap - 1;
            memcpy(dst, data + i + kl + 1, n);
            dst[n] = '\0';
            // drop a trailing \r and any control characters, the name is shown on screen
            for (size_t k = 0; dst[k]; k++)
                if ((unsigned char)dst[k] < 0x20 || dst[k] == 0x7f) dst[k] = '?';
            return;
        }
        i = j + 1;
    }
}

// True when `port` is one of the comma separated numbers in `list`.
static bool listHasPort(const char *list, int port) {
    const char *p = list;
    while (*p) {
        int v = 0, digits = 0;
        // an entry is "443" or "listen:remote": the console connects to the listen side
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; if (++digits > 5) return false; }
        if (digits && v == port && (*p == ',' || *p == ':' || *p == '\0')) return true;
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
    return false;
}

bool relay_parse_reply(const char *data, size_t len, Grid0plusRelay *out) {
    size_t hl = strlen(HEADER);
    if (len < hl || memcmp(data, HEADER, hl) != 0) return false;
    char ports[96];
    field(data, len, "ports", ports, sizeof(ports));
    if (!listHasPort(ports, 443)) return false;
    field(data, len, "name", out->name, sizeof(out->name));
    field(data, len, "via", out->via, sizeof(out->via));
    if (!out->name[0]) snprintf(out->name, sizeof(out->name), "a PC");
    return true;
}

static long long nowMs(void) {
#ifdef GRID0PLUS_HOST_TEST
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#else
    return (long long)(armTicksToNs(armGetSystemTick()) / 1000000ULL);
#endif
}

static void sendTo(int fd, unsigned long addr) {
    struct sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(GRID0PLUS_RELAY_PORT);
    to.sin_addr.s_addr = (in_addr_t)addr;
    sendto(fd, GRID0PLUS_RELAY_REQUEST, strlen(GRID0PLUS_RELAY_REQUEST), 0, (struct sockaddr *)&to, sizeof(to));
}

int relay_discover(Grid0plusRelay *out, int max, int wait_ms) {
    if (max <= 0) return 0;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));

    // The limited broadcast first, then the broadcast of the console's own /24, because some routers and
    // access points drop 255.255.255.255 between wireless clients.
    sendTo(fd, htonl(INADDR_BROADCAST));
#ifdef GRID0PLUS_HOST_TEST
    const char *testBcast = getenv("GRID0PLUS_TEST_BCAST");   // the host test sends to loopback instead
    if (testBcast) sendTo(fd, inet_addr(testBcast));
#else
    {
        unsigned long me = gethostid();   // libnx: the console's address, network byte order
        if (me != 0 && me != 0x0100007f) sendTo(fd, (me & 0x00ffffff) | 0xff000000UL);
    }
#endif

    int found = 0;
    long long end = nowMs() + wait_ms;
    bool resent = false;
    while (found < max) {
        long long left = end - nowMs();
        if (left <= 0) break;
        // ask again half way: a UDP broadcast can be lost on Wi-Fi
        if (!resent && left < wait_ms / 2) {
            sendTo(fd, htonl(INADDR_BROADCAST));
            resent = true;
        }
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(fd, &rs);
        struct timeval tv = { (long)(left / 1000), (long)((left % 1000) * 1000) };
        if (left > 250) { tv.tv_sec = 0; tv.tv_usec = 250000; }
        int r = select(fd + 1, &rs, NULL, NULL, &tv);
        if (r <= 0) continue;
        char buf[512];
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fl);
        if (n <= 0) continue;
        Grid0plusRelay rl;
        memset(&rl, 0, sizeof(rl));
        if (!relay_parse_reply(buf, (size_t)n, &rl)) continue;
        inet_ntop(AF_INET, &from.sin_addr, rl.ip, sizeof(rl.ip));
        bool dup = false;
        for (int i = 0; i < found; i++) if (strcmp(out[i].ip, rl.ip) == 0) dup = true;
        if (!dup) out[found++] = rl;
    }
    close(fd);
    return found;
}
