#ifndef ERRORS_H
#define ERRORS_H

#define xdie(msg, ...) _xdie(msg "\n" __VA_OPT__(,) __VA_ARGS__)

__attribute__((noreturn))
void _xdie(char const* msg, ...);

#endif // ERRORS_H
