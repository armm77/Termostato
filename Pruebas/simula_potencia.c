/* Carga larga con bajo consumo: debe bajar una vez y volver al quedar libre. */
#include "../Fuente/control.h"
#include <stdio.h>
int main(void) {
    Control c = {0};
    Power p = {0};
    double sink = 45, die = 50;
    int on = 0, n = 0;
    for (int s = 0; s < 3600; s += 2) {
        int load = s < 1800;
        double w = load ? (on ? 25 : 85) : 8;
        double d = control_step(&c, 70, die, 45, 30, 2), fan = d < 0 ? 0 : d / 100;
        sink += (25 + w * (1.3 - .85 * fan) - sink) * 2 / 40;
        die = sink + w * .12;
        int o = power_step(&p, &c, 70, load ? 45 : 5, 2);
        if (o != on) { printf("%4ds %s, CPU %.0f, ventilador %.0f\n", s, o ? "baja" : "normal", die, d); n++; }
        on = o;
    }
    return n != 2 || on;
}
