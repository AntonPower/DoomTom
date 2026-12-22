/* Fuehrt build/doom auf dem Mac aus: kleiner ARMv4T-Interpreter (nur ARM-Befehle) mit nachgebildeten Geraeten.
 * Aufruf: armtest doom szenario ausgabeordner datenordner(statt /mnt/sdcard/doom) [MIPS]
 * Szenariozeilen: "<ms> key code" | "<ms> hold code dauer_ms" (gedrueckt halten; Treiber wie im Kernel nachgebildet)
 *                 "<ms> touch p x y" | "<ms> shot name" | "0 watchdog" | "0 tonlos" | "0 quer" | "<ms> ende" | "<ms> absturz" | "0 ohnefb" | "0 langsam" (kein /dev/kmem) | "0 funk ms"
 * Die Zeit ist nachgestellt: MIPS Befehle je Mikrosekunde (Vorgabe 100) plus Schlafzeiten. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/mman.h>
typedef uint32_t u;
#include "../src/treiber.h"
#define MEM 0x4000000u
#define FBA 0x3000000u
#define SHA 0x3100000u
static uint8_t *m; static u r[16]; static int N,Z,C,V;
static uint64_t clk = 5000000, steps, last; static int mips = 100, t0ms = 5000, watchdog, dirpos, nev, alarm_at, nosnd, ende, absturz, norem;
static const char *outdir, *data; static int FW = 240, FH = 320, child, role;      /* role: 0 Eltern, 1 Spiel, 2 Ton */
static struct { int t; char k; int a, b, c; char n[40]; int used; } ev[4096];
static volatile struct { volatile uint64_t g, s; volatile int snd; } *sync_;
static uint64_t wpos, pstart; static int playing, resets, under; static FILE *ton;
/* Fernbedienung und Treiber: solange gedrueckt, alle funk ms eine Funkmeldung mit gleicher Drucknummer */
static struct { int t, code, dauer; } pr[512]; static int npr, pi_, pk, funk = 40, langsam; static u kpress, knext, qkey[256]; static int qr, qw; static uint64_t kpos;
static int now(void) { return (int)(clk / 1000) - t0ms; }
static void die(const char *s, u v) { fprintf(stderr, "FEHLER %s %08x pc=%08x lr=%08x nach %d ms\n", s, v, r[15] - 8, r[14], now()); fflush(stdout); exit(3); }
static u ck(u a, u n) { if (a < 0x8000 || a >= MEM - n) die("Speicher", a); if (a & (n - 1)) die("Ausrichtung", a); return a; }
static u rw(u a) { u v; ck(a, 4); memcpy(&v, m + a, 4); return v; }
static void ww(u a, u v) { ck(a, 4); if (a < 0x8010) die("Code", a); memcpy(m + a, &v, 4); }
static void shot(const char *n)
{
	char p[300]; int x, y; uint8_t h[54] = {'B','M'}; FILE *f;
	snprintf(p, sizeof p, "%s/%s.bmp", outdir, n); f = fopen(p, "wb");
	*(u *)(h + 2) = 54 + 320 * 240 * 3; *(u *)(h + 10) = 54; *(u *)(h + 14) = 40; *(u *)(h + 18) = 320; *(u *)(h + 22) = 240;
	h[26] = 1; h[28] = 24; fwrite(h, 1, 54, f);
	for (y = 239; y >= 0; y--) for (x = 0; x < 320; x++) {
		uint16_t c; memcpy(&c, FH > FW ? m + FBA + x * FW * 2 + (FW - 1 - y) * 2 : m + FBA + y * FW * 2 + x * 2, 2);
		fputc((c & 31) * 255 / 31, f); fputc((c >> 5 & 63) * 255 / 63, f); fputc((c >> 11) * 255 / 31, f);
	}
	fclose(f); printf("%6d ms  Bild %s\n", now(), n);
}
static void radio(void)
{
	while (role == 1 && pi_ < npr) {
		int t = pr[pi_].t + pk * funk; u j = 1000 + (u)((t + 100000) / 5);
		if (pk && pk * funk > pr[pi_].dauer) { pi_++; pk = 0; continue; }
		if (t > now()) return;
		if (kpress != (u)pi_ + 1) { kpress = (u)pi_ + 1; qkey[qw++ & 255] = (u)pr[pi_].code; knext = pr[pi_].code >= 3 && pr[pi_].code <= 9 ? j + 160 : 0; }
		else if (knext && j >= knext) { qkey[qw++ & 255] = (u)pr[pi_].code; knext = j + 25; }
		pk++;
	}
}
static void timers(void)
{
	int i; radio();
	if (role == 1) for (i = 0; i < nev; i++) if (ev[i].k == 's' && !ev[i].used && ev[i].t <= now()) { ev[i].used = 1; shot(ev[i].n); }
	if (role == 1 && absturz && now() >= absturz) { fflush(stdout); signal(SIGSEGV, SIG_DFL); raise(SIGSEGV); }
	if (role == 1 && ende && now() > ende) { printf("%6d ms  Szenario zu Ende\n", now()); fflush(stdout); if (child) kill(child, 9); _exit(0); }
	if (alarm_at && now() >= alarm_at) { printf("%6d ms  SIGALRM\n", now()); fflush(stdout); signal(SIGALRM, SIG_DFL); raise(SIGALRM); }
	if (role == 1) { if (getppid() == 1) { if (child) kill(child, 9); exit(4); }
		sync_->g = clk; while (sync_->snd && sync_->s + 40000 < clk) { if (waitpid(child, 0, WNOHANG) == child) { sync_->snd = 0; child = 0; } usleep(20); } }
	if (role == 2) { sync_->s = clk; while (sync_->g < clk) { if (getppid() == 1) exit(0); usleep(20); } }
}
static int dent(uint8_t *p, const char *n) { int l = (10 + (int)strlen(n) + 1 + 3) & ~3; *(uint16_t *)(p + 8) = (uint16_t)l; strcpy((char *)p + 10, n); return l; }
static const char *map(u a, char *p) { const char *s = (char *)m + ck(a, 1); if (strncmp(s, "/mnt/sdcard/doom/", 17)) return 0; snprintf(p, 400, "%s/%s", data, s + 17); return p; }
static u ERR(int x) { return x < 0 ? (u)-errno : (u)x; }
static uint64_t played(void) { return playing ? (clk - pstart) * 64 / 1000 & ~3ull : 0; }
static u sys(int nr)
{
	char *s, p1[400], p2[400]; int i; u a = r[0], b = r[1], c = r[2];
	clk += (steps - last) / (u)mips; last = steps; timers();
	switch (nr) {
	case 1: printf("%6d ms  exit %d (Rolle %d), %llu Mio. Befehle\n", now(), (int)a, role, (unsigned long long)steps / 1000000); fflush(stdout); _exit((int)a);
	case 2: { int p; fflush(stdout); if (role == 1) { sync_->g = sync_->s = clk; sync_->snd = 1; } p = fork(); if (p > 0) child = p; else { child = 0; alarm_at = 0; role++; } return (u)p; }
	case 114: { int st = 0; if (role == 1) sync_->snd = 0; if (!child) return (u)-10; while (waitpid((int)a, &st, 0) < 0 && errno == EINTR) ; printf("         Kind beendet, Status %x\n", st); if (b) ww(b, (u)st); return a; }
	case 27: alarm_at = a ? now() + (int)a * 1000 : 0; return 0;
	case 34: return 0;
	case 64: return (u)getppid();
	case 37: if ((int)a == child) { sync_->snd = 0; return ERR(kill(child, (int)b)); } printf("%6d ms  kill pid=%d sig=%d\n", now(), (int)a, (int)b); return 0;
	case 6: if (a >= 100) return ERR(close((int)a - 100)); return 0;
	case 10: if (!map(a, p1)) die("unlink", a); return ERR(unlink(p1));
	case 38: if (!map(a, p1) || !map(b, p2)) die("rename", a); return ERR(rename(p1, p2));
	case 140: if (a != 14 || b || r[4]) die("llseek", a); kpos = c; ww(r[3], c); ww(r[3] + 4, 0); return 0;
	case 19: if (a < 100) die("lseek", a); return ERR((int)lseek((int)a - 100, (int)b, (int)c));
	case 5: s = (char *)m + ck(a, 1);
		if (map(a, p1)) { i = open(p1, (int)(b & 3) | (b & 0100 ? O_CREAT : 0) | (b & 01000 ? O_TRUNC : 0) | (b & 02000 ? O_APPEND : 0), 0644); return i < 0 ? (u)-errno : (u)i + 100; }
		if (!strcmp(s, "/proc")) { dirpos = 0; return 10; }
		if (!strcmp(s, "/dev/fb")) return 11;
		if (!strcmp(s, "/dev/ts")) return 12;
		if (!strcmp(s, "/dev/remote") && !norem) return 13;
		if (!strcmp(s, "/dev/kmem") && !langsam) return 14;
		if (!strcmp(s, "/proc/1/stat")) return 21;
		if (!strcmp(s, "/proc/77/stat") || !strcmp(s, "/proc/78/stat")) return 22;
		if (!strcmp(s, "/dev/dsp") && !nosnd) { snprintf(p1, sizeof p1, "%s/ton.raw", outdir); ton = fopen(p1, "wb"); return 40; }
		return (u)-2;
	case 118: return 0;
	case 85: s = (char *)m + a; if (watchdog && !strcmp(s, "/proc/77/fd/9")) { memcpy(m + b, "/dev/watchdog", 13); return 13; } return (u)-2;
	case 141: if (dirpos++) return 0; { uint8_t *p = m + b; i = dent(p, "."); i += dent(p + i, "1"); i += dent(p + i, "77"); i += dent(p + i, "78"); i += dent(p + i, "bus"); return (u)i; }
	case 3: ck(b, 1); ck(b + c, 1);
		if (a >= 100) return ERR((int)read((int)a - 100, m + b, c));
		if (a == 21) { memcpy(m + b, "1 (rc) S 0", 10); return 10; }
		if (a == 22) { memcpy(m + b, "77 (ttn) S 1", 12); return 12; }
		if (a == 14) { int i; for (i = 0; i < (int)c; i += 4) { u q = (u)kpos + (u)i, v = 0; if (q >= RT_CODE && q < RT_CODE + 56) v = rt_code[(q - RT_CODE) / 4]; else if (q == RT_LITS) v = RT_PRESS; else if (q == RT_LITS + 20) v = RT_NEXT; else if (q == RT_PRESS) v = kpress; else if (q < RT_LITS || q > RT_LITS + 20) die("kmem", q); ww(b + (u)i, v); } return c; }
		if (a == 13) { uint8_t k[8] = { 0x34, 0x12, 0, 0, 80, 0, 0, 0 }; if (qr == qw) return (u)-11; k[5] = (uint8_t)qkey[qr++ & 255]; memcpy(m + ck(b, 4), k, 8); return 8; }
		if (a == 12) for (i = 0; i < nev; i++) if (!ev[i].used && ev[i].k == 't' && ev[i].t <= now()) {
			int16_t t[4] = { (int16_t)ev[i].a, (int16_t)ev[i].b, (int16_t)ev[i].c, 0 }; uint8_t k[8] = { 0x34, 0x12, 0, 0, 80, (uint8_t)ev[i].a, 0, 0 };
			ev[i].used = 1; memcpy(m + ck(b, 4), a == 12 ? (void *)t : (void *)k, 8); return 8; }
		return (u)-11;
	case 4: ck(b, 1); ck(b + c, 1);
		if (a == 14) { if ((u)kpos != RT_NEXT || c != 4) die("kmem schreiben", (u)kpos); knext = rw(b); return 4; }
		if (a >= 100) return ERR((int)write((int)a - 100, m + b, c));
		if (a == 40) { if (c & 3) die("dsp", c); fwrite(m + b, 1, c, ton); wpos += c; if (!playing && wpos > 4096) { playing = 1; pstart = clk; } if (wpos > played() + 65536) die("Tonpuffer", c); return c; }
		die("write", a); return 0;
	case 54: if (a == 11 && b == 0x4602) { memset(m + c, 0, 68); ww(c + 20, (u)(FW * FH * 4)); ww(c + 44, (u)FW * 2); return 0; }
		if (a == 11 && b == 0x4600) { memset(m + c, 0, 160); ww(c, (u)FW); ww(c + 4, (u)FH); ww(c + 8, (u)FW); ww(c + 12, (u)FH * 2); ww(c + 24, 16); return 0; }
		if (a == 40) { if (b == 0xc0045002) { if (rw(c) != 16000) die("Rate", rw(c)); return 0; }
			if (b == 0x5000) { resets++; playing = 0; wpos = 0; return 0; }
			if (b == 0x8010500c) { int64_t q = (int64_t)(wpos - played()); if (q < 0) { q += 65536; under++; printf("%6d ms  Ton: Aussetzer %d\n", now(), under); } ww(c, 0); ww(c + 4, 8); ww(c + 8, 8192); ww(c + 12, (u)(65535 - (q & 65535))); return 0; } }
		die("ioctl", b); return 0;
	case 192: if (r[3] & 0x20) { if (b > 0x100000) die("mmap", b); return SHA; }
		if (r[4] != 11 || r[5] || c != 3 || r[3] != 1) die("mmap", r[4]); return FBA;
	case 78: ww(a, (u)(clk / 1000000)); ww(a + 4, (u)(clk % 1000000)); return 0;
	case 162: { uint64_t w = rw(a) * 1000000ull + rw(a + 4) / 1000; clk = (clk + w + 9999) / 5000 * 5000; timers(); return 0; }   /* 200-Hz-Kernel: mindestens ein ganzer Takt mehr */
	}
	die("Systemaufruf", (u)nr); return 0;
}
static u shift(u op, int *co)
{
	u v = r[op & 15], n; int t = op >> 5 & 3; *co = C;
	if (op & 16) { n = r[op >> 8 & 15] & 255; if ((op & 15) == 15) v += 4; if (!n) return v; }
	else { n = op >> 7 & 31; if (!n) { if (t == 0) return v; if (t == 3) { *co = v & 1; return (u)C << 31 | v >> 1; } n = 32; } }
	switch (t) {
	case 0: *co = n > 32 ? 0 : v >> (32 - n) & 1; return n > 31 ? 0 : v << n;
	case 1: *co = n > 32 ? 0 : v >> (n - 1) & 1; return n > 31 ? 0 : v >> n;
	case 2: if (n > 31) { *co = v >> 31; return (u)((int)v >> 31); } *co = v >> (n - 1) & 1; return (u)((int)v >> n);
	}
	n &= 31; if (!n) { *co = v >> 31; return v; } *co = v >> (n - 1) & 1; return v >> n | v << (32 - n);
}
static int cond(int c)
{
	int x;
	switch (c >> 1) { case 0: x = Z; break; case 1: x = C; break; case 2: x = N; break; case 3: x = V; break;
	case 4: x = C && !Z; break; case 5: x = N == V; break; case 6: x = !Z && N == V; break; default: return 1; }
	return x ^ (c & 1);
}
static void run(void)
{
	for (;;) {
		u pc = r[15], op; ck(pc, 4); memcpy(&op, m + pc, 4); r[15] = pc + 8; steps++;
		u rn = op >> 16 & 15, rd = op >> 12 & 15, nx = pc + 4;
		if (op >> 28 == 15) die("Befehl", op);
		if (!cond(op >> 28)) { r[15] = nx; continue; }
		if ((op & 0x0F000000) == 0x0F000000) { int nr = op & 0xFFFFFF; if (nr < 0x900000) die("swi", op); r[0] = sys(nr - 0x900000); }
		else if ((op & 0x0E000000) == 0x0A000000) { if (op & 1 << 24) r[14] = nx; nx = pc + 8 + (u)((int)(op << 8) >> 6); }
		else if ((op & 0x0FFFFFF0) == 0x012FFF10) { nx = r[op & 15]; if (nx & 1) die("Thumb", nx); }
		else if ((op & 0x0FC000F0) == 0x90) { u v = r[op & 15] * r[op >> 8 & 15]; if (op & 1 << 21) v += r[rd]; r[rn] = v; if (op & 1 << 20) { N = v >> 31; Z = !v; } }
		else if ((op & 0x0F8000F0) == 0x800090) {
			uint64_t v = op & 1 << 22 ? (uint64_t)((int64_t)(int)r[op & 15] * (int)r[op >> 8 & 15]) : (uint64_t)r[op & 15] * r[op >> 8 & 15];
			if (op & 1 << 21) v += (uint64_t)r[rn] << 32 | r[rd];
			r[rd] = (u)v; r[rn] = (u)(v >> 32); if (op & 1 << 20) { N = v >> 63; Z = !v; } }
		else if ((op & 0x0E000090) == 0x90 && (op & 0x60)) {
			u off = op & 1 << 22 ? (op >> 4 & 0xF0) | (op & 15) : r[op & 15], a = r[rn], e = op & 1 << 23 ? a + off : a - off; int p = op >> 24 & 1, w = op >> 21 & 1;
			u ad = p ? e : a; int k = op >> 5 & 3; uint16_t h;
			if (op & 1 << 20) { u v; if (k == 2) v = (u)(int8_t)m[ck(ad, 1)]; else { memcpy(&h, m + ck(ad, 2), 2); v = k == 1 ? h : (u)(int16_t)h; }
				if (!p || w) r[rn] = e; r[rd] = v; }
			else { if (k != 1) die("ldrd/strd", op); h = (uint16_t)r[rd]; memcpy(m + ck(ad, 2), &h, 2); if (!p || w) r[rn] = e; } }
		else if ((op & 0x0C000000) == 0x04000000) {
			int co; u off = op & 1 << 25 ? shift(op & 0xFEF, &co) : op & 0xFFF, a, e; if ((op & 1 << 25) && (op & 16)) die("Befehl", op);
			a = r[rn]; e = op & 1 << 23 ? a + off : a - off; int p = op >> 24 & 1, w = op >> 21 & 1; u ad = p ? e : a;
			if (op & 1 << 20) { u v = op & 1 << 22 ? m[ck(ad, 1)] : rw(ad); if (!p || w) r[rn] = e; if (rd == 15) nx = v & ~3u; else r[rd] = v; }
			else { u v = r[rd]; if (op & 1 << 22) m[ck(ad, 1)] = (uint8_t)v; else ww(ad, v); if (!p || w) r[rn] = e; } }
		else if ((op & 0x0E000000) == 0x08000000) {
			int i, n = __builtin_popcount(op & 0xFFFF); u a = r[rn], ad = op & 1 << 23 ? a : a - 4 * n, wb = op & 1 << 23 ? a + 4 * n : ad;
			if (op & 1 << 22) die("Befehl", op);
			if (!!(op & 1 << 24) == !!(op & 1 << 23)) ad += 4;
			if (op & 1 << 20) { if (op & 1 << 21) r[rn] = wb; for (i = 0; i < 16; i++) if (op >> i & 1) { u v = rw(ad); ad += 4; if (i == 15) nx = v & ~3u; else r[i] = v; } }
			else { for (i = 0; i < 16; i++) if (op >> i & 1) { ww(ad, r[i]); ad += 4; } if (op & 1 << 21) r[rn] = wb; } }
		else if ((op & 0x0C000000) == 0) {
			int o = op >> 21 & 15, s = op >> 20 & 1, co = C; u a = r[rn], b, v = 0; uint64_t q; int ar = 0;
			if (o >= 8 && o < 12 && !s) die("Befehl", op);
			if (!(op & 1 << 25) && (op & 0x90) == 0x90) die("Befehl", op);
			if (op & 1 << 25) { int ro = op >> 7 & 30; b = op & 255; if (ro) { b = b >> ro | b << (32 - ro); co = b >> 31; } } else b = shift(op & 0xFFF, &co);
			#define ADD(x, y, c) (ar = 1, q = (uint64_t)(x) + (u)(y) + (c), v = (u)q, s ? (co = q >> 32 & 1, V = (~((x) ^ (y)) & ((x) ^ v)) >> 31) : 0)
			switch (o) {
			case 0: case 8: v = a & b; break; case 1: case 9: v = a ^ b; break;
			case 2: case 10: ADD(a, ~b, 1u); break; case 3: ADD(b, ~a, 1u); break;
			case 4: case 11: ADD(a, b, 0u); break; case 5: ADD(a, b, (u)C); break;
			case 6: ADD(a, ~b, (u)C); break; case 7: ADD(b, ~a, (u)C); break;
			case 12: v = a | b; break; case 13: v = b; break; case 14: v = a & ~b; break; case 15: v = ~b; }
			(void)ar; if (s) { if (rd == 15) die("Befehl", op); N = v >> 31; Z = !v; C = co; }
			if (o < 8 || o > 11) { if (rd == 15) nx = v & ~3u; else r[rd] = v; } }
		else die("Befehl", op);
		r[15] = nx;
		
	}
}
int main(int ac, char **av)
{
	FILE *f; char l[200]; uint8_t *e; long n; int i, d;
	m = mmap(0, MEM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	mmap(m + FBA, 0x200000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON | MAP_FIXED, -1, 0);      /* Bild und gemeinsamer Speicher */
	sync_ = mmap(0, 65536, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	outdir = av[3]; data = av[4]; if (ac > 5) mips = atoi(av[5]);
	f = fopen(av[1], "rb"); e = malloc(4 << 20); n = (long)fread(e, 1, 4 << 20, f); fclose(f); (void)n;
	for (i = 0; i < *(uint16_t *)(e + 44); i++) { u *p = (u *)(void *)(e + 52 + 32 * i); if (p[2] + p[5] > 0x2000000) die("zu gross", p[5]); memcpy(m + p[2], e + p[1], p[4]); }
	r[15] = *(u *)(void *)(e + 24); r[13] = 0x2FFFF04;
	f = fopen(av[2], "r");
	while (fgets(l, sizeof l, f)) { int t; char k[20]; if (sscanf(l, "%d %19s", &t, k) != 2) continue;
		if (!strcmp(k, "watchdog")) { watchdog = 1; continue; }
		if (!strcmp(k, "tonlos")) { nosnd = 1; continue; }
		if (!strcmp(k, "ende")) { ende = t; continue; }
		if (!strcmp(k, "absturz")) { absturz = t; continue; }
		if (!strcmp(k, "ohnefb")) { norem = 1; continue; }
		if (!strcmp(k, "quer")) { FW = 320; FH = 240; continue; }
		if (!strcmp(k, "langsam")) { langsam = 1; continue; }
		if (!strcmp(k, "funk")) { sscanf(l, "%*d %*s %d", &funk); continue; }
		if (!strcmp(k, "key") || !strcmp(k, "hold")) { int c, w = 80; sscanf(l, "%*d %*s %d %d", &c, &w); pr[npr].t = t; pr[npr].code = c; pr[npr++].dauer = w; continue; }
		ev[nev].t = t; ev[nev].k = k[0];
		if (k[0] == 's') sscanf(l, "%*d %*s %39s", ev[nev].n); else sscanf(l, "%*d %*s %d %d %d", &ev[nev].a, &ev[nev].b, &ev[nev].c);
		nev++; }
	fclose(f);
	for (i = 0; i < 320 * 240; i++) { uint16_t c = 0x1234; memcpy(m + FBA + i * 2, &c, 2); }
	run(); return 0;
}
