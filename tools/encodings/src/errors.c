#include "errors.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

__attribute__((noreturn))
void _xdie(char const* msg, ...) {
    // TODO: Handle format string and arguments
    write(STDERR_FILENO, msg, strlen(msg));
    exit(-1);
}
