/* termostatod: servicio que mantiene la CPU por debajo de la temperatura elegida.
   Lo arranca launchd con el sistema, sin necesidad de iniciar sesion. */
#include "smc.h"
#include "control.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef SOCKET_PATH
#define SOCKET_PATH "/var/run/termostato.sock"
#endif
#ifndef CONFIG_DIR
#define CONFIG_DIR "/Library/Application Support/Termostato"
#endif
#define CONFIG_PATH CONFIG_DIR "/ajustes"
#define SAVED_PATH CONFIG_DIR "/consumo-anterior"
#ifndef PMSET
#define PMSET "/usr/bin/pmset"
#endif
#define PERIOD 2.0

enum { CPU, CORE, GPU, BATTERY, OTHER };
typedef struct { const char *key; const char *name; int kind; } Sensor;
static const Sensor sensors[] = {
    {"TCAD", "CPU (conjunto)", CPU}, {"TC0F", "CPU (diodo, filtrado)", CPU},
    {"TC0D", "CPU (diodo)", CPU}, {"TC0E", "CPU (diodo virtual)", CPU},
    {"TC0C", "Núcleo 0", CORE}, {"TC1C", "Núcleo 1", CORE}, {"TC2C", "Núcleo 2", CORE},
    {"TC3C", "Núcleo 3", CORE}, {"TC4C", "Núcleo 4", CORE}, {"TC5C", "Núcleo 5", CORE},
    {"TC6C", "Núcleo 6", CORE}, {"TC7C", "Núcleo 7", CORE}, {"TC8C", "Núcleo 8", CORE},
    {"TC0c", "Núcleo 0", CORE}, {"TC1c", "Núcleo 1", CORE}, {"TC2c", "Núcleo 2", CORE},
    {"TC3c", "Núcleo 3", CORE}, {"TC4c", "Núcleo 4", CORE}, {"TC5c", "Núcleo 5", CORE},
    {"TC6c", "Núcleo 6", CORE}, {"TC7c", "Núcleo 7", CORE}, {"TC8c", "Núcleo 8", CORE},
    {"TGDD", "GPU AMD Radeon", GPU}, {"TG0D", "GPU (diodo)", GPU},
    {"TG0P", "GPU (proximidad)", GPU}, {"TCGC", "GPU Intel (integrada)", OTHER},
    {"TB1T", "Batería", BATTERY}, {"TB0T", "Batería (0)", BATTERY}, {"TB2T", "Batería (2)", BATTERY},
    {"TC0P", "CPU (proximidad)", OTHER}, {"TC0H", "Disipador de la CPU", OTHER},
    {"TG0H", "Disipador de la GPU", OTHER},
    {"Th1H", "Tubo de calor 1", OTHER}, {"Th2H", "Tubo de calor 2", OTHER},
    {"Tm0P", "Placa base", OTHER}, {"Tp0P", "Alimentación", OTHER},
    {"TH0A", "Disco (A)", OTHER}, {"TH0B", "Disco (B)", OTHER}, {"TH0C", "Disco (C)", OTHER},
    {"TW0P", "Wi-Fi", OTHER}, {"TL0P", "Pantalla", OTHER},
    {"TTLD", "Thunderbolt izquierdo", OTHER}, {"TTRD", "Thunderbolt derecho", OTHER},
    {"TA0P", "Ambiente", OTHER}, {"TaLC", "Aire izquierdo", OTHER}, {"TaRC", "Aire derecho", OTHER},
};
#define NSENSORS ((int)(sizeof sensors / sizeof *sensors))
static int valid[NSENSORS];
static double reading[NSENSORS];

static int nfans, target = TARGET_DEFAULT, enabled = 1, forced, failures;
static double cpu, gpu, battery, demand;
static Control control;
static Power power;
static int saver = 1, saving;      /* bajar la potencia: permitido, en uso */
static volatile sig_atomic_t quit;

static void on_signal(int s) { (void)s; quit = 1; }

static void say(const char *fmt, ...) {
    char when[32];
    time_t t = time(NULL);
    va_list ap;
    strftime(when, sizeof when, "%F %T", localtime(&t));
    printf("%s ", when);
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    putchar('\n');
    fflush(stdout);
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* Modo de bajo consumo de macOS. Antes de activarlo se guarda como estaba, y ese
   archivo solo se borra al restaurarlo: asi tambien se recupera tras un corte. */
static int read_low_power(int v[2]) {
    char line[128];
    int side = -1, x;
    v[0] = v[1] = -1;
    FILE *p = popen(PMSET " -g custom", "r");
    if (!p) return -1;
    while (fgets(line, sizeof line, p)) {
        if (strstr(line, "Battery Power")) side = 0;
        else if (strstr(line, "AC Power")) side = 1;
        else if (side >= 0 && sscanf(line, " lowpowermode %d", &x) == 1) v[side] = x;
    }
    pclose(p);
    return v[0] < 0 && v[1] < 0 ? -1 : 0;
}

static void restore_power(void) {
    int v[2], bad = 0;
    char cmd[96];
    FILE *f = fopen(SAVED_PATH, "r");
    memset(&power, 0, sizeof power);
    saving = 0;
    if (!f) return;
    int n = fscanf(f, "%d %d", &v[0], &v[1]);
    fclose(f);
    for (int i = 0; n == 2 && i < 2; i++) {
        if (v[i] < 0) continue;
        snprintf(cmd, sizeof cmd, PMSET " -%c lowpowermode %d", i ? 'c' : 'b', v[i] != 0);
        bad |= system(cmd) != 0;
    }
    if (bad) { say("no se pudo quitar el bajo consumo"); return; }
    unlink(SAVED_PATH);
    say("potencia normal");
}

static void lower_power(void) {
    int v[2];
    if (read_low_power(v)) { say("este Mac no tiene modo de bajo consumo"); saver = 0; return; }
    mkdir(CONFIG_DIR, 0755);
    FILE *f = fopen(SAVED_PATH, "w");
    if (!f) { say("no se pudo guardar el estado de energia"); return; }
    int bad = fprintf(f, "%d %d\n", v[0], v[1]) < 0;
    bad |= fclose(f) != 0;
    if (bad) { unlink(SAVED_PATH); return; }
    if (system(PMSET " -a lowpowermode 1")) { say("no se pudo activar el bajo consumo"); restore_power(); return; }
    saving = 1;
    say("CPU %.0f con los ventiladores al maximo: bajo consumo activado", cpu);
}

static void release_fans(void) {
    for (int i = 0; i < nfans; i++)
        if (smc_fan_auto(i)) say("no se pudo devolver el ventilador %d al sistema", i);
    forced = 0;
    demand = 0;
    memset(&control, 0, sizeof control);
}

static void load_config(void) {
    FILE *f = fopen(CONFIG_PATH, "r");
    int t, e, s = 1;
    if (!f) return;
    if (fscanf(f, "%d %d %d", &t, &e, &s) >= 2 && t >= TARGET_MIN && t <= TARGET_MAX) { target = t; enabled = e != 0; saver = s != 0; }
    fclose(f);
}

static int save_config(void) {
    FILE *f;
    mkdir(CONFIG_DIR, 0755);
    if (!(f = fopen(CONFIG_PATH ".nuevo", "w"))) return -1;
    int bad = fprintf(f, "%d %d %d\n", target, enabled, saver) < 0;
    bad |= fclose(f) != 0;
    return bad ? -1 : rename(CONFIG_PATH ".nuevo", CONFIG_PATH);
}

static void read_sensors(void) {
    double package = 0, core = 0;
    gpu = battery = 0;
    for (int i = 0; i < NSENSORS; i++) {
        const Sensor *s = &sensors[i];
        double v = 0;
        valid[i] = !smc_get(s->key, &v) && v > 1 && v < 125;
        reading[i] = v;
        if (!valid[i]) continue;
        double *top = s->kind == CPU ? &package : s->kind == CORE ? &core :
                      s->kind == GPU ? &gpu : s->kind == BATTERY ? &battery : NULL;
        if (top && v > *top) *top = v;
    }
    cpu = core > package ? core : package;
}

static void tick(double dt) {
    read_sensors();
    if (cpu <= 0) {
        if (++failures == 3) { say("sin lectura de la CPU: ventiladores en manos del sistema"); release_fans(); restore_power(); }
        return;
    }
    if (failures >= 3) say("la CPU vuelve a leerse");
    failures = 0;
    if (!enabled) return;
    demand = control_step(&control, target, cpu, gpu, battery, dt);
    if (saver) {
        int want = power_step(&power, &control, target, cpu_busy(), dt);
        if (want && !saving) lower_power();
        else if (!want && saving) {
            Power keep = power;             /* conserva la espera aprendida */
            restore_power();
            power = keep;
        }
    }
    if (demand < 0) {
        demand = 0;
        if (forced) {
            for (int i = 0; i < nfans; i++) smc_fan_auto(i);
            forced = 0;
            say("CPU %.0f, limite %d: ventiladores en automatico", cpu, target);
        }
        return;
    }
    int bad = 0;
    for (int i = 0; i < nfans; i++) {
        char k[5] = { 'F', (char)('0' + i), 'M', 'n', 0 };
        double lo, hi;
        if (smc_get(k, &lo)) { bad = 1; continue; }
        k[3] = 'x';
        if (smc_get(k, &hi) || hi <= lo) { bad = 1; continue; }
        if (smc_fan_set(i, lo + (hi - lo) * demand / 100)) bad = 1;
    }
    if (bad) { say("no se pudo mover un ventilador: vuelven al sistema"); release_fans(); return; }
    if (!forced) say("CPU %.0f, limite %d: ventiladores bajo control", cpu, target);
    forced = 1;
}

static void answer(int fd) {
    char buf[8192];
    int n = 0;
#define ADD(...) do { if (n < (int)sizeof buf) n += snprintf(buf + n, sizeof buf - (size_t)n, __VA_ARGS__); } while (0)
    ADD("limite\t%d\nactivo\t%d\nforzado\t%d\nahorro\t%d\nahorrando\t%d\npotencia\t%.0f\ncpu\t%.1f\ngpu\t%.1f\n",
        target, enabled, forced, saver, saving, demand, cpu, gpu);
    for (int i = 0; i < nfans; i++) {
        double v[3] = {0};
        const char *what[3] = { "Ac", "Mn", "Mx" };
        for (int j = 0; j < 3; j++) {
            char k[5] = { 'F', (char)('0' + i), what[j][0], what[j][1], 0 };
            smc_get(k, &v[j]);
        }
        ADD("ventilador\t%d\t%.0f\t%.0f\t%.0f\n", i, v[0], v[1], v[2]);
    }
    for (int i = 0; i < NSENSORS; i++)
        if (valid[i]) ADD("sensor\t%d\t%s\t%.1f\n", sensors[i].kind, sensors[i].name, reading[i]);
    if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
    for (int off = 0; off < n; ) {
        ssize_t w = write(fd, buf + off, (size_t)(n - off));
        if (w <= 0) break;
        off += (int)w;
    }
}

static void serve(int listener) {
    char line[64];
    int value;
    int fd = accept(listener, NULL, NULL);
    if (fd < 0) return;
    /* El socket aceptado puede heredar O_NONBLOCK; se quiere espera corta. */
    fcntl(fd, F_SETFL, 0);
    struct timeval tv = { 0, 300000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    ssize_t n = read(fd, line, sizeof line - 1);
    if (n > 0) {
        line[n] = 0;
        int changed = 0;
        if (sscanf(line, "limite %d", &value) == 1 && value >= TARGET_MIN && value <= TARGET_MAX) {
            changed = value != target;
            target = value;
        } else if (sscanf(line, "activo %d", &value) == 1) {
            changed = (value != 0) != enabled;
            enabled = value != 0;
            if (!enabled) { release_fans(); restore_power(); }
        } else if (sscanf(line, "ahorro %d", &value) == 1) {
            changed = (value != 0) != saver;
            saver = value != 0;
            if (!saver) restore_power();
        }
        if (changed) {
            say("ajuste: limite %d, control %s, bajar potencia %s", target, enabled ? "activo" : "apagado", saver ? "si" : "no");
            if (save_config()) say("no se pudo guardar el ajuste: %s", strerror(errno));
        }
        answer(fd);
    }
    close(fd);
}

static int open_socket(void) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s", SOCKET_PATH);
    unlink(SOCKET_PATH);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    mode_t old = umask(0177);
    int bad = fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 8);
    umask(old);
    if (bad) { say("socket: %s", strerror(errno)); if (fd >= 0) close(fd); return -1; }
    fcntl(fd, F_SETFL, O_NONBLOCK);
    /* Solo los administradores del Mac pueden cambiar la temperatura. */
    struct group *g = getgrnam("admin");
    if (g && !chown(SOCKET_PATH, (uid_t)-1, g->gr_gid)) chmod(SOCKET_PATH, 0660);
    return fd;
}

static int show(int all) {
    if (all) {
        for (int i = 0, n = smc_key_count(); i < n; i++) {
            char k[5];
            double v;
            if (!smc_key_at(i, k) && (k[0] == 'T' || k[0] == 'F') && !smc_get(k, &v)) printf("%s\t%.2f\n", k, v);
        }
    } else {
        load_config();
        read_sensors();
        answer(STDOUT_FILENO);
    }
    return 0;
}

int main(int argc, char **argv) {
    double n;
    if (smc_open()) { say("no se puede abrir AppleSMC"); return 1; }
    if (!smc_get("FNum", &n)) nfans = n > 10 ? 10 : (int)n;
    /* Consultas de solo lectura, sin ser root. */
    if (argc > 1 && !strcmp(argv[1], "--leer")) return show(0);
    if (argc > 1 && !strcmp(argv[1], "--claves")) return show(1);
    if (argc > 1) { fprintf(stderr, "uso: termostatod [--leer | --claves]\n"); return 2; }

    struct sigaction sa = { .sa_handler = on_signal };
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    load_config();
    release_fans();             /* por si una ejecucion anterior se corto a medias */
    restore_power();
    int listener = open_socket();
    say("en marcha: limite %d, control %s, %d ventiladores", target, enabled ? "activo" : "apagado", nfans);
    double last = now() - PERIOD, next = 0;
    while (!quit) {
        double t = now();
        if (t >= next) { tick(t - last); last = t; next = t + PERIOD; }
        struct pollfd p = { .fd = listener, .events = POLLIN };
        int ms = (int)((next - now()) * 1000);
        if (poll(&p, 1, ms > 0 ? ms + 1 : 0) > 0) serve(listener);
    }
    release_fans();
    restore_power();
    unlink(SOCKET_PATH);
    say("parado: ventiladores en manos del sistema");
    return 0;
}
