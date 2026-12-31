/* A7C NFC WiFi Direct: make camera NFC emit standard Android WFA WSC
 * (application/vnd.wfa.wsc) Wi-Fi credential NDEF so the phone's built-in
 * NFC service connects directly without launching the Sony app.
 *
 * FW 2.00 only. Runs inside im.elf (same process as libInfraNfc.so).
 * Intercepts create_ndef_data via its PLT GOT slot (0xE340), then rewrites
 * m_ndef_data and the Type 3 attribute block using decrypted m_ssid/m_pass_phrase.
 */
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

extern unsigned char __smod_bss[];
extern u32 lyra_bss_addr(void);

/* GOT slot offsets from FW 2.00 libInfraNfc.so relocations (verified). */
#define CREATE_NDEF_GOT      0xE340u  /* R_ARM_JUMP_SLOT _ZN8InfraNfc16create_ndef_dataEv */
#define CREATE_NDEF_CODE_OFF 0x5194u  /* Thumb entry, word bytes f0 b5 */
#define GOT_M_SSID           0xE488u  /* GLOB_DAT m_ssid */
#define GOT_M_PASS           0xE418u  /* GLOB_DAT m_pass_phrase */
#define GOT_M_NDEF_DATA      0xE4A8u  /* GLOB_DAT m_ndef_data */
#define GOT_M_NDEF_ATTR      0xE4A4u  /* GLOB_DAT m_ndef_attribute_info */
#define GOT_M_NDEF_BLOCKS    0xE460u  /* GLOB_DAT m_ndef_blocks */
#define GOT_M_NDEF_READ      0xE454u  /* GLOB_DAT m_ndef_read */
#define GOT_M_NDEF_CREATED   0xE410u  /* GLOB_DAT m_ndef_data_created */

struct State {
    volatile u32 installed;
    u32 base;
    u32 saved_got_orig;
    u32 hook_calls;
    u32 rewrite_ok;
    u32 last_fail;
    u32 last_total;
    u32 last_ssid_len;
    u32 last_pass_len;
    int logfd_sd;
    int logfd_tmp;
};

#define BASS_SIZE 0x12000u
#define MAPBUF_OFF 0x2000u
#define MAPBUF_SIZE 0x10000u

#define ST_BASE ((struct State *)(uintptr_t)lyra_bss_addr())

void *memcpy(void *d, const void *s, size_t n)
{
    u8 *a = (u8 *)d; const u8 *b = (const u8 *)s;
    while (n--) *a++ = *b++;
    return d;
}
void *memset(void *d, int c, size_t n)
{
    u8 *a = (u8 *)d;
    while (n--) *a++ = (u8)c;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    u8 *a = (u8 *)d; const u8 *b = (const u8 *)s;
    if (a < b) { while (n--) *a++ = *b++; }
    else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
    const u8 *x = a, *y = b;
    while (n--) { if (*x != *y) return (int)*x - (int)*y; x++; y++; }
    return 0;
}
size_t strlen(const char *s)
{
    const char *p = s; while (*p) p++; return (size_t)(p - s);
}

/* Build standard single-record WSC NDEF message (raw NDEF, no Type 3 0x03 TLV).
 * Layout verified against HyperOS Nfc_st.apk NfcWifiProtectedSetup.parse:
 *   D2 17 <plen> "application/vnd.wfa.wsc"
 *     10 0E <cred_len_be>
 *       10 45 <ssid_len_be> <ssid>
 *       10 03 00 02 00 20          (WPA2-PSK -> KeyMgmt WPA_PSK)
 *       10 0F 00 02 00 08          (AES)
 *       10 27 <pass_len_be> <pass>
 * Returns total NDEF byte count (>0), or negative on invalid input/overflow. */
int build_wsc_ndef(u8 *out, int outcap, const u8 *ssid, int slen, const u8 *pass, int plen)
{
    static const char mime[24] = "application/vnd.wfa.wsc";
    int k, inner_start, cred_len;
    if (!out || outcap < 192) return -2;
    if (slen < 1 || slen > 32 || plen < 8 || plen > 63) return -1;
    out[0] = 0xD2; /* MB=1, ME=1, SR=1, TNF=2 */
    out[1] = 23;
    memcpy(out + 3, mime, 23);
    k = 26;
    out[k] = 0x10; out[k + 1] = 0x0E;
    inner_start = k + 4;
    k = inner_start;

    out[k] = 0x10; out[k + 1] = 0x45;
    out[k + 2] = (u8)((slen >> 8) & 0xff); out[k + 3] = (u8)(slen & 0xff);
    k += 4;
    memcpy(out + k, ssid, (size_t)slen); k += slen;

    out[k] = 0x10; out[k + 1] = 0x03;
    out[k + 2] = 0; out[k + 3] = 2; out[k + 4] = 0; out[k + 5] = 0x20;
    k += 6;

    out[k] = 0x10; out[k + 1] = 0x0F;
    out[k + 2] = 0; out[k + 3] = 2; out[k + 4] = 0; out[k + 5] = 0x08;
    k += 6;

    out[k] = 0x10; out[k + 1] = 0x27;
    out[k + 2] = (u8)((plen >> 8) & 0xff); out[k + 3] = (u8)(plen & 0xff);
    k += 4;
    memcpy(out + k, pass, (size_t)plen); k += plen;

    cred_len = k - inner_start;
    out[28] = (u8)((cred_len >> 8) & 0xff);
    out[29] = (u8)(cred_len & 0xff);
    out[2] = (u8)((k - 26) & 0xff);
    if (k > 192) return -3;
    return k;
}

/* Rewrite Type 3 attribute block + m_ndef_data + block counters in memory. */
int apply_wsc_to_tag(u8 *nd, u8 *attr, u16 *blocks, u8 *readmap, u8 *created,
                     const u8 *ssid, int slen, const u8 *pass, int plen)
{
    u8 tmp[256];
    int total, nb, nb12, i;
    u32 sum = 0;
    if (!nd || !attr || !blocks || !readmap || !created) return -10;
    total = build_wsc_ndef(tmp, 256, ssid, slen, pass, plen);
    if (total < 0) return total;
    nb = (total >> 4) + ((total & 15) ? 1 : 0);
    nb12 = nb < 12 ? nb : 12;

    memset(nd, 0, 256);
    memcpy(nd, tmp, (size_t)total);

    memset(attr, 0, 16);
    attr[0] = 0x10;
    attr[1] = (u8)nb12;
    attr[2] = (u8)nb12;
    attr[4] = (u8)nb;
    attr[13] = (u8)(total & 0xff);
    for (i = 0; i <= 13; i++) sum += attr[i];
    attr[14] = (u8)((sum >> 8) & 0xff);
    attr[15] = (u8)(sum & 0xff);

    *blocks = (u16)nb;
    for (i = 0; i < 17; i++) readmap[i] = 0;
    *created = 1;
    return total;
}

#ifndef HOST_TEST

typedef void (*orig_create_fn)(void *);

static long sys3(long n, long a, long b, long c)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    __asm__ volatile("mov r7, %1\n\tsvc 0"
                     : "+r"(r0) : "r"(n), "r"(r1), "r"(r2)
                     : "memory", "cc", "r7");
    return r0;
}
static void log_write_fd(int fd, const char *b, int n)
{
    int off = 0;
    if (fd < 0) return;
    while (off < n) {
        long r = sys3(4, fd, (long)(b + off), n - off);
        if (r <= 0) break;
        off += (int)r;
    }
}
static void log_both(const char *b, int n)
{
    struct State *s = ST_BASE;
    log_write_fd(s->logfd_sd, b, n);
    log_write_fd(s->logfd_tmp, b, n);
}
static void log_str(const char *s)
{
    log_both(s, (int)strlen(s));
}
static void log_num(const char *label, u32 v)
{
    char b[96]; int i = 0;
    while (label[i] && i < 60) { b[i] = label[i]; i++; }
    b[i++] = '=';
    if (!v) b[i++] = '0';
    else {
        char t[16]; int n = 0;
        while (v) { t[n++] = (char)('0' + (int)(v % 10)); v /= 10; }
        while (n) b[i++] = t[--n];
    }
    b[i++] = '\n';
    log_both(b, i);
}
static void log_hex_line(const char *label, const u8 *d, int n)
{
    static const char hx[] = "0123456789abcdef";
    char b[440]; int i = 0, j;
    while (*label && i < 40) b[i++] = *label++;
    b[i++] = ':';
    for (j = 0; j < n && i < 430; j++) {
        b[i++] = hx[(d[j] >> 4) & 15];
        b[i++] = hx[d[j] & 15];
    }
    b[i++] = '\n';
    log_both(b, i);
}
static void flush_logs(void)
{
    struct State *s = ST_BASE;
    if (s->logfd_sd >= 0) sys3(118, s->logfd_sd, 0, 0); /* fsync */
    if (s->logfd_tmp >= 0) sys3(118, s->logfd_tmp, 0, 0);
}
static int open_path_rw(const char *p)
{
    return (int)sys3(5, (long)p, 0x441, 0666);
}
static int open_path_ro(const char *p)
{
    return (int)sys3(5, (long)p, 0, 0);
}
static void open_logs(void)
{
    struct State *s = ST_BASE;
    int fd = open_path_rw("/mnt/mmca1/nfc_direct.log");
    if (fd < 0) fd = open_path_rw("/media/mmca1/nfc_direct.log");
    if (fd < 0) fd = open_path_rw("/mnt/sd/nfc_direct.log");
    if (fd < 0) fd = open_path_rw("/mnt/sdcard1/nfc_direct.log");
    if (fd < 0) fd = open_path_rw("/mnt/mmc/nfc_direct.log");
    if (fd < 0) fd = open_path_rw("/media/sd/nfc_direct.log");
    s->logfd_sd = fd;
    s->logfd_tmp = open_path_rw("/tmp/nfc_direct.log");
}

static int hx(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int line_has(const char *h, long n, const char *needle)
{
    long i, m = (long)strlen(needle);
    for (i = 0; i + m <= n; i++) {
        if (h[i] == '\n' || h[i] == '\0') break;
        if (memcmp(h + i, needle, m) == 0) return 1;
    }
    return 0;
}
static u32 parse_hex_u32(const char **pp)
{
    const char *p = *pp; u32 v = 0; int d;
    while ((d = hx(*p)) >= 0) { v = (v << 4) | (u32)d; p++; }
    *pp = p;
    return v;
}
static u32 find_lib_base_named(const char *needle)
{
    char *mb = (char *)(uintptr_t)(lyra_bss_addr() + MAPBUF_OFF);
    int fd = open_path_ro("/proc/self/maps");
    long total = 0;
    if (fd < 0) return 0;
    while (total < (long)MAPBUF_SIZE - 1) {
        long n = sys3(3, fd, (long)(mb + total), (long)MAPBUF_SIZE - 1 - total);
        if (n <= 0) break;
        total += n;
    }
    sys3(6, fd, 0, 0);
    mb[total] = 0;
    for (long i = 0; i < total; i++) {
        if (i != 0 && mb[i - 1] != '\n') continue;
        if (!line_has(mb + i, total - i, needle)) continue;
        const char *p = mb + i;
        u32 start = parse_hex_u32(&p);
        while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
        while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
        u32 off = parse_hex_u32(&p);
        u32 base = start - off;
        if (base < 0x1000u || (base & 0xFFFu)) continue;
        if (*(volatile u32 *)(uintptr_t)base != 0x464C457Fu) continue;
        return base;
    }
    return 0;
}

/* PC-relative Thumb pointer to hook_create_ndef without absolute literals. */
static u32 hook_ptr_thumb(void)
{
    u32 v;
    __asm__ volatile("adr %0, hook_create_ndef" : "=r"(v));
    return v | 1u;
}

__attribute__((visibility("hidden"), used, noinline))
void hook_create_ndef(void *self)
{
    struct State *s = ST_BASE;
    u32 base = s->base;
    u8 *nd, *attr, *readmap, *created;
    u16 *blocks;
    const u8 *ssid, *pass;
    int slen, plen, total;

    if (!base) return;
    /* Call real create_ndef_data directly by code VA (avoids PLT lazy binding). */
    ((orig_create_fn)(uintptr_t)(base + CREATE_NDEF_CODE_OFF + 1u))(self);

    s->hook_calls++;
    nd      = *(u8 **)(base + GOT_M_NDEF_DATA);
    attr    = *(u8 **)(base + GOT_M_NDEF_ATTR);
    blocks  = *(u16 **)(base + GOT_M_NDEF_BLOCKS);
    readmap = *(u8 **)(base + GOT_M_NDEF_READ);
    created = *(u8 **)(base + GOT_M_NDEF_CREATED);
    ssid    = *(const u8 **)(base + GOT_M_SSID);
    pass    = *(const u8 **)(base + GOT_M_PASS);
    if (!nd || !attr || !blocks || !readmap || !created || !ssid || !pass) {
        s->last_fail = 100;
        return;
    }
    slen = 0; while (slen < 33 && ssid[slen]) slen++;
    plen = 0; while (plen < 65 && pass[plen]) plen++;

    total = apply_wsc_to_tag(nd, attr, blocks, readmap, created,
                             ssid, slen, pass, plen);
    if (total < 0) {
        s->last_fail = (u32)(-total);
        log_num("rewrite FAIL code", s->last_fail);
        flush_logs();
        return;
    }
    s->last_fail = 0;
    s->rewrite_ok++;
    s->last_total = (u32)total;
    s->last_ssid_len = (u32)slen;
    s->last_pass_len = (u32)plen;
    log_num("hook_calls", s->hook_calls);
    log_num("rewrite_ok", s->rewrite_ok);
    log_num("ndef_total", (u32)total);
    log_num("ssid_len", (u32)slen);
    log_num("pass_len", (u32)plen);
    log_hex_line("NDEF_HEX", nd, total);
    flush_logs();
}

__attribute__((visibility("hidden")))
void a7c_nfc_direct_on(int on)
{
    struct State *s = ST_BASE;
    u32 base, got_orig, hp;
    const u8 *ssid;
    int slen = 0;
    (void)on;
    if (s->installed) return;
    open_logs();
    log_str("A7C NFC WiFi Direct on\n");
    base = find_lib_base_named("libInfraNfc.so");
    if (!base) {
        log_str("libInfraNfc.so not found in self maps\n");
        flush_logs();
        return;
    }
    s->base = base;
    log_num("nfc_base", base);
    if (*(volatile u16 *)(base + CREATE_NDEF_CODE_OFF) != 0xb5f0u) {
        log_num("prologue mismatch word", *(volatile u16 *)(base + CREATE_NDEF_CODE_OFF));
        flush_logs();
        return;
    }
    got_orig = *(volatile u32 *)(base + CREATE_NDEF_GOT);
    s->saved_got_orig = got_orig;
    log_num("got_orig_val", got_orig);
    hp = hook_ptr_thumb();
    log_num("hook_ptr", hp);
    *(volatile u32 *)(base + CREATE_NDEF_GOT) = hp;
    log_num("got_now_val", *(volatile u32 *)(base + CREATE_NDEF_GOT));

    ssid = *(const u8 **)(base + GOT_M_SSID);
    if (ssid) { while (slen < 33 && ssid[slen]) slen++; }
    log_num("pre_ssid_len", (u32)slen);
    log_str("installed ok\n");
    flush_logs();
    s->installed = 1;
}

__attribute__((visibility("hidden")))
void a7c_nfc_direct_off(int off)
{
    struct State *s = ST_BASE;
    (void)off;
    if (!s->installed) return;
    *(volatile u32 *)(s->base + CREATE_NDEF_GOT) = s->saved_got_orig;
    log_num("off restore got", *(volatile u32 *)(s->base + CREATE_NDEF_GOT));
    log_str("unhooked\n");
    flush_logs();
    s->installed = 0;
}

#endif
