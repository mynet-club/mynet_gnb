/* Linux fixture only. Simulate policy refusal on the isolated node. */
#include <sys/socket.h>
#include <errno.h>
ssize_t sendto(int fd, const void *buf, size_t len, int flags,
               const struct sockaddr *dst, socklen_t size) {
    errno = EPERM;
    return -1;
}
