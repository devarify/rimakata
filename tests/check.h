#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
static int checks_ok, checks_bad;
#define CHECK(x, ...) do { if (x) ++checks_ok; else { ++checks_bad; printf("GAGAL %s:%d %s ", __FILE__, __LINE__, #x); printf(" " __VA_ARGS__); printf("\n"); } } while (0)
#define CHECK_DONE(name) (printf("%s: %d lulus, %d gagal\n", name, checks_ok, checks_bad), checks_bad != 0)
#endif
