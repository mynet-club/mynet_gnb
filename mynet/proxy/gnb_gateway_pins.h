/* Internal to gnb_proxy.c. Keep managed LAN identities out of proxy.conf.
 * Only IPv4 source addresses and the authorized exit IDs reach the driver.
 * Atomic rename publishes a complete file. An explicit zero-count generation
 * retires the last policy. Unlink is not a request to clear live protection. */
#if defined(__linux__) && !defined(__ANDROID__) && !defined(GNB_ANDROID_BUILD)
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#define GNB_GATEWAY_PINS 1
#define PIN_CAP 256
typedef struct { uint32_t addr; gnb_uuid_t exit_id; } gateway_pin_t;
typedef struct {
    char token[33];
    unsigned count;
    gateway_pin_t rows[PIN_CAP];
} gateway_pins_t;
static gateway_pins_t live_pins;
static int pins_invalid;
static pthread_mutex_t pins_writer = PTHREAD_MUTEX_INITIALIZER;

static int pin_compare(const void *left, const void *right) {
    uint32_t l = ((const gateway_pin_t *)left)->addr;
    uint32_t r = ((const gateway_pin_t *)right)->addr;
    return (l > r) - (l < r);
}
static gnb_uuid_t pin_lookup(const gateway_pins_t *s, uint32_t addr) {
    if (!s->count) return 0;
    gateway_pin_t key = {addr, 0};
    const gateway_pin_t *pin = bsearch(&key, s->rows, s->count, sizeof(key), pin_compare);
    return pin ? pin->exit_id : 0;
}
static int pin_parse(FILE *f, gateway_pins_t *s) {
    char line[96], extra;
    if (!fgets(line, sizeof(line), f) ||
        sscanf(line, "gateway-pins-v1 %32[0-9a-f] %3u%c", s->token, &s->count, &extra) != 3 ||
        strlen(s->token) != 32 || extra != '\n' || s->count > PIN_CAP)
        return -1;
    for (unsigned i = 0; i < s->count; ++i) {
        char addr[16], value[21];
        struct in_addr a;
        if (!fgets(line, sizeof(line), f) ||
            sscanf(line, "%15[0-9.] %20[0-9]%c", addr, value, &extra) != 3 ||
            extra != '\n' || value[0] == '0' || inet_pton(AF_INET, addr, &a) != 1) return -1;
        errno = 0;
        unsigned long long id = strtoull(value, NULL, 10);
        uint32_t host = ntohl(a.s_addr);
        if (errno || !id || !(host >> 24) || (host >> 24) == 127 ||
            (host >> 24) >= 224 || (host >> 16) == 0xa9fe) return -1;
        s->rows[i].addr = a.s_addr;
        s->rows[i].exit_id = id;
    }
    if (fgetc(f) != EOF || ferror(f)) return -1;
    qsort(s->rows, s->count, sizeof(s->rows[0]), pin_compare);
    for (unsigned i = 1; i < s->count; ++i)
        if (s->rows[i].addr == s->rows[i-1].addr) return -1;
    return 0;
}

static void pin_ack(const char *dir, const char *token) {
    char path[PATH_MAX+64], tmp[PATH_MAX+64];
    snprintf(path, sizeof(path), "%s/gateway.pins.ack", dir);
    snprintf(tmp, sizeof(tmp), "%s/gateway.pins.ack.XXXXXX", dir);
    int fd = mkstemp(tmp);
    if (fd < 0) return;
    int ok = write(fd, token, 32) == 32;
    if (close(fd) != 0 || !ok || rename(tmp, path)) unlink(tmp);
}

static void pin_refresh(const char *dir) {
    if (!dir || !dir[0]) return;
    pthread_mutex_lock(&pins_writer);
    char path[PATH_MAX+64];
    snprintf(path, sizeof(path), "%s/gateway.pins", dir);
    /* The single writer renames complete snapshots. Linux ctime also
     * detects same-length in-place edits in the same second. */
    static struct stat accepted;
    struct stat st;
    int found = lstat(path, &st) == 0;
    if (!found && errno == ENOENT && !live_pins.count && !pins_invalid) goto done;
    if (found && !pins_invalid && live_pins.token[0] &&
        st.st_dev == accepted.st_dev && st.st_ino == accepted.st_ino &&
        st.st_ctim.tv_sec == accepted.st_ctim.tv_sec &&
        st.st_ctim.tv_nsec == accepted.st_ctim.tv_nsec &&
        st.st_size == accepted.st_size) goto done;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    gateway_pins_t next = {0};
    int valid = 0;
    if (fd >= 0) {
        if (!fstat(fd, &st) && S_ISREG(st.st_mode) && !(st.st_mode & 0022) &&
            st.st_size <= 12000) {
            FILE *f = fdopen(fd, "r");
            if (f) {
                valid = pin_parse(f, &next) == 0;
                fclose(f);
                fd = -1;
            }
        }
        if (fd >= 0) close(fd);
    }
    if (valid) accepted = st;
    proxy_wrlock(&g_proxy_flow_lock);
    if (valid) {
        /* Do not disrupt unrelated automatic or pinned sessions. */
        for (unsigned i = 0; i < GNB_PROXY_FLOW_MAX; ++i) {
            gnb_proxy_flow_t *f = &g_proxy_flows[i];
            if (f->used && pin_lookup(&live_pins, f->src) != pin_lookup(&next, f->src)) f->used = 0;
        }
        for (unsigned i = 0; i < GNB_PROXY_FRAG_MAX; ++i) {
            gnb_proxy_frag_t *f = &g_proxy_frags[i];
            if (f->used && pin_lookup(&live_pins, f->src) != pin_lookup(&next, f->src)) f->used = 0;
        }
        live_pins = next;
    }
    pins_invalid = !valid;
    proxy_unlock(&g_proxy_flow_lock);
    if (valid) pin_ack(dir, next.token);
done:
    pthread_mutex_unlock(&pins_writer);
}
#else
#define pin_refresh(dir) ((void)0)
#endif
