/*
 * gkbridge: drive the vendor Gatekeeper HAL over binder to get a HAT
 * (hardware auth token) for a given challenge.  Runs inside /opt/teeiroot.
 *
 * Build with bionic (see build_gkb.sh), entry via crt.S / __libc_init.
 */
typedef unsigned long size_t;
typedef __builtin_va_list va_list;
#define va_start __builtin_va_start
#define va_end __builtin_va_end

typedef signed int int32_t;
typedef unsigned int uint32_t;
typedef unsigned long long uint64_t;
typedef unsigned char uint8_t;
typedef signed char int8_t;

extern long write(int, const void *, size_t);
extern int vsnprintf(char *, size_t, const char *, va_list);
extern int open(const char *, int, ...);
extern long read(int, void *, size_t);
extern int close(int);
extern void *memset(void *, int, size_t);
extern int strcmp(const char *, const char *);
extern unsigned long strtoul(const char *, char **, int);

/* ---- libbinder_ndk C API ---- */
struct AIBinder;
struct AParcel;
struct AStatus;
typedef struct AIBinder AIBinder;
typedef struct AParcel AParcel;
typedef struct AStatus AStatus;
typedef int32_t binder_status_t;
typedef uint32_t transaction_code_t;
typedef int bool_t;

extern AIBinder *AServiceManager_getService(const char *instance);
extern AIBinder *AServiceManager_checkService(const char *instance);
extern int AIBinder_associateClass(AIBinder *, const void *);
extern const void *AIBinder_Class_define(const char *, void *, void *, void *);
extern binder_status_t AIBinder_prepareTransaction(AIBinder *, AParcel **);
extern binder_status_t AIBinder_transact(AIBinder *, transaction_code_t, AParcel **, AParcel **, uint32_t);
extern void AIBinder_decStrong(AIBinder *);
extern binder_status_t AParcel_writeInt32(AParcel *, int32_t);
extern binder_status_t AParcel_writeInt64(AParcel *, long long);
extern binder_status_t AParcel_writeByteArray(AParcel *, const int8_t *, int32_t);
extern binder_status_t AParcel_readInt32(const AParcel *, int32_t *);
extern binder_status_t AParcel_readInt64(const AParcel *, long long *);
extern binder_status_t AParcel_readStatusHeader(const AParcel *, AStatus **);
extern bool_t AStatus_isOk(const AStatus *);
extern void AStatus_delete(AStatus *);
extern binder_status_t AParcel_readByteArray(const AParcel *, void *, void *);
extern int32_t AParcel_getDataPosition(const AParcel *);
extern binder_status_t AParcel_setDataPosition(const AParcel *, int32_t);
extern void AParcel_delete(AParcel *);

#define GK_SERVICE "android.hardware.gatekeeper.IGatekeeper/default"
#define GK_HANDLE_FILE "/data/vendor/thh/gk_handle.bin"
#define GK_PW "12345678"

static void p(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof buf) n = (int)(sizeof buf - 1);
    write(2, buf, (size_t)n);
}

static void phex(const char *tag, const uint8_t *d, int n) {
    char buf[8 + 256 * 2 + 4];
    int i, k = 0;
    const char *hx = "0123456789abcdef";
    for (i = 0; tag[i] && k < 8; i++) buf[k++] = tag[i];
    for (i = 0; i < n && k < (int)sizeof(buf) - 4; i++) {
        buf[k++] = hx[(d[i] >> 4) & 15];
        buf[k++] = hx[d[i] & 15];
    }
    buf[k++] = '\n';
    write(2, buf, (size_t)k);
}

static int hex2bin(const char *s, uint8_t *out, int cap) {
    int n = 0;
    while (s[0] && s[1] && n < cap) {
        int hi = -1, lo = -1;
        char a = s[0], b = s[1];
        hi = (a >= '0' && a <= '9') ? a - '0' : (a >= 'a' && a <= 'f') ? a - 'a' + 10 : (a >= 'A' && a <= 'F') ? a - 'A' + 10 : -1;
        lo = (b >= '0' && b <= '9') ? b - '0' : (b >= 'a' && b <= 'f') ? b - 'a' + 10 : (b >= 'A' && b <= 'F') ? b - 'A' + 10 : -1;
        if (hi < 0 || lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
        s += 2;
    }
    return n;
}

struct barr {
    uint8_t *p;
    int cap;
    int len;
};

static bool_t barr_alloc(void *ctx, int32_t len, int8_t **out) {
    struct barr *b = (struct barr *)ctx;
    if (len < 0 || len > b->cap) return 0;
    b->len = (int)len;
    *out = (int8_t *)b->p;
    return 1;
}

static AIBinder *svc;

static void *gk_on_create(void *args) { (void)args; return 0; }
static void gk_on_destroy(void *userData) { (void)userData; }
static int gk_on_transact(AIBinder *binder, uint32_t code, const AParcel *in, AParcel *out) {
    (void)binder; (void)code; (void)in; (void)out;
    return -38;
}

static AIBinder *gk_service(void) {
    static const void *clazz;
    if (!svc) {
        if (!clazz) {
            clazz = AIBinder_Class_define("android.hardware.gatekeeper.IGatekeeper",
                                          (void *)gk_on_create, (void *)gk_on_destroy, (void *)gk_on_transact);
            p("class=%p\n", clazz);
        }
        svc = AServiceManager_getService(GK_SERVICE);
        p("getService(%s) = %p\n", GK_SERVICE, svc);
        if (svc && clazz) {
            p("associateClass = %d\n", AIBinder_associateClass(svc, clazz));
        }
    }
    return svc;
}

/* returns 0 on success, otherwise a negated step number */
static int gk_enroll(uint32_t uid, const uint8_t *ch, int chl,
                     const uint8_t *cp, int cpl,
                     const uint8_t *np, int npl,
                     uint8_t *out, int *outl) {
    AIBinder *b = gk_service();
    AParcel *in = 0, *outp = 0;
    binder_status_t st;
    AStatus *as = 0;
    int32_t present = 0, size = 0, status = 0;
    struct barr bf;

    if (!b) return -1;
    st = AIBinder_prepareTransaction(b, &in);
    if (st) { p("prepareTransaction st=%d\n", (int)st); return -2; }
    AParcel_writeInt32(in, (int32_t)uid);
    AParcel_writeByteArray(in, (const int8_t *)ch, chl);
    AParcel_writeByteArray(in, (const int8_t *)cp, cpl);
    AParcel_writeByteArray(in, (const int8_t *)np, npl);
    st = AIBinder_transact(b, 3, &in, &outp, 0x10000020u);
    p("enroll transact st=%d in=%p out=%p\n", (int)st, in, outp);
    if (st) return -3;
    if (!outp) return -4;

    if (AParcel_readStatusHeader(outp, &as)) return -5;
    if (!as || !AStatus_isOk(as)) { p("enroll status not ok\n"); if (as) AStatus_delete(as); return -6; }
    AStatus_delete(as);
    if (AParcel_readInt32(outp, &present)) return -7;
    p("enroll present=%d\n", present);
    if (present != 1) return -8;
    if (AParcel_readInt32(outp, &size)) return -9;
    if (AParcel_readInt32(outp, &status)) return -10;
    /* GatekeeperEnrollResponse layout: int32 status, int32 pad, int64 pad, byte[] data */
    {
        int32_t x = 0;
        long long y = 0;
        if (AParcel_readInt32(outp, &x)) return -11;
        if (AParcel_readInt64(outp, &y)) return -12;
        p("enroll gk status=%d size=%d extra=%d/%lld\n", status, size, (int)x, y);
    }
    bf.p = out; bf.cap = *outl; bf.len = 0;
    {
        int32_t rc2 = AParcel_readByteArray(outp, &bf, (void *)barr_alloc);
        p("readByteArray rc=%d len=%d\n", (int)rc2, bf.len);
    }
    *outl = bf.len;
    AParcel_delete(outp);
    return status;
}

static int gk_verify(uint32_t uid, uint64_t challenge,
                     const uint8_t *handle, int hlen,
                     const uint8_t *pw, int plen,
                     uint8_t *out, int *outl) {
    AIBinder *b = gk_service();
    AParcel *in = 0, *outp = 0;
    binder_status_t st;
    AStatus *as = 0;
    int32_t present = 0, size = 0, status = 0, timeout = 0;
    struct barr bf;

    if (!b) return -1;
    st = AIBinder_prepareTransaction(b, &in);
    if (st) { p("prepareTransaction st=%d\n", (int)st); return -2; }
    AParcel_writeInt32(in, (int32_t)uid);
    AParcel_writeInt64(in, (long long)challenge);
    AParcel_writeByteArray(in, (const int8_t *)handle, hlen);
    AParcel_writeByteArray(in, (const int8_t *)pw, plen);
    st = AIBinder_transact(b, 4, &in, &outp, 0x10000020u);
    p("verify transact st=%d in=%p out=%p\n", (int)st, in, outp);
    if (st) return -3;
    if (!outp) return -4;

    if (AParcel_readStatusHeader(outp, &as)) return -5;
    if (!as || !AStatus_isOk(as)) { p("verify status not ok\n"); if (as) AStatus_delete(as); return -6; }
    AStatus_delete(as);
    if (AParcel_readInt32(outp, &present)) return -7;
    if (present != 1) { p("verify present=%d\n", present); return -8; }
    if (AParcel_readInt32(outp, &size)) return -9;
    if (AParcel_readInt32(outp, &status)) return -10;
    if (AParcel_readInt32(outp, &timeout)) return -11;
    p("verify gk status=%d size=%d timeout=%d\n", status, size, timeout);
    if (status != 0) { AParcel_delete(outp); return status; }
    /* @nullable HardwareAuthToken { int32 size; int64 challenge; int64 userId;
       int64 authenticatorId; int32 authenticatorType;
       @nullable Timestamp(int64 ms) { size; int64 }; byte[] mac } */
    {
        int32_t tp = 0, tsz = 0, ts2p = 0, ts2sz = 0, maclen = 0;
        long long ch = 0, uid = 0, aid = 0, ts = 0;
        int32_t atype = 0;
        struct barr mb;
        uint8_t mac[64];
        int ok = 1;
        ok &= AParcel_readInt32(outp, &tp) == 0;
        if (tp != 1) ok = 0;
        ok &= AParcel_readInt32(outp, &tsz) == 0;
        ok &= AParcel_readInt64(outp, &ch) == 0;
        ok &= AParcel_readInt64(outp, &uid) == 0;
        ok &= AParcel_readInt64(outp, &aid) == 0;
        ok &= AParcel_readInt32(outp, &atype) == 0;
        ok &= AParcel_readInt32(outp, &ts2p) == 0;
        ok &= AParcel_readInt32(outp, &ts2sz) == 0;
        ok &= AParcel_readInt64(outp, &ts) == 0;
        mb.p = mac; mb.cap = (int)sizeof mac; mb.len = 0;
        ok &= AParcel_readByteArray(outp, &mb, (void *)barr_alloc) == 0;
        p("token present=%d size=%d ch=%llx uid=%llx aid=%llx type=%d ts=%lld maclen=%d ok=%d\n",
          tp, tsz, ch, uid, aid, atype, ts, mb.len, ok);
        if (!ok || mb.len != 32) { AParcel_delete(outp); return -12; }
        /* build 69-byte hw_auth_token_t */
        if (mb.len == 32 && *outl >= 69) {
            int i, k = 0;
            uint8_t *h = out;
            long long vals[4];
            int j;
            h[k++] = 0;                     /* version */
            for (j = 0; j < 8; j++) h[k++] = (uint8_t)((ch >> (8 * j)) & 0xff);
            for (j = 0; j < 8; j++) h[k++] = (uint8_t)((uid >> (8 * j)) & 0xff);
            for (j = 0; j < 8; j++) h[k++] = (uint8_t)((aid >> (8 * j)) & 0xff);
            for (j = 3; j >= 0; j--) h[k++] = (uint8_t)((atype >> (8 * j)) & 0xff);
            for (j = 7; j >= 0; j--) h[k++] = (uint8_t)((ts >> (8 * j)) & 0xff);
            for (i = 0; i < 32; i++) h[k++] = mac[i];
            *outl = k;
        }
        AParcel_delete(outp);
        p("HAT assembled len=%d\n", *outl);
        return 0;
    }
}

static int load_handle(uint8_t *buf, int cap) {
    int fd = open(GK_HANDLE_FILE, 0);
    long n;
    if (fd < 0) return -1;
    n = read(fd, buf, (size_t)cap);
    close(fd);
    return (int)n;
}

static int save_handle(const uint8_t *buf, int len) {
    int fd = open(GK_HANDLE_FILE, 1 | 64 | 512, 0600);
    long n;
    if (fd < 0) { p("cannot open %s\n", GK_HANDLE_FILE); return -1; }
    n = write(fd, buf, (size_t)len);
    close(fd);
    return n == len ? 0 : -1;
}

/* main entry used by fpbridge too: get a 69-byte HAT for challenge */
int gk_hat_for_challenge(uint64_t challenge, uint8_t *hat69) {
    uint8_t handle[256];
    int hlen = load_handle(handle, sizeof handle);
    int hatlen = 69;
    int rc;

    if (hlen <= 0) {
        p("no stored gatekeeper handle, enrolling a password first\n");
        hlen = (int)sizeof handle;
        rc = gk_enroll(0, (const uint8_t *)"", 0, (const uint8_t *)"", 0,
                       (const uint8_t *)GK_PW, 8, handle, &hlen);
        if (rc != 0) { p("gatekeeper enroll failed rc=%d\n", rc); return -1; }
        phex("handle=", handle, hlen);
        if (save_handle(handle, hlen)) p("warning: cannot save handle\n");
    }
    hatlen = 69;
    rc = gk_verify(0, challenge, handle, hlen, (const uint8_t *)GK_PW, 8, hat69, &hatlen);
    if (rc != 0) {
        /* handle may be stale (e.g. TEE state lost); re-enroll once and retry */
        p("verify failed rc=%d, re-enrolling\n", rc);
        hlen = (int)sizeof handle;
        rc = gk_enroll(0, (const uint8_t *)"", 0, (const uint8_t *)"", 0,
                       (const uint8_t *)GK_PW, 8, handle, &hlen);
        if (rc != 0) return -1;
        save_handle(handle, hlen);
        hatlen = 69;
        rc = gk_verify(0, challenge, handle, hlen, (const uint8_t *)GK_PW, 8, hat69, &hatlen);
        if (rc != 0) return -1;
    }
    p("HAT len=%d\n", hatlen);
    return hatlen == 69 ? 0 : -1;
}

int main(int argc, char **argv, char **envp) {
    const char *mode = argc > 1 ? argv[1] : "test";
    uint8_t hat[128];
    int hatlen;

    p("gkbridge mode=%s\n", mode);
    if (strcmp(mode, "svc") == 0) {
        p("manager=%p\n", AServiceManager_getService("manager"));
        p("gk_check=%p\n", AServiceManager_checkService(GK_SERVICE));
        p("gk=%p\n", AServiceManager_getService(GK_SERVICE));
        return gk_service() ? 0 : 1;
    } else if (strcmp(mode, "enroll") == 0) {
        uint8_t handle[256];
        int hlen = (int)sizeof handle;
        int rc = gk_enroll(0, (const uint8_t *)"", 0, (const uint8_t *)"", 0,
                           (const uint8_t *)GK_PW, 8, handle, &hlen);
        p("enroll rc=%d len=%d\n", rc, hlen);
        if (rc == 0 && hlen > 0) {
            phex("handle=", handle, hlen);
            save_handle(handle, hlen);
        }
        return rc;
    } else if (strcmp(mode, "verify") == 0) {
        uint8_t handle[256];
        int hlen = load_handle(handle, sizeof handle);
        uint64_t ch = argc > 2 ? (uint64_t)strtoul(argv[2], 0, 16) : 0x1122334455667788ull;
        int rc;
        p("handle len=%d challenge=%llx\n", hlen, ch);
        if (hlen <= 0) { p("no handle\n"); return 1; }
        hatlen = (int)sizeof hat;
        rc = gk_verify(0, ch, handle, hlen, (const uint8_t *)GK_PW, 8, hat, &hatlen);
        p("verify rc=%d len=%d\n", rc, hatlen);
        if (rc == 0 && hatlen > 0) phex("hat=", hat, hatlen);
        return rc;
    } else {
        uint64_t ch = argc > 2 ? (uint64_t)strtoul(argv[2], 0, 16) : 0x1122334455667788ull;
        int rc = gk_hat_for_challenge(ch, hat);
        p("test rc=%d\n", rc);
        if (rc == 0) phex("hat=", hat, 69);
        return rc;
    }
}

struct structors {
    void *pre, *init, *fini;
    unsigned long npre, ninit, nfini;
};
struct structors __fp_structors = {0};
extern void __libc_init(void *raw, void (*onexit)(void), int (*m)(int, char **, char **), const struct structors *s) __attribute__((noreturn));

void __fp_start_c(void *raw, const struct structors *s) {
    __libc_init(raw, 0, main, s);
}
