/*
 * fpbridge: drive the vendor Goodix fingerprint HAL inside /opt/teeiroot.
 * Built for bionic (see build_fpb.sh), entry via crt.S / __libc_init.
 *
 * enroll mode now asks the vendor Gatekeeper HAL (over binder) for a real
 * HAT for the challenge the fingerprint TA handed out, because the Goodix TA
 * verifies the HAT HMAC instead of trusting a self-made token.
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

extern int vsnprintf(char *, size_t, const char *, va_list);
extern long write(int, const void *, size_t);
extern unsigned int sleep(unsigned int);
extern int usleep(unsigned int);
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern char *dlerror(void);
extern void *memset(void *, int, size_t);
extern int atoi(const char *);
extern int strcmp(const char *, const char *);
extern int open(const char *, int, ...);
extern long read(int, void *, size_t);
extern int close(int);

/* All output goes to fd 2 unbuffered (no stdio buffering). */
static void fpp(const char *fmt, ...) {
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

#define RTLD_NOW 2
#define FN(dev, off) (*(void **)((char *)(dev) + (off)))

struct structors { void *pre, *init, *fini; unsigned long npre, ninit, nfini; };
struct structors __fp_structors = {0};

extern void __libc_init(void *raw, void (*onexit)(void), int (*m)(int, char **, char **), const struct structors *s) __attribute__((noreturn));

typedef void (*notify_cb_t)(const void *msg);

static volatile int g_done;
static volatile int g_last_type;
static volatile unsigned long g_challenge;
static volatile int g_have_ch;
static volatile unsigned long g_auth_fid;
static volatile int g_err_code;

/* ---------------- Gatekeeper client (libbinder_ndk C API) ---------------- */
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
extern int AIBinder_associateClass(AIBinder *, const void *);
extern const void *AIBinder_Class_define(const char *, void *, void *, void *);
extern binder_status_t AIBinder_prepareTransaction(AIBinder *, AParcel **);
extern binder_status_t AIBinder_transact(AIBinder *, transaction_code_t, AParcel **, AParcel **, uint32_t);
extern binder_status_t AParcel_writeInt32(AParcel *, int32_t);
extern binder_status_t AParcel_writeInt64(AParcel *, long long);
extern binder_status_t AParcel_writeByteArray(AParcel *, const int8_t *, int32_t);
extern binder_status_t AParcel_readInt32(const AParcel *, int32_t *);
extern binder_status_t AParcel_readInt64(const AParcel *, long long *);
extern binder_status_t AParcel_readStatusHeader(const AParcel *, AStatus **);
extern bool_t AStatus_isOk(const AStatus *);
extern void AStatus_delete(AStatus *);
extern binder_status_t AParcel_readByteArray(const AParcel *, void *, void *);
extern void AParcel_delete(AParcel *);

#define GK_SERVICE "android.hardware.gatekeeper.IGatekeeper/default"
#define GK_HANDLE_FILE "/data/vendor/thh/gk_handle.bin"
#define GK_PW "12345678"

struct barr { uint8_t *p; int cap; int len; };

static bool_t barr_alloc(void *ctx, int32_t len, int8_t **out) {
    struct barr *b = (struct barr *)ctx;
    if (len < 0 || len > b->cap) return 0;
    b->len = (int)len;
    *out = (int8_t *)b->p;
    return 1;
}

static AIBinder *g_svc;

static void *gk_on_create(void *args) { (void)args; return 0; }
static void gk_on_destroy(void *userData) { (void)userData; }
static int gk_on_transact(AIBinder *binder, uint32_t code, const AParcel *in, AParcel *out) {
    (void)binder; (void)code; (void)in; (void)out;
    return -38;
}

static AIBinder *gk_service(void) {
    static const void *clazz;
    if (!g_svc) {
        if (!clazz) {
            clazz = AIBinder_Class_define("android.hardware.gatekeeper.IGatekeeper",
                                          (void *)gk_on_create, (void *)gk_on_destroy, (void *)gk_on_transact);
        }
        g_svc = AServiceManager_getService(GK_SERVICE);
        fpp("getService(%s) = %p\n", GK_SERVICE, g_svc);
        if (g_svc && clazz) AIBinder_associateClass(g_svc, clazz);
    }
    return g_svc;
}

static int gk_enroll_pw(uint8_t *out, int *outl) {
    AIBinder *b = gk_service();
    AParcel *in = 0, *outp = 0;
    binder_status_t st;
    AStatus *as = 0;
    int32_t present = 0, size = 0, status = 0, x = 0;
    long long y = 0;
    struct barr bf;

    if (!b) return -1;
    st = AIBinder_prepareTransaction(b, &in);
    if (st) { fpp("prepareTransaction st=%d\n", (int)st); return -2; }
    AParcel_writeInt32(in, 0);
    AParcel_writeByteArray(in, (const int8_t *)"", 0);
    AParcel_writeByteArray(in, (const int8_t *)"", 0);
    AParcel_writeByteArray(in, (const int8_t *)GK_PW, 8);
    st = AIBinder_transact(b, 3, &in, &outp, 0x10000020u);
    if (st) return -3;
    if (!outp) return -4;
    if (AParcel_readStatusHeader(outp, &as)) return -5;
    if (!as || !AStatus_isOk(as)) { if (as) AStatus_delete(as); return -6; }
    AStatus_delete(as);
    if (AParcel_readInt32(outp, &present)) return -7;
    if (present != 1) return -8;
    if (AParcel_readInt32(outp, &size)) return -9;
    if (AParcel_readInt32(outp, &status)) return -10;
    if (AParcel_readInt32(outp, &x)) return -11;
    if (AParcel_readInt64(outp, &y)) return -12;
    bf.p = out; bf.cap = *outl; bf.len = 0;
    if (AParcel_readByteArray(outp, &bf, (void *)barr_alloc)) return -13;
    *outl = bf.len;
    AParcel_delete(outp);
    fpp("gk enroll status=%d len=%d\n", status, *outl);
    return status;
}

static int gk_verify(uint64_t challenge, const uint8_t *handle, int hlen, uint8_t *hat, int *hatlen) {
    AIBinder *b = gk_service();
    AParcel *in = 0, *outp = 0;
    binder_status_t st;
    AStatus *as = 0;
    int32_t present = 0, size = 0, status = 0, timeout = 0;
    if (!b) return -1;
    st = AIBinder_prepareTransaction(b, &in);
    if (st) return -2;
    AParcel_writeInt32(in, 0);
    AParcel_writeInt64(in, (long long)challenge);
    AParcel_writeByteArray(in, (const int8_t *)handle, hlen);
    AParcel_writeByteArray(in, (const int8_t *)GK_PW, 8);
    st = AIBinder_transact(b, 4, &in, &outp, 0x10000020u);
    if (st) return -3;
    if (!outp) return -4;
    if (AParcel_readStatusHeader(outp, &as)) return -5;
    if (!as || !AStatus_isOk(as)) { if (as) AStatus_delete(as); return -6; }
    AStatus_delete(as);
    if (AParcel_readInt32(outp, &present)) return -7;
    if (present != 1) return -8;
    if (AParcel_readInt32(outp, &size)) return -9;
    if (AParcel_readInt32(outp, &status)) return -10;
    if (AParcel_readInt32(outp, &timeout)) return -11;
    if (status != 0) { AParcel_delete(outp); return status; }
    {
        int32_t tp = 0, tsz = 0, ts2p = 0, ts2sz = 0, maclen = 0;
        long long ch = 0, uid = 0, aid = 0, ts = 0;
        int32_t atype = 0;
        struct barr mb;
        uint8_t mac[64];
        int ok = 1, j, i, k = 0;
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
        fpp("gk verify status=%d ch=%llx uid=%llx type=%d ts=%lld ok=%d\n",
            status, ch, uid, atype, ts, ok);
        if (!ok || mb.len != 32 || *hatlen < 69) { AParcel_delete(outp); return -12; }
        /* build hw_auth_token_t (69 bytes, packed).
           NOTE: the vendor Gatekeeper TA serialises authenticator_type and
           timestamp in big-endian order (verified by dumping the TEE transfer
           buffer); challenge/user_id/authenticator_id are little-endian. */
        hat[k++] = 0;
        for (j = 0; j < 8; j++) hat[k++] = (uint8_t)((ch >> (8 * j)) & 0xff);
        for (j = 0; j < 8; j++) hat[k++] = (uint8_t)((uid >> (8 * j)) & 0xff);
        for (j = 0; j < 8; j++) hat[k++] = (uint8_t)((aid >> (8 * j)) & 0xff);
        for (j = 3; j >= 0; j--) hat[k++] = (uint8_t)((atype >> (8 * j)) & 0xff);
        for (j = 7; j >= 0; j--) hat[k++] = (uint8_t)((ts >> (8 * j)) & 0xff);
        for (i = 0; i < 32; i++) hat[k++] = mac[i];
        *hatlen = k;
        AParcel_delete(outp);
        return 0;
    }
}

static int gk_load_handle(uint8_t *buf, int cap) {
    int fd = open(GK_HANDLE_FILE, 0);
    long n;
    if (fd < 0) return -1;
    n = read(fd, buf, (size_t)cap);
    close(fd);
    return (int)n;
}

static int gk_save_handle(const uint8_t *buf, int len) {
    int fd = open(GK_HANDLE_FILE, 1 | 64 | 512, 0600);
    long n;
    if (fd < 0) return -1;
    n = write(fd, buf, (size_t)len);
    close(fd);
    return n == len ? 0 : -1;
}

/* returns 0 and fills hat[69] on success */
static int gk_hat_for_challenge(uint64_t challenge, uint8_t *hat69) {
    uint8_t handle[256];
    int hlen = gk_load_handle(handle, (int)sizeof handle);
    int hatlen = 69, rc;
    if (hlen <= 0) {
        fpp("no gatekeeper handle, enrolling...\n");
        hlen = (int)sizeof handle;
        rc = gk_enroll_pw(handle, &hlen);
        if (rc != 0) { fpp("gk enroll failed rc=%d\n", rc); return -1; }
        gk_save_handle(handle, hlen);
    }
    hatlen = 69;
    rc = gk_verify(challenge, handle, hlen, hat69, &hatlen);
    if (rc != 0) {
        fpp("gk verify failed rc=%d, re-enroll\n", rc);
        hlen = (int)sizeof handle;
        rc = gk_enroll_pw(handle, &hlen);
        if (rc != 0) return -1;
        gk_save_handle(handle, hlen);
        hatlen = 69;
        rc = gk_verify(challenge, handle, hlen, hat69, &hatlen);
        if (rc != 0) return -1;
    }
    return hatlen == 69 ? 0 : -1;
}

/* ------------------------------------------------------------------------- */

static void cb(const void *m) {
    const int *i = m;
    fpp("[cb] type=%d w1=%d w2=%d w3=%d w4=%d\n", i[0], i[2], i[3], i[4], i[5]);
    g_last_type = i[0];
    if (i[0] == 7) {
        g_challenge = *(const unsigned long *)((const char *)m + 8);
        g_have_ch = 1;
        fpp("[challenge] %lx\n", (unsigned long)g_challenge);
    }
    if (i[0] == 3) fpp("[enroll] fid=%d remaining=%d\n", i[2], i[3]);
    else if (i[0] == 5) { g_auth_fid = (unsigned long)(unsigned)i[2]; fpp("[auth] fid=%d (%s)\n", i[2], i[2] ? "MATCH" : "no match"); }
    else if (i[0] == 1) fpp("[acquired] info=%d\n", i[2]);
    else if (i[0] == -1) { g_err_code = i[2]; fpp("[error] code=%d\n", i[2]); }
    if (i[0] == -1) g_done = 1;
    if (i[0] == 3 && i[3] == 0) g_done = 1;
    if (i[0] == 5) g_done = 1;
}

int main(int argc, char **argv, char **envp) {
    const char *mode = argc > 1 ? argv[1] : "info";
    int secs = argc > 2 ? atoi(argv[2]) : 5;
    void *h, *mod, *methods, *dev = 0;
    const char *id, *name;
    int rc;
    unsigned long ch;

    h = dlopen("/vendor/lib64/hw/gf_fingerprint.default.so", RTLD_NOW);
    if (!h) { fpp("dlopen failed: %s\n", dlerror()); return 1; }
    fpp("dlopen ok\n");

    mod = dlsym(h, "HMI");
    if (!mod) { fpp("dlsym HMI failed: %s\n", dlerror()); return 1; }
    id = *(const char **)((char *)mod + 8);
    name = *(const char **)((char *)mod + 0x10);
    fpp("HMI=%p id=%s name=%s\n", mod, id ? id : "(null)", name ? name : "(null)");

    methods = *(void **)((char *)mod + 0x20);
    fpp("methods=%p\n", methods);
    rc = ((int (*)(void *, const char *, void **))(*(void **)methods))(mod, id, &dev);
    fpp("open rc=%d dev=%p\n", rc, dev);
    if (rc != 0) return 2;

    rc = ((int (*)(void *, notify_cb_t))FN(dev, 0x80))(dev, cb);
    fpp("set_notify rc=%d\n", rc);

    rc = ((int (*)(void *, unsigned, const char *))FN(dev, 0xc8))(dev, 0, "/data/vendor_de/0/fpdata");
    fpp("set_active_group rc=%d\n", rc);

    fpp("get_auth_id=%lx\n", ((unsigned long (*)(void *))FN(dev, 0xa0))(dev));

    if (strcmp(mode, "info") == 0) {
        rc = ((int (*)(void *))FN(dev, 0xb8))(dev);
        fpp("enumerate rc=%d\n", rc);
        sleep((unsigned)secs);
    } else if (strcmp(mode, "auth") == 0) {
        int t, ok = 0, attempt, max_attempts;
        max_attempts = secs / 4 + 1;
        if (max_attempts > 10) max_attempts = 10;
        fpp("touch the sensor now\n");
        for (attempt = 0; attempt < max_attempts && !ok; attempt++) {
            g_done = 0; g_last_type = 0; g_auth_fid = 0; g_err_code = 0;
            rc = ((int (*)(void *, unsigned long, unsigned))FN(dev, 0xd0))(dev, 0UL, 0U);
            if (rc != 0) { fpp("authenticate rc=%d\n", rc); break; }
            for (t = 0; t < 4 && !g_done; t++) sleep(1);
            if (g_last_type == 5 && g_auth_fid) { ok = 1; break; }
            fpp("attempt %d type=%d err=%d\n", attempt, (int)g_last_type, (int)g_err_code);
            rc = ((int (*)(void *))FN(dev, 0xb0))(dev);
            usleep(100000);
        }
        fpp("AUTH_%s\n", ok ? "MATCH" : "NOMATCH");
        fpp("done\n");
        return ok ? 0 : 1;
    } else if (strcmp(mode, "enroll") == 0) {
        unsigned char hat[69];
        int t;
        ch = ((unsigned long (*)(void *))FN(dev, 0x88))(dev);
        fpp("pre_enroll=%lx\n", ch);
        for (t = 0; t < 30 && !g_have_ch; t++) usleep(100000);
        if (ch == 0) ch = g_challenge;
        fpp("using challenge %lx (have=%d)\n", ch, (int)g_have_ch);
        if (gk_hat_for_challenge((uint64_t)ch, hat) != 0) {
            fpp("gatekeeper HAT failed, aborting enroll\n");
            return 3;
        }
        fpp("HAT ready\n");
        rc = ((int (*)(void *, const void *, unsigned, unsigned))FN(dev, 0x98))(dev, hat, 0U, 60U);
        fpp("enroll rc=%d\n", rc);
        for (t = 0; t < secs && !g_done; t++) sleep(1);
        fpp("loop end t=%d done=%d last=%d\n", t, (int)g_done, (int)g_last_type);
        if (!g_done) {
            rc = ((int (*)(void *))FN(dev, 0xb0))(dev);
            fpp("cancel rc=%d\n", rc);
        }
        rc = ((int (*)(void *, unsigned long))FN(dev, 0x90))(dev, ch);
        fpp("post_enroll rc=%d\n", rc);
    } else {
        fpp("unknown mode: %s\n", mode);
    }

    fpp("done\n");
    return 0;
}

void __fp_start_c(void *raw, const struct structors *s) {
    __libc_init(raw, 0, main, s);
}
