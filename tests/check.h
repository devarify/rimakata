#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
static int checks_ok, checks_bad;
static void (*check_tells)(void); /* what there was to see when something was wrong */
#define CHECK(x, ...) do { if (x) ++checks_ok; else { ++checks_bad; printf("GAGAL %s:%d %s ", __FILE__, __LINE__, #x); printf(" " __VA_ARGS__); printf("\n"); if (check_tells) check_tells(); } } while (0)
#define CHECK_DONE(name) (printf("%s: %d lulus, %d gagal\n", name, checks_ok, checks_bad), checks_bad != 0)
#endif
