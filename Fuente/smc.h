#ifndef SMC_H
#define SMC_H
/* Acceso a los sensores y ventiladores (AppleSMC, Mac con Intel). */
#include <stddef.h>
int  smc_open(void);                                  /* 0 = bien */
int  smc_get(const char *key, double *value);         /* 0 = bien */
int  smc_key_count(void);
int  smc_key_at(int index, char key[5]);
int  smc_fan_auto(int fan);                           /* devuelve el control a Apple */
int  smc_fan_set(int fan, double rpm);                /* modo forzado a rpm */
double cpu_busy(void);                                /* uso de la CPU desde la ultima vez, 0..100 */
#endif
