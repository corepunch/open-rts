#define _POSIX_C_SOURCE 200112L
#include "engine.h"
#include "i_platform.h"
#include "i_udp.h"

#ifdef RTS_EMBEDDED

bool I_UdpResolve(const char *host, bool numeric_only, uint32_t *ipv4) {
    if (rts_host->network->resolve(rts_host->userdata, host, ipv4)) return true;
    if (!numeric_only) snprintf(neterror, sizeof(neterror), "Cannot resolve %.120s", host);
    return false;
}

int32_t I_UdpOpen(uint16_t port) {
    int32_t handle = rts_host->network->open(rts_host->userdata, port);
    if (handle < 0) snprintf(neterror, sizeof(neterror), "Cannot open UDP port %u", (unsigned)port);
    return handle;
}

bool I_UdpBroadcast(int32_t handle) {
    (void)handle; /* The host opens broadcast-capable sockets. */
    return true;
}

void I_UdpClose(int32_t handle) {
    rts_host->network->close(rts_host->userdata, handle);
}

uint64_t I_UdpSessionId(int32_t handle) {
    return I_GetPerformanceCounter() ^ ((uint64_t)handle << 32);
}

void I_UdpSend(int32_t handle, const RtsAddress *to, const void *data, uint32_t size) {
    if (rts_host->network->send(rts_host->userdata, handle, to, data, size) < 0)
        snprintf(neterror, sizeof(neterror), "Network send failed");
}

int32_t I_UdpReceive(int32_t handle, RtsAddress *from, void *data, uint32_t capacity) {
    int32_t size = rts_host->network->receive(rts_host->userdata, handle, from, data, capacity);
    if (size < 0 || (uint32_t)size > capacity) {
        snprintf(neterror, sizeof(neterror), "Network receive failed");
        return 0;
    }
    return size;
}

#else

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

bool I_UdpResolve(const char *host, bool numeric_only, uint32_t *ipv4) {
    struct in_addr address;
    if (numeric_only) {
        if (inet_pton(AF_INET, host, &address) != 1) return false;
    } else {
        struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *result;
        int error = getaddrinfo(host, NULL, &hints, &result);
        if (error) {
            snprintf(neterror, sizeof(neterror), "Resolve %.120s: %s", host, gai_strerror(error));
            return false;
        }
        address = ((struct sockaddr_in *)result->ai_addr)->sin_addr;
        freeaddrinfo(result);
    }
    *ipv4 = ntohl(address.s_addr);
    return true;
}

int32_t I_UdpOpen(uint16_t port) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in local = { .sin_family = AF_INET, .sin_port = htons(port),
                                 .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (fd < 0 || bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0 ||
        fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
        snprintf(neterror, sizeof(neterror), "Network socket: %s", strerror(errno));
        if (fd >= 0) close(fd);
        return -1;
    }
    return fd;
}

bool I_UdpBroadcast(int32_t handle) {
    int enable = 1;
    if (setsockopt(handle, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable)) < 0) {
        snprintf(neterror, sizeof(neterror), "LAN discovery: %s", strerror(errno));
        return false;
    }
    return true;
}

void I_UdpClose(int32_t handle) {
    close(handle);
}

uint64_t I_UdpSessionId(int32_t handle) {
    (void)handle;
    return I_GetPerformanceCounter() ^ ((uint64_t)getpid() << 32);
}

void I_UdpSend(int32_t handle, const RtsAddress *to, const void *data, uint32_t size) {
    struct sockaddr_in address = { .sin_family = AF_INET, .sin_port = htons(to->port),
                                   .sin_addr.s_addr = htonl(to->ipv4) };
    if (sendto(handle, data, size, 0, (const struct sockaddr *)&address, sizeof(address)) < 0 &&
        errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
        snprintf(neterror, sizeof(neterror), "Network send: %s", strerror(errno));
}

int32_t I_UdpReceive(int32_t handle, RtsAddress *from, void *data, uint32_t capacity) {
    struct sockaddr_in address;
    socklen_t length = sizeof(address);
    ssize_t size = recvfrom(handle, data, capacity, 0, (struct sockaddr *)&address, &length);
    if (size < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
            snprintf(neterror, sizeof(neterror), "Network receive: %s", strerror(errno));
        return 0;
    }
    from->ipv4 = ntohl(address.sin_addr.s_addr);
    from->port = ntohs(address.sin_port);
    return (int32_t)size;
}

#endif
