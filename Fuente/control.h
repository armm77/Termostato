#ifndef CONTROL_H
#define CONTROL_H
/* Decide cuanto ventilar. No toca el hardware: se prueba en cualquier equipo. */
#define TARGET_MIN 50
#define TARGET_MAX 95
#define TARGET_DEFAULT 70
typedef struct {
    double smooth, integral, demand;
    int started, forced;
} Control;
/* Temperaturas en grados; las que no se conozcan, 0. dt en segundos.
   Devuelve 0..100, o -1 para dejar los ventiladores en manos de Apple. */
double control_step(Control *c, double target, double cpu, double gpu, double battery, double dt);

/* Decide si hay que bajar la potencia porque los ventiladores no bastan. */
typedef struct { double over, calm, held, hold, since, busy; int on; } Power;
/* busy: uso total de la CPU, 0..100. */
int power_step(Power *p, const Control *c, double target, double busy, double dt);
#endif
