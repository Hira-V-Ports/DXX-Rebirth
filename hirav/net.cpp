// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// net.cpp -- the sockets of hirav/net/hirav_sockets.h (Hira-V; not part of
// DXX-Rebirth): none open yet, so the UDP game's menus say the network cannot
// be reached. The host reference uses the host's own sockets.
#include <errno.h>
#include <stddef.h>
#include "hirav_sockets.h"

extern "C" {

int socket(int, int, int) { errno = EAFNOSUPPORT; return -1; }
int bind(int, const struct sockaddr *, socklen_t) { errno = EBADF; return -1; }
int setsockopt(int, int, int, const void *, socklen_t) { errno = EBADF; return -1; }
ssize_t sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t) { errno = EBADF; return -1; }
ssize_t recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *) { errno = EBADF; return -1; }
int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **res) { *res = nullptr; return -2; }
void freeaddrinfo(struct addrinfo *) { }
const char *gai_strerror(int) { return "no network"; }
const char *inet_ntop(int, const void *, char *dst, socklen_t size) { if (size) dst[0] = 0; return dst; }
char *inet_ntoa(struct in_addr) { static char s[] = "0.0.0.0"; return s; }
int select(int, fd_set *, fd_set *, fd_set *, struct timeval *) { return 0; }

}
