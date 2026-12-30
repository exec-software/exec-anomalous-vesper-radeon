/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * The queue descriptor comes from the Linux launcher. Require immutable
 * size before mapping so a peer cannot truncate the live region.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>

void *exec_anomalous_vesper_radeon_queue_map(int fd, size_t size) {
    struct stat info;
    const int required = F_SEAL_SEAL | F_SEAL_GROW | F_SEAL_SHRINK;
    if (fd < 3) return NULL;
    int seals = fcntl(fd, F_GET_SEALS);
    if (seals < 0 || (seals & required) != required || fstat(fd, &info) ||
        !S_ISREG(info.st_mode) || info.st_size != (off_t)size)
        return NULL;
    void *base = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    return base == MAP_FAILED ? NULL : base;
}

void exec_anomalous_vesper_radeon_queue_unmap(void *base, size_t size) {
    munmap(base, size);
}

/* The launcher passes one end of an unnamed Linux stream socketpair.
 * Check both addresses so a connection to a named service cannot qualify. */
int exec_anomalous_vesper_radeon_queue_wake_valid(int fd) {
    int type;
    socklen_t size = sizeof(type);
    if (fd < 3 || getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) ||
        type != SOCK_STREAM)
        return 0;
    struct sockaddr_un address;
    size = sizeof(address);
    if (getsockname(fd, (struct sockaddr *)&address, &size) ||
        size != offsetof(struct sockaddr_un, sun_path) || address.sun_family != AF_UNIX)
        return 0;
    size = sizeof(address);
    return !getpeername(fd, (struct sockaddr *)&address, &size) &&
           size == offsetof(struct sockaddr_un, sun_path) && address.sun_family == AF_UNIX;
}

void exec_anomalous_vesper_radeon_queue_wake(int fd) {
    /* Delivery is advisory. A stalled or departed guest cannot hold up
     * publication, teardown or the next request. */
    const unsigned char hint = 1;
    (void)send(fd, &hint, sizeof(hint), MSG_DONTWAIT | MSG_NOSIGNAL);
}
