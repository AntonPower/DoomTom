/* Kleine C-Bibliothek: Systemaufrufe, Speicher, Text, Dateien, Division (der ARM920T hat keine). */
#include "sys.h"
#define STR2(x) #x
#define STR(x) STR2(x)
#define SYS(name, nr) __asm__(".text\n.align 2\n.globl " #name "\n.type " #name ",%function\n" #name ":\n\tswi #" STR(0x900000 + nr) "\n\tbx lr\n");
SYS(sys_exit, 1) SYS(sys_fork, 2) SYS(sys_read, 3) SYS(sys_write, 4) SYS(sys_open, 5) SYS(sys_close, 6)
SYS(sys_unlink, 10) SYS(sys_lseek, 19) SYS(sys_alarm, 27) SYS(sys_nice, 34) SYS(sys_kill, 37) SYS(sys_rename, 38) SYS(sys_mkdir, 39)
SYS(sys_ioctl, 54) SYS(sys_getppid, 64) SYS(sys_gettimeofday, 78) SYS(sys_readlink, 85) SYS(sys_wait4, 114) SYS(sys_fsync, 118)
SYS(sys_getdents, 141) SYS(sys_nanosleep, 162)
__attribute__((naked, noinline)) void *sys_mmap2(int addr, int len, int prot, int flags, int fd, int pgoff)
{ __asm__ volatile("push {r4, r5, lr}\n\tldr r4, [sp, #12]\n\tldr r5, [sp, #16]\n\tswi #" STR(0x900000 + 192) "\n\tpop {r4, r5, lr}\n\tbx lr"); }

__attribute__((naked, noinline)) int sys_llseek(int fd, int hi, unsigned lo, long long *pos, int how)
{ __asm__ volatile("push {r4, lr}\n\tldr r4, [sp, #8]\n\tswi #" STR(0x900000 + 140) "\n\tpop {r4, lr}\n\tbx lr"); }

int errno;
void msleep(int ms) { int ts[2]; ts[0] = 0; ts[1] = ms * 1000000; sys_nanosleep(ts, 0); }
unsigned now_ms(void) { unsigned tv[2]; sys_gettimeofday(tv, 0); return tv[0] * 1000u + tv[1] / 1000u; }

/* ---- Division: r0 / r1 -> r0, Rest r1 ---- */
__asm__(".text\n.align 2\n.globl __aeabi_uidivmod\n.globl __aeabi_uidiv\n"
	/* __aeabi_uidiv verdirbt den Rest, deshalb hier n - q * d */
	"__aeabi_uidivmod:\n\tpush {r0, r1, lr}\n\tbl __aeabi_uidiv\n\tpop {r2, r3, lr}\n\tmul r1, r3, r0\n\tsub r1, r2, r1\n\tbx lr\n"
	"__aeabi_uidiv:\n"
	"\tcmp r0, r1\n\tmovlo r0, #0\n\tbxlo lr\n"
	"\tcmp r1, #0\n\tmoveq r0, #0\n\tbxeq lr\n"
	"\tmov r3, #1\n"
	"1:\tcmp r1, #0x10000000\n\tcmplo r1, r0\n\tlsllo r1, r1, #4\n\tlsllo r3, r3, #4\n\tblo 1b\n"
	"2:\tcmp r1, #0x80000000\n\tcmplo r1, r0\n\tlsllo r1, r1, #1\n\tlsllo r3, r3, #1\n\tblo 2b\n"
	"\tmov r2, #0\n"
	"3:\tcmp r0, r1\n\tsubhs r0, r0, r1\n\torrhs r2, r2, r3\n"
	"\tcmp r0, r1, lsr #1\n\tsubhs r0, r0, r1, lsr #1\n\torrhs r2, r2, r3, lsr #1\n"
	"\tcmp r0, r1, lsr #2\n\tsubhs r0, r0, r1, lsr #2\n\torrhs r2, r2, r3, lsr #2\n"
	"\tcmp r0, r1, lsr #3\n\tsubhs r0, r0, r1, lsr #3\n\torrhs r2, r2, r3, lsr #3\n"
	"\tcmp r0, #0\n\tlsrsne r3, r3, #4\n\tlsrne r1, r1, #4\n\tbne 3b\n"
	"\tmov r0, r2\n\tbx lr\n"
	".globl __aeabi_idivmod\n.globl __aeabi_idiv\n__aeabi_idivmod:\n__aeabi_idiv:\n"
	"\tpush {r4, lr}\n\tmov r4, r0, asr #31\n\teor r4, r4, r1, lsr #31\n"     /* Bit 0: Ergebnis negativ; Bit 1: Rest negativ */
	"\tcmp r0, #0\n\trsblt r0, r0, #0\n\tcmp r1, #0\n\trsblt r1, r1, #0\n\tbl __aeabi_uidivmod\n"
	"\ttst r4, #2\n\trsbne r1, r1, #0\n"
	"\ttst r4, #1\n\trsbne r0, r0, #0\n\tpop {r4, lr}\n\tbx lr\n");

/* a * 65536 / b, zur Null gerundet wie im Original; Aufrufer ab m_fixed.h */
int FixedDiv(int a, int b)
{
	unsigned n = a < 0 ? -(unsigned)a : (unsigned)a, d = b < 0 ? -(unsigned)b : (unsigned)b, q, r;
	if (((int)n >> 14) >= (int)d) return (a ^ b) < 0 ? INT_MIN : INT_MAX;
	q = n / d; r = n - q * d;
#define S r <<= 1; q <<= 1; if (r >= d) { r -= d; q |= 1; }
#define S4 S S S S
	S4 S4 S4 S4
	return (a ^ b) < 0 ? -(int)q : (int)q;
}

/* ---- Speicher ---- */
__asm__(".text\n.align 2\n.globl memcpy\n.globl __aeabi_memcpy\n.globl __aeabi_memcpy4\n.globl __aeabi_memcpy8\n"
	"memcpy:\n__aeabi_memcpy:\n__aeabi_memcpy4:\n__aeabi_memcpy8:\n"
	"\tmov r12, r0\n\teor r3, r0, r1\n\ttst r3, #3\n\tbne 9f\n"
	"1:\ttst r12, #3\n\tbeq 2f\n\tsubs r2, r2, #1\n\tbxlo lr\n\tldrb r3, [r1], #1\n\tstrb r3, [r12], #1\n\tb 1b\n"
	"2:\tsubs r2, r2, #32\n\tblo 4f\n\tpush {r4-r10}\n"
	"3:\tldmia r1!, {r3-r10}\n\tstmia r12!, {r3-r10}\n\tsubs r2, r2, #32\n\tbhs 3b\n\tpop {r4-r10}\n"
	"4:\tadd r2, r2, #32\n"
	"5:\tsubs r2, r2, #4\n\tldrhs r3, [r1], #4\n\tstrhs r3, [r12], #4\n\tbhs 5b\n\tadd r2, r2, #4\n"
	"9:\tsubs r2, r2, #1\n\tldrbhs r3, [r1], #1\n\tstrbhs r3, [r12], #1\n\tbhs 9b\n\tbx lr\n"
	".globl __aeabi_memclr\n.globl __aeabi_memclr4\n.globl __aeabi_memclr8\n.globl __aeabi_memset\n.globl __aeabi_memset4\n.globl __aeabi_memset8\n.globl memset\n"
	"__aeabi_memclr:\n__aeabi_memclr4:\n__aeabi_memclr8:\n\tmov r2, r1\n\tmov r1, #0\n\tb memset\n"
	"__aeabi_memset:\n__aeabi_memset4:\n__aeabi_memset8:\n\tmov r3, r1\n\tmov r1, r2\n\tmov r2, r3\n"
	"memset:\n\tmov r12, r0\n\tand r1, r1, #255\n"
	"1:\ttst r12, #3\n\tbeq 2f\n\tsubs r2, r2, #1\n\tbxlo lr\n\tstrb r1, [r12], #1\n\tb 1b\n"
	"2:\torr r1, r1, r1, lsl #8\n\torr r1, r1, r1, lsl #16\n\tmov r3, r1\n"
	"3:\tsubs r2, r2, #16\n\tstmiahs r12!, {r1, r3}\n\tstmiahs r12!, {r1, r3}\n\tbhs 3b\n\tadd r2, r2, #16\n"
	"4:\tsubs r2, r2, #1\n\tstrbhs r1, [r12], #1\n\tbhs 4b\n\tbx lr\n");
void *memmove(void *d, const void *s, size_t n)
{
	char *p = d; const char *q = s;
	if (p <= q || p >= q + n) return memcpy(d, s, n);      /* memcpy laeuft aufwaerts */
	while (n--) { p[n] = q[n]; __asm__ volatile("" : : : "memory"); }
	return d;
}
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
int memcmp(const void *a, const void *b, size_t n) { const unsigned char *p = a, *q = b; for (; n--; p++, q++) if (*p != *q) return *p - *q; return 0; }

/* Halde: feste Groesse, nur beruehrte Seiten kosten echten Speicher. Bloecke: Groesse (Bit 0 = belegt), dann Daten. */
#define HEAP (9 << 20)
static union { unsigned w[HEAP / 4]; long long a; } heap;
static unsigned top = 1;                                     /* in Worten; Daten auf 8 Byte ausgerichtet */
void *malloc(size_t n)
{
	unsigned w = (((unsigned)n + 4 + 7) & ~7u) / 4, i;
	if (n > HEAP) return 0;
	for (i = 1; i < top; i += heap.w[i] >> 1) if (!(heap.w[i] & 1) && heap.w[i] >> 1 >= w) { heap.w[i] |= 1; return heap.w + i + 1; }
	if (top + w >= HEAP / 4) { errno = 12; return 0; }
	i = top; top += w; heap.w[i] = w << 1 | 1;
	return heap.w + i + 1;
}
void free(void *p) { unsigned i; if (!p) return; i = (unsigned)((unsigned *)p - heap.w) - 1; heap.w[i] &= ~1u; if (i + (heap.w[i] >> 1) == top) top = i; }
void *calloc(size_t a, size_t b) { void *p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void *realloc(void *p, size_t n)
{
	void *q = malloc(n); unsigned o;
	if (!p || !q) return q;
	o = ((((unsigned *)p)[-1] >> 1) - 1) * 4;
	memcpy(q, p, o < n ? o : n); free(p);
	return q;
}

/* ---- Text ---- */
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return (size_t)(p - s); }
char *strcpy(char *d, const char *s) { char *p = d; while ((*p++ = *s++)) ; return d; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) break; } return 0; }
int strcmp(const char *a, const char *b) { return strncmp(a, b, ~0u); }
int strncasecmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b); if (x != y) return x - y; if (!x) break; } return 0; }
int strcasecmp(const char *a, const char *b) { return strncasecmp(a, b, ~0u); }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
char *strstr(const char *s, const char *t) { size_t n = strlen(t); for (; ; s++) { if (!strncmp(s, t, n)) return (char *)s; if (!*s) return 0; } }
char *strdup(const char *s) { char *p = malloc(strlen(s) + 1); return p ? strcpy(p, s) : 0; }
int abs(int a) { return a < 0 ? -a : a; }
int atoi(const char *s) { int n = 0, neg; while (isspace(*s)) s++; neg = *s == '-'; if (*s == '-' || *s == '+') s++; while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0'; return neg ? -n : n; }
char *getenv(const char *n) { return 0; }
int system(const char *c) { return -1; }
int sscanf(const char *s, const char *f, ...) { return 0; }      /* nur fuer den Schalter -setmem gebraucht */

int vsnprintf(char *o, size_t max, const char *f, va_list ap)
{
	size_t n = 0;
#define PUT(c) do { char c_ = (char)(c); if (n + 1 < max) o[n] = c_; n++; } while (0)
	for (; *f; f++) {
		char t[16], *s = t, sign = 0; int left = 0, zero = 0, w = 0, prec = -1, l, z = 0;
		if (*f != '%') { PUT(*f); continue; }
		for (f++; *f == '-' || *f == '0' || *f == '+' || *f == ' '; f++) { if (*f == '-') left = 1; if (*f == '0') zero = 1; }
		if (*f == '*') { w = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
		if (*f == '.') { prec = 0; f++; if (*f == '*') { prec = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') prec = prec * 10 + *f++ - '0'; }
		while (*f == 'l' || *f == 'h' || *f == 'z') f++;
		if (!*f) break;
		if (*f == 'c') { t[0] = (char)va_arg(ap, int); l = 1; }
		else if (*f == 's') { s = va_arg(ap, char *); if (!s) s = "(null)"; for (l = 0; (prec < 0 || l < prec) && s[l]; l++) { } }
		else if (*f == 'd' || *f == 'i' || *f == 'u' || *f == 'x' || *f == 'X' || *f == 'p' || *f == 'o') {
			unsigned v = va_arg(ap, unsigned), b = *f == 'x' || *f == 'X' || *f == 'p' ? 16 : *f == 'o' ? 8 : 10;
			if ((*f == 'd' || *f == 'i') && (int)v < 0) { sign = '-'; v = -v; }
			s = t + sizeof t; l = 0;
			do { *--s = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % b]; l++; v /= b; } while (v);
			if (prec > l) z = prec - l; else if (prec < 0 && zero && !left && w > l + !!sign) z = w - l - !!sign;
		} else { t[0] = *f; l = 1; }
		w -= l + z + !!sign;
		if (!left) while (w-- > 0) PUT(' ');
		if (sign) PUT(sign);
		while (z-- > 0) PUT('0');
		while (l--) PUT(*s++);
		if (left) while (w-- > 0) PUT(' ');
	}
	if (max) o[n < max ? n : max - 1] = 0;
	return (int)n;
}
int snprintf(char *o, size_t max, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(o, max, f, a); va_end(a); return r; }

/* ---- Dateien ---- */
struct mini_file { int fd, wr, pos, len; unsigned char buf[2048]; };
static struct mini_file out_ = { 1 };
FILE *stdout = &out_, *stderr = &out_;                        /* beide landen in doom.log */
static char logb[6000]; static int logn, logged;
void log_flush(void)
{
	int f;
	if (!logn || (f = sys_open(BASE "doom.log", O_WRONLY | O_CREAT | (logged ? O_APPEND : O_TRUNC), 0666)) < 0) return;
	sys_write(f, logb, logn); sys_fsync(f); sys_close(f); logged = 1; logn = 0;
}
static void logw(const char *s, int n) { while (n--) { if (logn < (int)sizeof logb) logb[logn++] = *s; s++; } }
int vfprintf(FILE *f, const char *fmt, va_list a)
{
	char t[600]; int n = vsnprintf(t, sizeof t, fmt, a);
	if (n > (int)sizeof t - 1) n = sizeof t - 1;
	if (f->fd == 1) logw(t, n); else fwrite(t, 1, (size_t)n, f);
	return n;
}
int fprintf(FILE *f, const char *fmt, ...) { va_list a; int r; va_start(a, fmt); r = vfprintf(f, fmt, a); va_end(a); return r; }
int printf(const char *fmt, ...) { va_list a; int r; va_start(a, fmt); r = vfprintf(stdout, fmt, a); va_end(a); return r; }
int puts(const char *s) { return printf("%s\n", s); }
int putchar(int c) { return printf("%c", c); }
FILE *fopen(const char *name, const char *mode)
{
	int fd = sys_open(name, mode[0] == 'r' ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC, 0666); FILE *f;
	if (fd < 0) { errno = -fd; return 0; }
	if (!(f = malloc(sizeof *f))) { sys_close(fd); return 0; }
	f->fd = fd; f->wr = mode[0] != 'r'; f->pos = f->len = 0;
	return f;
}
static int wflush(FILE *f)
{
	int o = 0, r;
	while (o < f->pos) { r = sys_write(f->fd, f->buf + o, f->pos - o); if (r <= 0) { f->pos = 0; return -1; } o += r; }
	f->pos = 0; return 0;
}
int fflush(FILE *f) { return f->fd != 1 && f->wr ? wflush(f) : 0; }
int fclose(FILE *f) { int r = f->wr ? wflush(f) : 0; if (f->wr) sys_fsync(f->fd); sys_close(f->fd); free(f); return r; }
size_t fread(void *d, size_t a, size_t b, FILE *f)
{
	size_t n = a * b, o = 0; int r;
	while (o < n) {
		if (f->pos == f->len) { f->pos = 0; f->len = 0; r = sys_read(f->fd, f->buf, sizeof f->buf); if (r <= 0) break; f->len = r; }
		r = f->len - f->pos; if ((size_t)r > n - o) r = (int)(n - o);
		memcpy((char *)d + o, f->buf + f->pos, (size_t)r); f->pos += r; o += (size_t)r;
	}
	return a ? o / a : 0;
}
size_t fwrite(const void *s, size_t a, size_t b, FILE *f)
{
	size_t n = a * b, o = 0;
	while (o < n) {
		size_t r = sizeof f->buf - (size_t)f->pos; if (r > n - o) r = n - o;
		memcpy(f->buf + f->pos, (const char *)s + o, r); f->pos += (int)r; o += r;
		if (f->pos == sizeof f->buf && wflush(f)) return 0;
	}
	return b;
}
long ftell(FILE *f) { return sys_lseek(f->fd, 0, 1) + (f->wr ? f->pos : f->pos - f->len); }
int fseek(FILE *f, long o, int how)
{
	if (f->wr) wflush(f); else { if (how == SEEK_CUR) o += f->pos - f->len; f->pos = f->len = 0; }
	return sys_lseek(f->fd, (int)o, how) < 0 ? -1 : 0;
}
int remove(const char *n) { return sys_unlink(n) < 0 ? -1 : 0; }
int rename(const char *a, const char *b) { return sys_rename(a, b) < 0 ? -1 : 0; }
int mkdir(const char *n, int m) { return sys_mkdir(n, m) < 0 ? -1 : 0; }
