/* Adaptado a C de SMC/smc.swift, del proyecto Stats.
   Copyright (c) 2019 Serhiy Mytrovtsiy, licencia MIT (Licencias/Stats-MIT.txt). */
#include "smc.h"
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <string.h>
#include <stdint.h>

typedef struct {
    uint32_t key;
    struct { uint8_t major, minor, build, reserved; uint16_t release; } vers;
    struct { uint16_t version, length; uint32_t cpu, gpu, mem; } limit;
    struct { uint32_t size, type; uint8_t attributes; } info;
    uint8_t result, status, data8;
    uint32_t data32;
    uint8_t bytes[32];
} Message;
_Static_assert(sizeof(Message) == 80, "tamano del mensaje de AppleSMC");

typedef struct { uint32_t size, type; uint8_t bytes[32]; } Value;
enum { kRead = 5, kWrite = 6, kIndex = 8, kInfo = 9 };
#define CODE(a,b,c,d) ((uint32_t)(a)<<24 | (uint32_t)(b)<<16 | (uint32_t)(c)<<8 | (uint32_t)(d))

static io_connect_t conn;

static uint32_t code(const char *k) {
    return CODE((uint8_t)k[0], (uint8_t)k[1], (uint8_t)k[2], (uint8_t)k[3]);
}

int smc_open(void) {
    io_service_t s = IOServiceGetMatchingService(0, IOServiceMatching("AppleSMC"));
    if (!s) return -1;
    kern_return_t r = IOServiceOpen(s, mach_task_self(), 0, &conn);
    IOObjectRelease(s);
    return r == kIOReturnSuccess ? 0 : -1;
}

static int call(Message *in, Message *out) {
    size_t n = sizeof *out;
    memset(out, 0, sizeof *out);
    if (IOConnectCallStructMethod(conn, 2, in, sizeof *in, out, &n) != kIOReturnSuccess) return -1;
    return out->result == 0 ? 0 : -1;
}

static int rd(const char *key, Value *v) {
    Message in = {0}, out;
    if (strlen(key) != 4) return -1;
    in.key = code(key);
    in.data8 = kInfo;
    if (call(&in, &out)) return -1;
    v->size = out.info.size;
    v->type = out.info.type;
    if (v->size == 0 || v->size > 32) return -1;
    in.info.size = v->size;
    in.data8 = kRead;
    if (call(&in, &out)) return -1;
    memcpy(v->bytes, out.bytes, 32);
    return 0;
}

static int wr(const char *key, const Value *v) {
    Message in = {0}, out;
    in.key = code(key);
    in.data8 = kWrite;
    in.info.size = v->size;
    memcpy(in.bytes, v->bytes, 32);
    return call(&in, &out);
}

int smc_get(const char *key, double *value) {
    Value v;
    if (rd(key, &v)) return -1;
    const uint8_t *b = v.bytes;
    uint16_t w = (uint16_t)(b[0] << 8 | b[1]);
    switch (v.type) {
    case CODE('u','i','8',' '): *value = b[0]; return 0;
    case CODE('u','i','1','6'): *value = w; return 0;
    case CODE('u','i','3','2'): *value = CODE(b[0], b[1], b[2], b[3]); return 0;
    case CODE('s','p','7','8'): *value = (int16_t)w / 256.0; return 0;
    case CODE('f','p','e','2'): *value = w / 4.0; return 0;
    case CODE('f','l','t',' '): { float f; memcpy(&f, b, 4); *value = f; return 0; }
    }
    return -1;
}

int smc_key_count(void) {
    double n;
    return smc_get("#KEY", &n) ? 0 : (int)n;
}

int smc_key_at(int i, char key[5]) {
    Message in = {0}, out;
    in.data8 = kIndex;
    in.data32 = (uint32_t)i;
    if (call(&in, &out)) return -1;
    for (int k = 0; k < 4; k++) key[k] = (char)(out.key >> (24 - 8 * k));
    key[4] = 0;
    return 0;
}

static int mode(int fan, int forced) {
    char key[5] = { 'F', (char)('0' + fan), 'M', 'd', 0 };
    Value v;
    int found = 0;
    if (fan < 0 || fan > 9) return -1;
    if (!rd(key, &v)) {
        found = 1;
        if (v.bytes[0] != forced) {
            v.bytes[0] = (uint8_t)forced;
            if (wr(key, &v)) return -1;
        }
    }
    if (!rd("FS! ", &v)) {              /* modelos anteriores: un bit por ventilador */
        uint16_t old = (uint16_t)(v.bytes[0] << 8 | v.bytes[1]), bit = (uint16_t)(1 << fan);
        uint16_t new = forced ? old | bit : old & (uint16_t)~bit;
        found = 1;
        if (new != old) {
            v.bytes[0] = (uint8_t)(new >> 8);
            v.bytes[1] = (uint8_t)new;
            if (wr("FS! ", &v)) return -1;
        }
    }
    return found ? 0 : -1;
}

int smc_fan_auto(int fan) { return mode(fan, 0); }

int smc_fan_set(int fan, double rpm) {
    char key[5] = { 'F', (char)('0' + fan), 'T', 'g', 0 };
    Value v;
    if (mode(fan, 1)) return -1;
    if (rd(key, &v)) return -1;
    if (v.type == CODE('f','l','t',' ')) {
        float f = (float)rpm;
        memcpy(v.bytes, &f, 4);
    } else if (v.type == CODE('f','p','e','2')) {
        uint16_t w = (uint16_t)(rpm * 4);
        v.bytes[0] = (uint8_t)(w >> 8);
        v.bytes[1] = (uint8_t)w;
    } else return -1;
    return wr(key, &v);
}

double cpu_busy(void) {
    static uint32_t last[CPU_STATE_MAX];
    host_cpu_load_info_data_t now;
    mach_msg_type_number_t n = HOST_CPU_LOAD_INFO_COUNT;
    static host_t host;
    double total = 0, idle = 0;
    if (!host) host = mach_host_self();
    if (host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)&now, &n) != KERN_SUCCESS) return 100;
    for (int i = 0; i < CPU_STATE_MAX; i++) {
        uint32_t d = now.cpu_ticks[i] - last[i];
        last[i] = now.cpu_ticks[i];
        total += d;
        if (i == CPU_STATE_IDLE) idle = d;
    }
    return total > 0 ? 100 * (1 - idle / total) : 100;
}
