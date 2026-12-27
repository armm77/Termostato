/* CPU simulada: prueba el control sin tocar ningun Mac. */
#include "../Fuente/control.h"
#include <stdio.h>
int main(void) {
    struct { const char *name; double watts; } load[] = { {"reposo",8}, {"uso normal",25}, {"carga alta",45}, {"carga maxima",75}, {"reposo",8} };
    int bad = 0;
    for (int target = 60; target <= 80; target += 10) {
        Control c = {0};
        double sink = 40, die = 45;
        printf("limite %d\n", target);
        for (int l = 0; l < 5; l++) {
            double peak = 0, lo = 200, hi = 0, d = 0, dmin = 101, dmax = -1;
            for (int s = 0; s < 900; s += 2) {
                d = control_step(&c, target, die, 45, 32, 2);
                double fan = d < 0 ? 0 : d / 100;
                double r = 1.3 - 0.85 * fan;                    /* grados por vatio */
                sink += (25 + load[l].watts * r - sink) * 2 / 40;
                die = sink + load[l].watts * 0.12 + ((s / 2 % 7) == 0 ? 3 : 0);
                if (die > peak) peak = die;
                if (s >= 600) { if (die < lo) lo = die; if (die > hi) hi = die; if (d < dmin) dmin = d; if (d > dmax) dmax = d; }
            }
            int saturated = dmax >= 99.5;
            int ok = hi <= target + 0.5 || saturated;
            bad += !ok;
            printf("  %-13s %3.0f W  estable %4.1f-%4.1f  pico %5.1f  ventilador %4.0f..%3.0f %%  %s\n", load[l].name, load[l].watts, lo, hi, peak, dmin, dmax,
                   !ok ? "MAL" : saturated && hi > target ? "al maximo, no alcanza" : "bien");
        }
    }
    return bad != 0;
}
