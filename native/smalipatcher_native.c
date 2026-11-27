/*
 * smalipatcher_native.c — Pure C11 Static In-Recovery Android DEX Patcher (Option 2)
 *
 * Patches Android 10-17 services.jar (DEX 035-041, multi-DEX & DEX containers)
 * 100% natively on-device in Custom Recovery — ZERO Java, ZERO ART/app_process,
 * ZERO second reboot!
 *
 * Exact 1:1 port of the 6 patch definitions & descriptor matching rules from
 * SmaliPatcherReborn (MIT License, Copyright 2026 saadnahid7 & Miustone):
 *   1. mock-hide        (nopInvoke setIsFromMockProvider(Z)V)
 *   2. mock-permission  (forceResultMatching *AppOpsHelper;->noteOp(...CallerIdentity;)Z,
 *                        returnConst canCallerAccessMockLocation / noteMockLocationAccess)
 *   3. secure-flag      (returnConst isSecureLocked / setSecure / isScreenCaptureAllowed /
 *                        getScreenCaptureDisabled)
 *   4. high-volume      (returnConst AudioService.checkSafeMediaVolume -> 1,
 *                        SoundDoseHelper.checkSafeMediaVolume[_l] -> 0)
 *   5. overlay-any      (API 30+: returnConst enforceOverlayable -> 0,
 *                        forceResultMatching comparePackageSignatures -> 1)
 *   6. gnss-off         (returnConst reportLocation / onReportLocation -> void)
 *
 * Uses zlib for ZIP deflate/inflate + CRC32 + Adler32, and built-in FIPS 180-4 SHA-1.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zlib.h"

/* ============================================================================
 * Little-endian & ULEB128 helpers
 * ========================================================================== */
static inline uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static inline uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static inline void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static int read_uleb128(const uint8_t *d, size_t len, size_t *off, uint32_t *out) {
    uint32_t res = 0;
    int shift = 0;
    for (int i = 0; i < 5; i++) {
        if (*off >= len) return 0;
        uint8_t b = d[(*off)++];
        res |= (uint32_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) {
            *out = res;
            return 1;
        }
        shift += 7;
    }
    return 0;
}

/* ============================================================================
 * Compact FIPS 180-4 SHA-1 (for DEX header signature bytes 12..31)
 * ========================================================================== */
typedef struct {
    uint32_t h[5];
    uint64_t bits;
    uint8_t buf[64];
    size_t idx;
} sha1_ctx;

static inline uint32_t rol32(uint32_t v, int b) { return (v << b) | (v >> (32 - b)); }

static void sha1_transform(sha1_ctx *c, const uint8_t blk[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 80; i++) w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3], e = c->h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20)      { f = (b & cc) | ((~b) & d); k = 0x5A827999u; }
        else if (i < 40) { f = b ^ cc ^ d;            k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8F1BBCDCu; }
        else             { f = b ^ cc ^ d;            k = 0xCA62C1D6u; }
        uint32_t t = rol32(a, 5) + f + e + k + w[i];
        e = d; d = cc; cc = rol32(b, 30); b = a; a = t;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

static void sha1_compute(const uint8_t *data, size_t len, uint8_t out[20]) {
    sha1_ctx c;
    c.h[0] = 0x67452301u; c.h[1] = 0xEFCDAB89u; c.h[2] = 0x98BADCFEu;
    c.h[3] = 0x10325476u; c.h[4] = 0xC3D2E1F0u;
    c.bits = (uint64_t)len * 8u;
    c.idx = 0;
    while (len >= 64) { sha1_transform(&c, data); data += 64; len -= 64; }
    memcpy(c.buf, data, len);
    c.buf[len++] = 0x80;
    if (len > 56) {
        memset(c.buf + len, 0, 64 - len);
        sha1_transform(&c, c.buf);
        len = 0;
    }
    memset(c.buf + len, 0, 56 - len);
    for (int i = 0; i < 8; i++) c.buf[56 + i] = (uint8_t)(c.bits >> (56 - i * 8));
    sha1_transform(&c, c.buf);
    for (int i = 0; i < 5; i++) {
        out[i * 4 + 0] = (uint8_t)(c.h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(c.h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(c.h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(c.h[i]);
    }
}

/* ============================================================================
 * Dalvik Bytecode Instruction Width Table (code units = 16-bit words)
 * Matches AOSP libdexfile dex_instruction_list.h (DEX 035 - 041)
 * ========================================================================== */
static const uint8_t DALVIK_WIDTH[256] = {
    /* 0x00 */ 1,1,2,3, 1,2,3,1, 2,3,1,1, 1,1,1,1,
    /* 0x10 */ 1,1,1,2, 3,2,2,3, 5,2,2,3, 2,1,1,2,
    /* 0x20 */ 2,1,2,2, 3,3,3,1, 1,2,3,3, 3,2,2,2,
    /* 0x30 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,1,1,
    /* 0x40 */ 1,1,1,1, 2,2,2,2, 2,2,2,2, 2,2,2,2,
    /* 0x50 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
    /* 0x60 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,3,3,
    /* 0x70 */ 3,3,3,1, 3,3,3,3, 3,1,1,1, 1,1,1,1,
    /* 0x80 */ 1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,
    /* 0x90 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
    /* 0xA0 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
    /* 0xB0 */ 1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,
    /* 0xC0 */ 1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,
    /* 0xD0 */ 2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
    /* 0xE0 */ 2,2,2,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,
    /* 0xF0 */ 1,1,1,1, 1,1,1,1, 1,1,4,4, 3,3,2,2
};

static uint32_t dalvik_insn_units(const uint8_t *insns, uint32_t pc, uint32_t insns_size) {
    uint16_t u0 = rd16(insns + pc * 2);
    uint8_t op = (uint8_t)(u0 & 0xFF);
    if (op == 0x00) {
        if (u0 == 0x0100 && pc + 2 <= insns_size) { /* packed-switch-payload */
            uint16_t sz = rd16(insns + (pc + 1) * 2);
            return 4u + (uint32_t)sz * 2u;
        }
        if (u0 == 0x0200 && pc + 2 <= insns_size) { /* sparse-switch-payload */
            uint16_t sz = rd16(insns + (pc + 1) * 2);
            return 2u + (uint32_t)sz * 4u;
        }
        if (u0 == 0x0300 && pc + 4 <= insns_size) { /* fill-array-data-payload */
            uint16_t ew = rd16(insns + (pc + 1) * 2);
            uint32_t sz = rd32(insns + (pc + 2) * 2);
            uint64_t bytes = (uint64_t)ew * (uint64_t)sz;
            return 4u + (uint32_t)((bytes + 1u) / 2u);
        }
        return 1;
    }
    uint32_t w = DALVIK_WIDTH[op];
    return w ? w : 1;
}

static inline int is_invoke_opcode(uint8_t op) {
    return (op >= 0x6E && op <= 0x72) || (op >= 0x74 && op <= 0x78);
}

/* ============================================================================
 * DEX Parser View (supports DEX 035-041 single & multi-DEX containers)
 * ========================================================================== */
typedef struct {
    uint8_t *base;
    size_t size;
    uint32_t str_sz, str_off;
    uint32_t typ_sz, typ_off;
    uint32_t pro_sz, pro_off;
    uint32_t mth_sz, mth_off;
    uint32_t cls_sz, cls_off;
} dex_view;

static int dex_parse_header(uint8_t *base, size_t max_len, dex_view *dv) {
    if (max_len < 112) return 0;
    if (memcmp(base, "dex\n", 4) != 0 || base[7] != 0) return 0;
    uint32_t fsz = rd32(base + 32);
    if (fsz < 112 || fsz > max_len) return 0;
    dv->base = base;
    dv->size = fsz;
    dv->str_sz = rd32(base + 56); dv->str_off = rd32(base + 60);
    dv->typ_sz = rd32(base + 64); dv->typ_off = rd32(base + 68);
    dv->pro_sz = rd32(base + 72); dv->pro_off = rd32(base + 76);
    dv->mth_sz = rd32(base + 88); dv->mth_off = rd32(base + 92);
    dv->cls_sz = rd32(base + 96); dv->cls_off = rd32(base + 100);
    return 1;
}

static const char *dex_get_str(const dex_view *dv, uint32_t idx) {
    if (idx >= dv->str_sz) return "";
    size_t tbl = (size_t)dv->str_off + (size_t)idx * 4;
    if (tbl + 4 > dv->size) return "";
    size_t off = rd32(dv->base + tbl);
    uint32_t utf16_len = 0;
    if (!read_uleb128(dv->base, dv->size, &off, &utf16_len)) return "";
    if (off >= dv->size) return "";
    return (const char *)(dv->base + off);
}

static const char *dex_get_type(const dex_view *dv, uint32_t tidx) {
    if (tidx >= dv->typ_sz) return "";
    size_t tbl = (size_t)dv->typ_off + (size_t)tidx * 4;
    if (tbl + 4 > dv->size) return "";
    return dex_get_str(dv, rd32(dv->base + tbl));
}

static int dex_format_method(const dex_view *dv, uint32_t midx,
                             const char **out_cls, const char **out_name,
                             char *out_params, size_t params_cap,
                             const char **out_ret,
                             char *out_full, size_t full_cap) {
    if (midx >= dv->mth_sz) return 0;
    size_t mo = (size_t)dv->mth_off + (size_t)midx * 8;
    if (mo + 8 > dv->size) return 0;
    uint16_t cidx = rd16(dv->base + mo);
    uint16_t pidx = rd16(dv->base + mo + 2);
    uint32_t nidx = rd32(dv->base + mo + 4);
    if (pidx >= dv->pro_sz) return 0;
    size_t po = (size_t)dv->pro_off + (size_t)pidx * 12;
    if (po + 12 > dv->size) return 0;
    uint32_t ridx = rd32(dv->base + po + 4);
    uint32_t loff = rd32(dv->base + po + 8);

    const char *cls = dex_get_type(dv, cidx);
    const char *name = dex_get_str(dv, nidx);
    const char *ret = dex_get_type(dv, ridx);
    if (out_cls) *out_cls = cls;
    if (out_name) *out_name = name;
    if (out_ret) *out_ret = ret;

    if (out_params && params_cap > 0) {
        size_t pos = 0;
        out_params[0] = '\0';
        if (loff != 0 && loff + 4 <= dv->size) {
            uint32_t pcnt = rd32(dv->base + loff);
            for (uint32_t k = 0; k < pcnt && loff + 4 + (size_t)(k + 1) * 2 <= dv->size; k++) {
                const char *pt = dex_get_type(dv, rd16(dv->base + loff + 4 + (size_t)k * 2));
                size_t pl = strlen(pt);
                if (pos + pl + 1 < params_cap) {
                    memcpy(out_params + pos, pt, pl);
                    pos += pl;
                    out_params[pos] = '\0';
                }
            }
        }
    }
    if (out_full && full_cap > 0) {
        snprintf(out_full, full_cap, "%s->%s(%s)%s", cls, name, out_params ? out_params : "", ret);
    }
    return 1;
}

static void dex_update_checksums(dex_view *dv) {
    /* 1. SHA-1 over bytes [32..size) -> store at [12..32) */
    sha1_compute(dv->base + 32, dv->size - 32, dv->base + 12);
    /* 2. Adler-32 over bytes [12..size) -> store at [8..12) */
    uLong ad = adler32(0L, Z_NULL, 0);
    ad = adler32(ad, dv->base + 12, (uInt)(dv->size - 12));
    wr32(dv->base + 8, (uint32_t)ad);
}

/* ============================================================================
 * Patch Catalog (Exact 1:1 Mirror of SmaliPatcherReborn Catalog.java)
 * ========================================================================== */
typedef enum {
    ACT_RETURN_CONST = 1,
    ACT_NOP_INVOKE = 2,
    ACT_FORCE_RESULT_APPOPS = 3,
    ACT_FORCE_RESULT_OVERLAY_SIG = 4
} action_kind;

typedef struct {
    const char *patch_id;
    const char *step_name;
    int required_any;
    const char *classes[5];
    action_kind kind;
    const char *method_names[5]; /* NULL-terminated; if method_names[0]==NULL -> any method */
    const char *param_desc;      /* NULL = any params */
    const char *target_desc;     /* for ACT_NOP_INVOKE */
    int const_val;
    int hits;
} patch_step;

typedef struct {
    const char *id;
    int min_api;
    int enabled;
} patch_def;

static patch_def PATCHES[] = {
    { "mock-hide",       28, 0 },
    { "mock-permission", 28, 0 },
    { "secure-flag",     28, 0 },
    { "high-volume",     28, 0 },
    { "overlay-any",     30, 0 },
    { "gnss-off",        28, 0 },
};
#define NUM_PATCHES (sizeof(PATCHES) / sizeof(PATCHES[0]))

static patch_step STEPS[] = {
    /* 1. mock-hide */
    { "mock-hide", "MockLocationProvider", 1,
      { "Lcom/android/server/location/provider/MockLocationProvider;",
        "Lcom/android/server/location/provider/MockableLocationProvider;",
        "Lcom/android/server/location/MockProvider;",
        "Lcom/android/server/location/MockLocationProvider;", NULL },
      ACT_NOP_INVOKE, { NULL }, NULL,
      "Landroid/location/Location;->setIsFromMockProvider(Z)V", 0, 0 },
    { "mock-hide", "LocationManagerService", 1,
      { "Lcom/android/server/location/LocationManagerService;",
        "Lcom/android/server/LocationManagerService;", NULL },
      ACT_NOP_INVOKE, { NULL }, NULL,
      "Landroid/location/Location;->setIsFromMockProvider(Z)V", 0, 0 },

    /* 2. mock-permission */
    { "mock-permission", "testProviderAppOp", 1,
      { "Lcom/android/server/location/LocationManagerService;", NULL },
      ACT_FORCE_RESULT_APPOPS,
      { "addTestProvider", "removeTestProvider", "setTestProviderEnabled", "setTestProviderLocation", NULL },
      NULL, NULL, 1, 0 },
    { "mock-permission", "canCallerAccessMockLocation", 1,
      { "Lcom/android/server/LocationManagerService;",
        "Lcom/android/server/location/LocationManagerService;", NULL },
      ACT_RETURN_CONST, { "canCallerAccessMockLocation", NULL }, NULL, NULL, 1, 0 },
    { "mock-permission", "noteMockLocationAccess", 1,
      { "Lcom/android/server/location/AppOpsHelper;", NULL },
      ACT_RETURN_CONST, { "noteMockLocationAccess", NULL }, NULL, NULL, 1, 0 },

    /* 3. secure-flag */
    { "secure-flag", "isSecureLocked", 1,
      { "Lcom/android/server/wm/WindowState;", NULL },
      ACT_RETURN_CONST, { "isSecureLocked", NULL }, "", NULL, 0, 0 },
    { "secure-flag", "wmIsSecureLocked", 1,
      { "Lcom/android/server/wm/WindowManagerService;", NULL },
      ACT_RETURN_CONST, { "isSecureLocked", NULL }, NULL, NULL, 0, 0 },
    { "secure-flag", "setSecure", 1,
      { "Lcom/android/server/wm/WindowSurfaceController;", NULL },
      ACT_RETURN_CONST, { "setSecure", NULL }, "Z", NULL, 0, 0 },
    { "secure-flag", "dpmAllowed", 0,
      { "Lcom/android/server/devicepolicy/DevicePolicyCacheImpl;", NULL },
      ACT_RETURN_CONST, { "isScreenCaptureAllowed", NULL }, NULL, NULL, 1, 0 },
    { "secure-flag", "dpmDisabled", 0,
      { "Lcom/android/server/devicepolicy/DevicePolicyManagerService;", NULL },
      ACT_RETURN_CONST, { "getScreenCaptureDisabled", NULL }, NULL, NULL, 0, 0 },

    /* 4. high-volume */
    { "high-volume", "checkSafeMediaVolume-legacy", 1,
      { "Lcom/android/server/audio/AudioService;", NULL },
      ACT_RETURN_CONST, { "checkSafeMediaVolume", NULL }, "III", NULL, 1, 0 },
    { "high-volume", "checkSafeMediaVolume-new", 1,
      { "Lcom/android/server/audio/SoundDoseHelper;", NULL },
      ACT_RETURN_CONST, { "checkSafeMediaVolume", NULL }, "III", NULL, 0, 0 },
    { "high-volume", "checkSafeMediaVolume_l-new", 0,
      { "Lcom/android/server/audio/SoundDoseHelper;", NULL },
      ACT_RETURN_CONST, { "checkSafeMediaVolume_l", NULL }, "III", NULL, 0, 0 },

    /* 5. overlay-any (API 30+) */
    { "overlay-any", "enforceOverlayable", 1,
      { "Lcom/android/server/om/IdmapManager;", NULL },
      ACT_RETURN_CONST, { "enforceOverlayable", NULL }, NULL, NULL, 0, 0 },
    { "overlay-any", "overlaySignature", 0,
      { "Lcom/android/server/pm/InstallPackageHelper;", NULL },
      ACT_FORCE_RESULT_OVERLAY_SIG, { "assertOverlayIsValid", NULL }, NULL, NULL, 1, 0 },

    /* 6. gnss-off */
    { "gnss-off", "reportLocation", 1,
      { "Lcom/android/server/location/GnssLocationProvider;",
        "Lcom/android/server/location/gnss/GnssLocationProvider;", NULL },
      ACT_RETURN_CONST, { "reportLocation", NULL }, "ZLandroid/location/Location;", NULL, 0, 0 },
    { "gnss-off", "onReportLocation", 1,
      { "Lcom/android/server/location/gnss/GnssLocationProvider;", NULL },
      ACT_RETURN_CONST, { "onReportLocation", NULL }, "ZLandroid/location/Location;", NULL, 0, 0 },
    { "gnss-off", "halReportLocation", 1,
      { "Lcom/android/server/location/gnss/hal/GnssNative;", NULL },
      ACT_RETURN_CONST, { "reportLocation", NULL }, "ZLandroid/location/Location;", NULL, 0, 0 },
};
#define NUM_STEPS (sizeof(STEPS) / sizeof(STEPS[0]))

static int is_patch_enabled(const char *id) {
    for (size_t i = 0; i < NUM_PATCHES; i++) {
        if (strcmp(PATCHES[i].id, id) == 0) return PATCHES[i].enabled;
    }
    return 0;
}

static int str_in_list(const char *s, const char *const list[5]) {
    for (int i = 0; i < 5 && list[i]; i++) {
        if (strcmp(s, list[i]) == 0) return 1;
    }
    return 0;
}

static int ends_with(const char *s, const char *suffix) {
    size_t sl = strlen(s), xl = strlen(suffix);
    return sl >= xl && strcmp(s + sl - xl, suffix) == 0;
}

static int starts_with(const char *s, const char *prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

/* ============================================================================
 * In-Place Bytecode Patchers
 * ========================================================================== */
static int apply_return_const(uint8_t *code_item, size_t max_len, const char *ret_type, int val) {
    if (max_len < 16) return 0;
    uint16_t regs = rd16(code_item + 0);
    uint32_t insns_size = rd32(code_item + 12);
    if (16u + (size_t)insns_size * 2u > max_len) return 0;
    uint8_t *insns = code_item + 16;

    char r = ret_type[0];
    uint32_t need = (r == 'V') ? 1u : 2u;
    if (r == 'J' || r == 'D' || insns_size < need || (r != 'V' && regs < 1)) return 0;

    /* Find the first valid instruction boundary >= need so we never split an instruction */
    uint32_t bound = 0;
    while (bound < need && bound < insns_size) {
        uint32_t w = dalvik_insn_units(insns, bound, insns_size);
        if (bound + w > insns_size) break;
        bound += w;
    }
    if (bound < need) return 0;

    if (r == 'V') {
        wr16(insns + 0, 0x000Eu); /* return-void */
    } else {
        uint16_t c4 = (uint16_t)(0x0012u | (((uint16_t)(val & 0xF)) << 12)); /* const/4 v0, val */
        uint16_t ret_op = (r == 'L' || r == '[') ? 0x0011u : 0x000Fu;       /* return[-object] v0 */
        wr16(insns + 0, c4);
        wr16(insns + 2, ret_op);
    }
    /* Pad any leftover units of the replaced first instruction(s) with NOP */
    for (uint32_t k = need; k < bound; k++) wr16(insns + k * 2, 0x0000u);
    return 1;
}

static int apply_nop_or_force(const dex_view *dv, uint8_t *code_item, size_t max_len,
                              const patch_step *st, int *err_out) {
    if (max_len < 16) return 0;
    uint32_t insns_size = rd32(code_item + 12);
    if (16u + (size_t)insns_size * 2u > max_len) return 0;
    uint8_t *insns = code_item + 16;

    int changed = 0;
    uint32_t pc = 0;
    char pbuf[512], fbuf[1024];

    while (pc < insns_size) {
        uint16_t u0 = rd16(insns + pc * 2);
        uint8_t op = (uint8_t)(u0 & 0xFF);
        uint32_t w = dalvik_insn_units(insns, pc, insns_size);
        if (pc + w > insns_size) break;

        if (is_invoke_opcode(op) && w == 3) {
            uint16_t midx = rd16(insns + (pc + 1) * 2);
            if (dex_format_method(dv, midx, NULL, NULL, pbuf, sizeof(pbuf), NULL, fbuf, sizeof(fbuf))) {
                int match = 0;
                if (st->kind == ACT_NOP_INVOKE) {
                    match = (strcmp(fbuf, st->target_desc) == 0);
                } else if (st->kind == ACT_FORCE_RESULT_APPOPS) {
                    match = (strstr(fbuf, "AppOpsHelper;->noteOp(") != NULL &&
                             ends_with(fbuf, "Landroid/location/util/identity/CallerIdentity;)Z"));
                } else if (st->kind == ACT_FORCE_RESULT_OVERLAY_SIG) {
                    match = starts_with(fbuf, "Lcom/android/server/pm/PackageManagerServiceUtils;->comparePackageSignatures(");
                }

                if (match) {
                    if (st->kind == ACT_NOP_INVOKE) {
                        wr16(insns + (pc + 0) * 2, 0x0000u);
                        wr16(insns + (pc + 1) * 2, 0x0000u);
                        wr16(insns + (pc + 2) * 2, 0x0000u);
                        changed = 1;
                    } else if (pc + 3 < insns_size) {
                        uint16_t nxt = rd16(insns + (pc + 3) * 2);
                        if ((nxt & 0xFF) == 0x0Au) { /* move-result vAA */
                            uint8_t reg = (uint8_t)(nxt >> 8);
                            if (reg > 15) {
                                fprintf(stderr, "ERROR: %s/%s: v%u too high for const/4\n",
                                        st->patch_id, st->step_name, reg);
                                *err_out = 1;
                                return 0;
                            }
                            wr16(insns + (pc + 0) * 2, 0x0000u);
                            wr16(insns + (pc + 1) * 2, 0x0000u);
                            wr16(insns + (pc + 2) * 2, 0x0000u);
                            uint16_t c4 = (uint16_t)(0x0012u | ((uint16_t)reg << 8) | (((uint16_t)(st->const_val & 0xF)) << 12));
                            wr16(insns + (pc + 3) * 2, c4);
                            changed = 1;
                            pc += 4;
                            continue;
                        }
                    }
                }
            }
        }
        pc += w;
    }
    return changed;
}

static int patch_dex_buffer(uint8_t *buf, size_t len, const char *dex_name, int *err_out) {
    int any_changed = 0;
    size_t off = 0;
    char pbuf[512];

    /* Loop supports both standard DEX 035-040 and Android 15+ DEX 041 multi-DEX containers */
    while (off + 112 <= len) {
        dex_view dv;
        if (!dex_parse_header(buf + off, len - off, &dv)) break;
        int sec_changed = 0;

        for (uint32_t ci = 0; ci < dv.cls_sz; ci++) {
            size_t co = (size_t)dv.cls_off + (size_t)ci * 32;
            if (co + 32 > dv.size) break;
            uint32_t cidx = rd32(dv.base + co);
            uint32_t cdata_off = rd32(dv.base + co + 24);
            if (!cdata_off || cdata_off >= dv.size) continue;
            const char *cname = dex_get_type(&dv, cidx);

            /* Quick check if any enabled step targets this class */
            int interested = 0;
            for (size_t si = 0; si < NUM_STEPS; si++) {
                if (is_patch_enabled(STEPS[si].patch_id) && str_in_list(cname, STEPS[si].classes)) {
                    interested = 1;
                    break;
                }
            }
            if (!interested) continue;

            size_t p = cdata_off;
            uint32_t sf = 0, ifld = 0, dm = 0, vm = 0;
            if (!read_uleb128(dv.base, dv.size, &p, &sf)) continue;
            if (!read_uleb128(dv.base, dv.size, &p, &ifld)) continue;
            if (!read_uleb128(dv.base, dv.size, &p, &dm)) continue;
            if (!read_uleb128(dv.base, dv.size, &p, &vm)) continue;
            for (uint32_t k = 0; k < sf + ifld; k++) {
                uint32_t dummy;
                if (!read_uleb128(dv.base, dv.size, &p, &dummy)) break;
                if (!read_uleb128(dv.base, dv.size, &p, &dummy)) break;
            }

            uint32_t counts[2] = { dm, vm };
            for (int grp = 0; grp < 2; grp++) {
                uint32_t midx = 0;
                for (uint32_t mi = 0; mi < counts[grp]; mi++) {
                    uint32_t diff = 0, acc = 0, coff = 0;
                    if (!read_uleb128(dv.base, dv.size, &p, &diff)) break;
                    if (!read_uleb128(dv.base, dv.size, &p, &acc)) break;
                    if (!read_uleb128(dv.base, dv.size, &p, &coff)) break;
                    midx += diff;
                    if (!coff || coff + 16 > dv.size) continue;

                    const char *mcls = "", *mname = "", *mret = "";
                    if (!dex_format_method(&dv, midx, &mcls, &mname, pbuf, sizeof(pbuf), &mret, NULL, 0))
                        continue;

                    for (size_t si = 0; si < NUM_STEPS; si++) {
                        patch_step *st = &STEPS[si];
                        if (!is_patch_enabled(st->patch_id)) continue;
                        if (!str_in_list(cname, st->classes)) continue;
                        if (st->method_names[0] != NULL && !str_in_list(mname, st->method_names)) continue;
                        if (st->param_desc != NULL && strcmp(pbuf, st->param_desc) != 0) continue;

                        int ch = 0;
                        if (st->kind == ACT_RETURN_CONST) {
                            ch = apply_return_const(dv.base + coff, dv.size - coff, mret, st->const_val);
                        } else {
                            ch = apply_nop_or_force(&dv, dv.base + coff, dv.size - coff, st, err_out);
                        }
                        if (ch) {
                            st->hits++;
                            sec_changed = 1;
                            printf("patched %s/%s -> %s->%s(%s)%s [%s]\n",
                                   st->patch_id, st->step_name, cname, mname, pbuf, mret, dex_name);
                        }
                    }
                }
            }
        }

        if (sec_changed) {
            dex_update_checksums(&dv);
            any_changed = 1;
        }
        off += dv.size;
    }
    return any_changed;
}

/* ============================================================================
 * Minimal Self-Contained ZIP Reader & 4-Byte Zipaligned Writer (using zlib)
 * ========================================================================== */
typedef struct {
    char *name;
    uint16_t method;
    uint16_t mod_time;
    uint16_t mod_date;
    uint32_t crc;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint32_t local_off;
    uint8_t *data;      /* uncompressed bytes (only filled for modified or raw copy) */
    uint8_t *raw_comp;  /* original compressed bytes for untouched DEFLATED entries */
    int modified;
} zip_ent;

static int is_classes_dex(const char *name) {
    if (strncmp(name, "classes", 7) != 0) return 0;
    const char *p = name + 7;
    while (isdigit((unsigned char)*p)) p++;
    return strcmp(p, ".dex") == 0;
}

static uint8_t *read_entire_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    uint8_t *b = (uint8_t *)malloc((size_t)sz + 1);
    if (!b) { fclose(f); return NULL; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f);
    *out_len = (size_t)sz;
    return b;
}

static int inflate_raw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return 0;
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)src_len;
    zs.next_out = (Bytef *)dst;
    zs.avail_out = (uInt)dst_len;
    int r = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return (r == Z_STREAM_END && zs.total_out == dst_len);
}

static uint8_t *deflate_raw(const uint8_t *src, size_t src_len, size_t *out_len) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return NULL;
    size_t cap = deflateBound(&zs, (uLong)src_len) + 64;
    uint8_t *dst = (uint8_t *)malloc(cap);
    if (!dst) { deflateEnd(&zs); return NULL; }
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)src_len;
    zs.next_out = dst;
    zs.avail_out = (uInt)cap;
    int r = deflate(&zs, Z_FINISH);
    *out_len = zs.total_out;
    deflateEnd(&zs);
    if (r != Z_STREAM_END) { free(dst); return NULL; }
    return dst;
}

static int patch_jar(const char *in_path, const char *out_path, int api) {
    size_t flen = 0;
    uint8_t *fbuf = read_entire_file(in_path, &flen);
    if (!fbuf) {
        fprintf(stderr, "ERROR: cannot read %s\n", in_path);
        return 1;
    }

    /* Locate End of Central Directory (EOCD) */
    size_t eocd = 0;
    int found_eocd = 0;
    size_t min_pos = (flen > 65557) ? (flen - 65557) : 0;
    for (size_t pos = flen - 22; ; pos--) {
        if (rd32(fbuf + pos) == 0x06054b50u) { eocd = pos; found_eocd = 1; break; }
        if (pos == min_pos) break;
    }
    if (!found_eocd) {
        fprintf(stderr, "ERROR: invalid ZIP/JAR (no EOCD): %s\n", in_path);
        free(fbuf);
        return 1;
    }

    uint16_t count = rd16(fbuf + eocd + 10);
    uint32_t cd_off = rd32(fbuf + eocd + 16);
    zip_ent *ents = (zip_ent *)calloc(count, sizeof(zip_ent));
    if (!ents) { free(fbuf); return 1; }

    size_t cpos = cd_off;
    int dex_found = 0, dex_modified = 0, patch_err = 0;

    for (uint16_t i = 0; i < count; i++) {
        if (cpos + 46 > flen || rd32(fbuf + cpos) != 0x02014b50u) {
            fprintf(stderr, "ERROR: corrupt central directory\n");
            free(ents); free(fbuf); return 1;
        }
        zip_ent *e = &ents[i];
        e->method      = rd16(fbuf + cpos + 10);
        e->mod_time    = rd16(fbuf + cpos + 12);
        e->mod_date    = rd16(fbuf + cpos + 14);
        e->crc         = rd32(fbuf + cpos + 16);
        e->comp_size   = rd32(fbuf + cpos + 20);
        e->uncomp_size = rd32(fbuf + cpos + 24);
        uint16_t nlen  = rd16(fbuf + cpos + 28);
        uint16_t xlen  = rd16(fbuf + cpos + 30);
        uint16_t clen  = rd16(fbuf + cpos + 32);
        e->local_off   = rd32(fbuf + cpos + 42);

        e->name = (char *)malloc(nlen + 1);
        memcpy(e->name, fbuf + cpos + 46, nlen);
        e->name[nlen] = '\0';
        cpos += 46 + nlen + xlen + clen;

        if (e->local_off + 30 > flen || rd32(fbuf + e->local_off) != 0x04034b50u) continue;
        uint16_t lnlen = rd16(fbuf + e->local_off + 26);
        uint16_t lxlen = rd16(fbuf + e->local_off + 28);
        size_t data_off = (size_t)e->local_off + 30 + lnlen + lxlen;
        if (data_off + e->comp_size > flen) continue;
        e->raw_comp = fbuf + data_off;

        if (is_classes_dex(e->name)) {
            dex_found++;
            e->data = (uint8_t *)malloc(e->uncomp_size);
            if (!e->data) { patch_err = 1; break; }
            if (e->method == 0) {
                memcpy(e->data, e->raw_comp, e->uncomp_size);
            } else if (e->method == 8) {
                if (!inflate_raw(e->raw_comp, e->comp_size, e->data, e->uncomp_size)) {
                    fprintf(stderr, "ERROR: inflate failed for %s\n", e->name);
                    patch_err = 1; break;
                }
            } else {
                fprintf(stderr, "ERROR: unsupported zip method %u for %s\n", e->method, e->name);
                patch_err = 1; break;
            }
            if (patch_dex_buffer(e->data, e->uncomp_size, e->name, &patch_err)) {
                e->modified = 1;
                e->crc = (uint32_t)crc32(0L, e->data, e->uncomp_size);
                dex_modified++;
            } else {
                free(e->data);
                e->data = NULL;
            }
        }
    }

    if (dex_found == 0) {
        fprintf(stderr, "ERROR: no classes*.dex in %s (stripped jar?)\n", in_path);
        patch_err = 1;
    }

    /* Validate every enabled patch hit at least one required step */
    for (size_t pi = 0; pi < NUM_PATCHES; pi++) {
        if (!PATCHES[pi].enabled) continue;
        int req_hits = 0, any_req = 0;
        for (size_t si = 0; si < NUM_STEPS; si++) {
            if (strcmp(STEPS[si].patch_id, PATCHES[pi].id) == 0 && STEPS[si].required_any) {
                any_req = 1;
                req_hits += STEPS[si].hits;
            }
        }
        if (any_req && req_hits == 0) {
            fprintf(stderr, "ERROR: %s: no required target matched on API %d\n", PATCHES[pi].id, api);
            patch_err = 1;
        }
    }

    if (!patch_err && dex_modified == 0) {
        fprintf(stderr, "ERROR: nothing was modified\n");
        patch_err = 1;
    }

    int rc = 0;
    if (!patch_err) {
        FILE *of = fopen(out_path, "wb");
        if (!of) {
            fprintf(stderr, "ERROR: cannot write %s\n", out_path);
            rc = 1;
        } else {
            uint32_t *new_offs = (uint32_t *)calloc(count, sizeof(uint32_t));
            uint32_t *new_csz  = (uint32_t *)calloc(count, sizeof(uint32_t));
            uint32_t offset = 0;

            for (uint16_t i = 0; i < count; i++) {
                zip_ent *e = &ents[i];
                uint16_t nlen = (uint16_t)strlen(e->name);
                const uint8_t *payload = e->raw_comp;
                uint32_t csz = e->comp_size;
                uint8_t *recomp = NULL;

                if (e->modified) {
                    if (e->method == 0) {
                        payload = e->data;
                        csz = e->uncomp_size;
                    } else {
                        size_t rlen = 0;
                        recomp = deflate_raw(e->data, e->uncomp_size, &rlen);
                        if (!recomp) { rc = 1; break; }
                        payload = recomp;
                        csz = (uint32_t)rlen;
                    }
                }

                /* 4-byte zipalign padding for STORED entries (matches Engine.java 0xd935) */
                uint8_t extra[8];
                uint16_t xlen = 0;
                if (e->method == 0) {
                    uint32_t data_start = offset + 30u + nlen;
                    uint32_t pad = (4u - (data_start % 4u)) % 4u;
                    if (pad != 0) {
                        xlen = (uint16_t)(pad + 4u);
                        memset(extra, 0, sizeof(extra));
                        extra[0] = 0x35; extra[1] = 0xD9;
                        extra[2] = (uint8_t)pad; extra[3] = 0;
                    }
                }

                new_offs[i] = offset;
                new_csz[i]  = csz;

                uint8_t lfh[30];
                wr32(lfh + 0,  0x04034b50u);
                wr16(lfh + 4,  20);
                wr16(lfh + 6,  0);
                wr16(lfh + 8,  e->method);
                wr16(lfh + 10, e->mod_time);
                wr16(lfh + 12, e->mod_date);
                wr32(lfh + 14, e->crc);
                wr32(lfh + 18, csz);
                wr32(lfh + 22, e->uncomp_size);
                wr16(lfh + 26, nlen);
                wr16(lfh + 28, xlen);

                fwrite(lfh, 1, 30, of);
                fwrite(e->name, 1, nlen, of);
                if (xlen) fwrite(extra, 1, xlen, of);
                if (csz) fwrite(payload, 1, csz, of);
                offset += 30u + nlen + xlen + csz;
                free(recomp);
            }

            if (rc == 0) {
                uint32_t cd_start = offset;
                for (uint16_t i = 0; i < count; i++) {
                    zip_ent *e = &ents[i];
                    uint16_t nlen = (uint16_t)strlen(e->name);
                    uint8_t cdh[46];
                    wr32(cdh + 0,  0x02014b50u);
                    wr16(cdh + 4,  20);
                    wr16(cdh + 6,  20);
                    wr16(cdh + 8,  0);
                    wr16(cdh + 10, e->method);
                    wr16(cdh + 12, e->mod_time);
                    wr16(cdh + 14, e->mod_date);
                    wr32(cdh + 16, e->crc);
                    wr32(cdh + 20, new_csz[i]);
                    wr32(cdh + 24, e->uncomp_size);
                    wr16(cdh + 28, nlen);
                    wr16(cdh + 30, 0);
                    wr16(cdh + 32, 0);
                    wr16(cdh + 34, 0);
                    wr16(cdh + 36, 0);
                    wr32(cdh + 38, 0);
                    wr32(cdh + 42, new_offs[i]);
                    fwrite(cdh, 1, 46, of);
                    fwrite(e->name, 1, nlen, of);
                    offset += 46u + nlen;
                }
                uint32_t cd_size = offset - cd_start;
                uint8_t endr[22];
                wr32(endr + 0,  0x06054b50u);
                wr16(endr + 4,  0);
                wr16(endr + 6,  0);
                wr16(endr + 8,  count);
                wr16(endr + 10, count);
                wr32(endr + 12, cd_size);
                wr32(endr + 16, cd_start);
                wr16(endr + 20, 0);
                fwrite(endr, 1, 22, of);
            }
            fclose(of);
            free(new_offs);
            free(new_csz);
        }
    } else {
        rc = 1;
    }

    for (uint16_t i = 0; i < count; i++) {
        free(ents[i].name);
        free(ents[i].data);
    }
    free(ents);
    free(fbuf);

    if (rc == 0) {
        printf("[OK] Native DEX patch complete: %d/%d dex modified -> %s\n", dex_modified, dex_found, out_path);
    }
    return rc;
}

int main(int argc, char **argv) {
    const char *in_jar = NULL, *out_jar = NULL, *patches_csv = NULL;
    int api = 34;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--in") == 0 && i + 1 < argc) in_jar = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_jar = argv[++i];
        else if (strcmp(argv[i], "--api") == 0 && i + 1 < argc) api = atoi(argv[++i]);
        else if (strcmp(argv[i], "--patches") == 0 && i + 1 < argc) patches_csv = argv[++i];
        else if (strcmp(argv[i], "--list") == 0) {
            for (size_t k = 0; k < NUM_PATCHES; k++) {
                if (api >= PATCHES[k].min_api) printf("%s\n", PATCHES[k].id);
            }
            return 0;
        }
    }

    if (!in_jar || !out_jar || !patches_csv) {
        fprintf(stderr, "Usage: %s --in <services.jar> --out <patched.jar> --api <sdk> --patches <csv>\n", argv[0]);
        return 2;
    }

    char *csv = strdup(patches_csv);
    int active_cnt = 0;
    for (char *tok = strtok(csv, ","); tok; tok = strtok(NULL, ",")) {
        while (*tok == ' ') tok++;
        int found = 0;
        for (size_t k = 0; k < NUM_PATCHES; k++) {
            if (strcmp(PATCHES[k].id, tok) == 0) {
                found = 1;
                if (api >= PATCHES[k].min_api) {
                    PATCHES[k].enabled = 1;
                    active_cnt++;
                } else {
                    printf("skip %s (requires API %d+, device is API %d)\n", tok, PATCHES[k].min_api, api);
                }
                break;
            }
        }
        if (!found) {
            fprintf(stderr, "ERROR: unknown patch '%s'\n", tok);
            free(csv);
            return 1;
        }
    }
    free(csv);

    if (active_cnt == 0) {
        fprintf(stderr, "ERROR: no applicable patches selected for API %d\n", api);
        return 1;
    }

    return patch_jar(in_jar, out_jar, api);
}
