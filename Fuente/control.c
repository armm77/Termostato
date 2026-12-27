#include "control.h"

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double ramp(double t, double from, double to) { return clamp((t - from) / (to - from), 0, 1) * 100; }

double control_step(Control *c, double target, double cpu, double gpu, double battery, double dt) {
    dt = clamp(dt, 0.1, 5);
    if (!c->started) { c->smooth = cpu; c->started = 1; }
    /* Los nucleos dan picos de un segundo: se sigue rapido la subida y despacio la bajada. */
    c->smooth += (cpu - c->smooth) * clamp(dt / (cpu > c->smooth ? 3 : 10), 0, 1);

    /* Empieza 10 grados antes del limite y la parte integral lo lleva 3 por debajo. */
    double error = c->smooth - (target - 3);
    double base = clamp((c->smooth - (target - 10)) * 4, 0, 100);
    double sum = base + c->integral;
    if (!((sum >= 100 && error > 0) || (sum <= 0 && error < 0)))
        c->integral = clamp(c->integral + error * 0.4 * dt, -40, 100);
    double want = clamp(base + c->integral, 0, 100);

    /* En modo forzado Apple deja de vigilar el resto, asi que se vigila aqui. */
    double other = ramp(gpu, 70, 90);
    double b = ramp(battery, 42, 52);
    if (b > other) other = b;
    if (other > want) want = other;
    if (cpu >= 95) want = 100;

    /* Sube enseguida y baja poco a poco, para que no se oiga oscilar. */
    if (want < c->demand - 2 * dt) want = c->demand - 2 * dt;
    c->demand = want;

    if (want >= 5) c->forced = 1;
    else if (want <= 0.5) c->forced = 0;
    return c->forced ? want : -1;
}

int power_step(Power *p, const Control *c, double target, double busy, double dt) {
    dt = clamp(dt, 0.1, 5);
    if (p->hold < 60) p->hold = 60;
    p->busy += (busy - p->busy) * clamp(dt / 10, 0, 1);
    if (!p->on) {
        p->since += dt;
        if (p->since > 600) p->hold = 60;
        if (c->smooth > target + 10) p->over += 5 * dt;         /* se dispara: sin esperar */
        else if (c->demand >= 99.5 && c->smooth > target) p->over += dt;
        else p->over = 0;
        if (p->over >= 10) {
            /* Si recae al poco de quitarlo, la carga sigue ahi: se aguanta mas. */
            if (p->since < 120) p->hold = clamp(p->hold * 2, 60, 600);
            p->on = 1;
            p->held = p->calm = 0;
        }
    } else {
        p->held += dt;
        /* Fresca pero ocupada no basta: al quitarlo volveria a dispararse. */
        if (c->demand < 40 && c->smooth < target - 3 && p->busy < 12) p->calm += dt; else p->calm = 0;
        if (p->held >= p->hold && p->calm >= 20) { p->on = 0; p->over = p->since = 0; }
    }
    return p->on;
}
