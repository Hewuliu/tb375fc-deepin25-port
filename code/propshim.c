typedef unsigned long size_t;
typedef __builtin_va_list va_list;
#define va_start __builtin_va_start
#define va_end __builtin_va_end
extern int snprintf(char*, size_t, const char*, ...);
extern int vsnprintf(char*, size_t, const char*, va_list);
extern long write(int, const void*, size_t);
extern int open(const char*, int, ...);
extern int close(int);
extern int pthread_mutex_lock(void*);
extern int pthread_mutex_unlock(void*);

static long mtx[8];

#define MAXP 96
struct prop { char key[96]; char val[96]; };
static struct prop tab[MAXP];
static int ntab;
static int inited;

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

static int seq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static size_t cpy(char *d, const char *s, size_t max) {
    size_t i = 0;
    if (!s) s = "";
    while (i < max && s[i]) { d[i] = s[i]; i++; }
    d[i] = 0;
    return i;
}

static int findk(const char *k) {
    int i;
    for (i = 0; i < ntab; i++)
        if (seq(tab[i].key, k)) return i;
    return -1;
}

static void store(const char *k, const char *v) {
    int i = findk(k);
    if (i < 0) {
        if (ntab >= MAXP) return;
        i = ntab++;
        cpy(tab[i].key, k, 95);
    }
    cpy(tab[i].val, v, 95);
}

static void init_defaults(void) {
    static const char *const d[27][2] = {
        {"ro.hardware", "mt6897"},
        {"ro.board.platform", "mt6897"},
        {"ro.product.device", "TB375FC"},
        {"ro.product.model", "TB375FC"},
        {"ro.product.name", "TB375FC"},
        {"ro.product.brand", "Lenovo"},
        {"ro.product.manufacturer", "LENOVO"},
        {"ro.product.board", "P98300DA2"},
        {"ro.product.vendor.device", "TB375FC"},
        {"ro.product.vendor.model", "TB375FC"},
        {"ro.product.vendor.brand", "Lenovo"},
        {"ro.product.vendor.manufacturer", "LENOVO"},
        {"ro.build.version.release", "14"},
        {"ro.build.version.sdk", "34"},
        {"ro.vendor.build.version.release", "14"},
        {"ro.vendor.build.version.sdk", "34"},
        {"ro.crypto.state", "unencrypted"},
        {"ro.crypto.type", "none"},
        {"vendor.soter.teei.crypto.state", "unencrypted"},
        {"vold.decrypt", "trigger_restart_framework"},
        {"vold.post_fs_data_done", "1"},
        {"ro.property_service.version", "2"},
        {"sys.boot_completed", "1"},
        {"vendor.soter.teei.logini", "start"},
        {"servicemanager.ready", "true"},
        {"init.svc.servicemanager", "running"},
        {"ro.build.type", "user"},
    };
    int i;
    for (i = 0; i < 27; i++) store(d[i][0], d[i][1]);
    inited = 1;
}

static void ensure(void) { if (!inited) init_defaults(); }

static void out_line(int prio, const char *tag, const char *msg) {
    char buf[1400];
    int n;
    n = snprintf(buf, sizeof buf, "[log %d %s] %s", prio, tag ? tag : "", msg ? msg : "");
    if (n < 0) return;
    if ((size_t)n >= sizeof buf) n = (int)(sizeof buf - 2);
    while (n > 0 && buf[n - 1] == '\n') n--;
    buf[n++] = '\n';
    write(2, buf, (size_t)n);
}

int property_get(const char *key, char *value, const char *default_value) {
    char buf[320];
    size_t n;
    int i;
    if (!key) key = "";
    pthread_mutex_lock(mtx);
    ensure();
    i = findk(key);
    if (i >= 0) n = cpy(value, tab[i].val, 91);
    else n = cpy(value, default_value, 91);
    snprintf(buf, sizeof buf, "[shim] get %s -> %s\n", key, value);
    write(2, buf, slen(buf));
    pthread_mutex_unlock(mtx);
    return (int)n;
}

int __system_property_get(const char *name, char *value) {
    return property_get(name, value, "");
}

/* libbase's WaitForProperty() uses the prop_info API, not __system_property_get.
   Present every property as a constant so waits complete immediately. */
static char g_pi_dummy;
static const char *g_pi_name;

void *__system_property_find(const char *name) {
    g_pi_name = name;
    return &g_pi_dummy;
}

void __system_property_read_callback(const void *pi, void (*cb)(void *, const char *, const char *, unsigned), void *cookie) {
    static char empty[1];
    const char *v = empty;
    int i;
    (void)pi;
    ensure();
    i = g_pi_name ? findk(g_pi_name) : -1;
    if (i >= 0) v = tab[i].val;
    cb(cookie, g_pi_name ? g_pi_name : "", v, 1);
}

unsigned __system_property_serial(const void *pi) { (void)pi; return 1; }
unsigned __system_property_area_serial(void) { return 1; }
int __system_property_wait(const void *pi, unsigned old_serial, unsigned *new_serial, const void *timeout) {
    (void)pi; (void)old_serial; (void)timeout;
    if (new_serial) *new_serial = 1;
    return 0;
}

int property_set(const char *key, const char *value) {
    char buf[320];
    if (!key) key = "";
    if (!value) value = "";
    pthread_mutex_lock(mtx);
    ensure();
    store(key, value);
    snprintf(buf, sizeof buf, "[shim] set %s = %s\n", key, value);
    write(2, buf, slen(buf));
    pthread_mutex_unlock(mtx);
    return 0;
}

int __android_log_write(int prio, const char *tag, const char *msg) {
    out_line(prio, tag, msg);
    return 0;
}

int __android_log_vprint(int prio, const char *tag, const char *fmt, va_list ap) {
    char m[1024];
    vsnprintf(m, sizeof m, fmt, ap);
    out_line(prio, tag, m);
    return 0;
}

int __android_log_print(int prio, const char *tag, const char *fmt, ...) {
    va_list ap;
    char m[1024];
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    out_line(prio, tag, m);
    return 0;
}

int __android_log_buf_write(int bufID, int prio, const char *tag, const char *msg) {
    (void)bufID;
    out_line(prio, tag, msg);
    return 0;
}

int __android_log_buf_print(int bufID, int prio, const char *tag, const char *fmt, ...) {
    va_list ap;
    char m[1024];
    (void)bufID;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    out_line(prio, tag, m);
    return 0;
}

/*
 * libselinux shims: this kernel has no selinuxfs, so libselinux's status page
 * can never be opened. servicemanager's Access class treats that as fatal.
 * Report "SELinux off, everything allowed" instead.
 */
int selinux_status_open(int enforce) { (void)enforce; return 0; }
int selinux_status_updated(void) { return 0; }
void selinux_status_close(void) {}
int selinux_check_access(const char *scon, const char *tcon, const char *tclass,
                         const char *perm, void *aux) {
    (void)scon; (void)tcon; (void)tclass; (void)perm; (void)aux;
    return 0;
}
void selinux_set_callback(int type, void *cb) { (void)type; (void)cb; }
int getcon(char **context) { if (context) *context = (char *)"u:r:su:s0"; return 0; }
int getpidcon(int pid, char **context) { (void)pid; if (context) *context = (char *)"u:r:su:s0"; return 0; }
void freecon(char *con) { (void)con; }
void *selinux_android_service_context_handle(void) { return (void *)1; }
int selabel_lookup(void *handle, char **con, const char *key, int type) {
    (void)handle; (void)key; (void)type;
    if (con) *con = (char *)"u:object_r:default_android_service:s0";
    return 0;
}
void selabel_close(void *handle) { (void)handle; }

/* servicemanager calls InitLogging(argv, &base::KernelLogger); without /dev/kmsg
   every message is lost.  Redirect that logger to stderr too. */
void gk_kernel_logger(int id, int sev, const char *tag, const char *file, unsigned line, const char *msg)
    __asm__("_ZN7android4base12KernelLoggerENS0_5LogIdENS0_11LogSeverityEPKcS4_jS4_");
void gk_kernel_logger(int id, int sev, const char *tag, const char *file, unsigned line, const char *msg) {
    char buf[1200];
    int n;
    (void)id;
    (void)file;
    (void)line;
    n = snprintf(buf, sizeof buf, "[klog %d %s] %s\n", sev, tag ? tag : "", msg ? msg : "");
    if (n > 0) {
        if ((size_t)n >= sizeof buf) n = (int)(sizeof buf - 1);
        write(2, buf, (size_t)n);
    }
}

extern int ioctl(int, unsigned long, ...);

/*
 * servicemanager registers itself as Binder context manager with
 * BINDER_SET_CONTEXT_MGR_EXT and FLAT_BINDER_FLAG_TXN_SECURITY_CTX.  Every
 * transaction to it then makes the driver call security_secid_to_secctx(),
 * which returns -EOPNOTSUPP on a kernel built without SELinux, so every
 * transaction fails with BR_FAILED_REPLY.  Use the old ioctl (no security
 * context) instead; the node then has txn_security_ctx == 0.
 */
int gk_become_context_manager(void *self) __asm__("_ZN7android12ProcessState20becomeContextManagerEv");
int gk_become_context_manager(void *self) {
    int fd = *(int *)((char *)self + 0x10);
    int zero = 0;
    char buf[128];
    int n;
    if (fd < 0) return 0;
    if (ioctl(fd, 0x40046207UL /* BINDER_SET_CONTEXT_MGR */, &zero) != 0) {
        n = snprintf(buf, sizeof buf, "[shim] BINDER_SET_CONTEXT_MGR failed\n");
        if (n > 0) write(2, buf, (size_t)n);
        return 0;
    }
    n = snprintf(buf, sizeof buf, "[shim] became context manager without security ctx\n");
    if (n > 0) write(2, buf, (size_t)n);
    return 1;
}

/* ---- TEEC trace: dump TA command buffers so we can see the raw HAT ---- */
extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);

struct teec_tmpref { void *buffer; unsigned long size; };
union teec_param { struct teec_tmpref tmpref; struct { unsigned int a, b; } value; unsigned char pad[16]; };
struct teec_op { unsigned int started; unsigned int paramTypes; union teec_param params[4]; void *imp; };
typedef int (*teec_invoke_t)(void *, unsigned int, struct teec_op *, unsigned int *);

struct teec_shm { void *buffer; unsigned long size; unsigned int flags; int id; };
typedef int (*teec_regshm_t)(void *, struct teec_shm *);

static void *g_teecommon;
static void *tee_sym(const char *name) {
    if (!g_teecommon) g_teecommon = dlopen("libTEECommon.so", 2 /*RTLD_NOW*/);
    return g_teecommon ? dlsym(g_teecommon, name) : 0;
}

static void dump_hex(int fd, const unsigned char *p, unsigned long n, const char *tag) {
    char buf[64];
    char hx[] = "0123456789abcdef";
    unsigned long j;
    int k = snprintf(buf, sizeof buf, "%s n=%lu\n", tag, n);
    if (k > 0) write(fd, buf, (size_t)k);
    for (j = 0; j < n && j < 1024; j++) {
        char pair[3];
        pair[0] = hx[(p[j] >> 4) & 15];
        pair[1] = hx[p[j] & 15];
        pair[2] = ' ';
        write(fd, pair, 3);
    }
    write(fd, "\n", 1);
}

static void teec_dump(unsigned int cmd, struct teec_op *op) {
    int fd, i, k;
    char buf[256];
    fd = open("/data/local/teec_dump.txt", 1 | 64 | 1024, 0600);
    if (fd < 0) return;
    k = snprintf(buf, sizeof buf, "CMD %u types=%x\n", cmd, op ? op->paramTypes : 0);
    if (k > 0) write(fd, buf, (size_t)k);
    if (!op) { close(fd); return; }
    for (i = 0; i < 4; i++) {
        unsigned int t = (op->paramTypes >> (i * 4)) & 0xf;
        if (t == 0) continue;
        if (t == 5 || t == 6 || t == 7) {
            unsigned char *p = (unsigned char *)op->params[i].tmpref.buffer;
            unsigned long n = op->params[i].tmpref.size;
            if (p && n) dump_hex(fd, p, n, "TMPREF");
        } else {
            k = snprintf(buf, sizeof buf, "P%d value t=%u a=%08x b=%08x\n", i, t,
                         op->params[i].value.a, op->params[i].value.b);
            if (k > 0) write(fd, buf, (size_t)k);
            /* cmd 81: value carries the address of the TEEC_SharedMemory struct
               ({buffer, size, flags}); dump the transfer buffer it points to. */
            if (cmd == 81 && t == 12) {
                unsigned long addr = ((unsigned long)(unsigned int)op->params[i].value.b << 32) |
                                     (unsigned int)op->params[i].value.a;
                if (((addr >> 32) & 0xffff) == 0xffff && addr > 0x10000) {
                    unsigned char *shm = (unsigned char *)addr;
                    void *b = *(void **)shm;
                    unsigned long sz = *(unsigned long *)(shm + 8);
                    k = snprintf(buf, sizeof buf, "SHM at %lx buf=%p size=%lu\n", addr, b, sz);
                    if (k > 0) write(fd, buf, (size_t)k);
                    if (b && sz && sz <= 4096) dump_hex(fd, (unsigned char *)b, sz, "SHMBUF");
                }
            }
        }
    }
    close(fd);
}

int TEEC_InvokeCommand(void *session, unsigned int cmd, void *operation, unsigned int *ret_origin) {
    static teec_invoke_t real;
    int rc;
    if (!real) real = (teec_invoke_t)tee_sym("TEEC_InvokeCommand");
    if (!real) return -1;
    rc = real(session, cmd, (struct teec_op *)operation, ret_origin);
    if (!rc) teec_dump(cmd, (struct teec_op *)operation);
    return rc;
}

/* libgoodixfingerprint.so: exported void registerService(); skip binder registration. */
void _Z15registerServicev(void) {
    static const char msg[] = "[shim] skipped binder service registration\n";
    write(2, msg, sizeof msg - 1);
}
