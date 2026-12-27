/* Sustituye al hardware: lee "clave valor" de FALSO/ y anota las ordenes. */
#include "../Fuente/smc.h"
#include <stdio.h>
#include <string.h>
static double tg[2]; static int md[2];
int smc_open(void) { return 0; }
int smc_get(const char *key, double *v) {
    if (key[0] == 'F' && key[1] < '2' && key[1] >= '0') {
        int f = key[1] - '0';
        if (!strcmp(key + 2, "Mn")) *v = 1836; else if (!strcmp(key + 2, "Mx")) *v = 5616;
        else if (!strcmp(key + 2, "Ac")) *v = md[f] ? tg[f] : 1836; else return -1;
        return 0;
    }
    FILE *f = fopen("sensores", "r"); char k[8]; double x; int r = -1;
    while (f && fscanf(f, "%7s %lf", k, &x) == 2) if (!strcmp(k, key)) { *v = x; r = 0; }
    if (f) fclose(f);
    return r;
}
int smc_key_count(void) { return 0; }
int smc_key_at(int i, char k[5]) { (void)i; (void)k; return -1; }
static void log_(int f, const char *w, double r) { FILE *o = fopen("ordenes", "a"); fprintf(o, "%d %s %.0f\n", f, w, r); fclose(o); }
int smc_fan_auto(int f) { md[f] = 0; log_(f, "auto", 0); return 0; }
int smc_fan_set(int f, double r) { md[f] = 1; tg[f] = r; log_(f, "rpm", r); return 0; }
double cpu_busy(void) { return 50; }
