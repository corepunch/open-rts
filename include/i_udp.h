#ifndef __I_UDP__
#define __I_UDP__

#include "rts_embed.h"

/* IPv4 endpoints in host byte order. No socket types cross this boundary. */
bool I_UdpResolve(const char *host, bool numeric_only, uint32_t *ipv4);
int32_t I_UdpOpen(uint16_t port);
bool I_UdpBroadcast(int32_t handle);
void I_UdpClose(int32_t handle);
uint64_t I_UdpSessionId(int32_t handle);
void I_UdpSend(int32_t handle, const RtsAddress *to, const void *data, uint32_t size);
int32_t I_UdpReceive(int32_t handle, RtsAddress *from, void *data, uint32_t capacity);

#endif
