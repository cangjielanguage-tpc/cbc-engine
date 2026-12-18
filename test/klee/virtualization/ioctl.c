#include <errno.h>
#include <sys/ioctl.h>

extern void klee_report_error(const char*, int, const char*, const char*) __attribute__((noreturn));

int ioctl(int fd, unsigned long request, ...)
{
    if (fd >= 0 && fd <= 2 && request == TCGETS) {
        errno = ENOTTY;
        return -1;
    }
    klee_report_error(__FILE__, __LINE__, "unsupported ioctl", "ioctl.err");
}
