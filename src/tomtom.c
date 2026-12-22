/* TomTom-Seite von Doom: Bild, Ton, Eingabe, Speicherkarte.
 * Haelt das Navigationsprogramm an, weil es sonst Tastenereignisse wegliest und ueber das Bild malt;
 * der Elternprozess setzt es am Ende immer fort, auch nach einem Absturz des Spiels. */
#include "sys.h"
#include "doomstat.h"
#include "doomkeys.h"
#include "i_system.h"
#include "i_video.h"
#include "i_sound.h"
#include "i_swap.h"
#include "m_argv.h"
#include "m_random.h"
#include "m_controls.h"
#include "w_file.h"
#include "w_wad.h"
#include "z_zone.h"
#include "sounds.h"
#include "steuerung.h"
#include "treiber.h"

#define SIGKILL 9
#define SIGCONT 18
#define SIGSTOP 19
#define IDLE_MS (15 * 60 * 1000)     /* ohne Eingabe zurueck zur Navigation */

extern int showMessages, screenblocks, detailLevel;
void D_DoomMain(void); void doomgeneric_Tick(void); void M_FindResponseFile(void);

/* ---- Navigation anhalten (unveraendert aus der Grundlage uebernommen) ---- */
static char big[4096], small[128], path[64];
static int holds_watchdog(const char *pid)
{
	int fd, n;
	for (fd = 0; fd < 64; fd++) {
		snprintf(path, sizeof path, "/proc/%s/fd/%d", pid, fd);
		n = sys_readlink(path, small, sizeof small - 1);
		if (n < 8) continue;
		small[n] = 0;
		if (!strcmp(small + n - 8, "watchdog")) return 1;
	}
	return 0;
}
static int signal_ttn(int sig, int *dog)        /* sig = 0: nur pruefen */
{
	int d = sys_open("/proc", O_RDONLY, 0), n, cnt = 0;
	if (d < 0) return 0;
	while ((n = sys_getdents(d, big, sizeof big)) > 0) {
		int o = 0;
		while (o < n) {
			const char *name = big + o + 10; int rl = *(unsigned short *)(void *)(big + o + 8), f, r; char *p;
			o += rl;
			if (name[0] < '0' || name[0] > '9') continue;
			snprintf(path, sizeof path, "/proc/%s/stat", name);
			if ((f = sys_open(path, O_RDONLY, 0)) < 0) continue;
			r = sys_read(f, small, sizeof small - 1); sys_close(f);
			if (r < 1) continue;
			small[r] = 0;
			if (!(p = strchr(small, '(')) || strncmp(p, "(ttn)", 5)) continue;
			cnt++;
			if (dog && holds_watchdog(name)) *dog = 1;
			if (sig) sys_kill(atoi(name), sig);
		}
	}
	sys_close(d);
	return cnt;
}

/* ---- Bild ---- */
static unsigned char *fbmem; static int fbw, fbh, fbline;
static unsigned short saved[320 * 240];
byte *I_VideoBuffer; boolean screenvisible = true, screensaver_mode = false; int usegamma, vanilla_keyboard_mapping = 1;
static unsigned short pal[256];
static unsigned frames, blit_ms, t_first, frame_max, t_last;

static int fb_open(void)
{
	unsigned fix[32], var[48]; int f = sys_open("/dev/fb", O_RDWR, 0);
	if (f < 0 || sys_ioctl(f, 0x4602, fix) || sys_ioctl(f, 0x4600, var)) return -1;
	fbw = (int)var[0]; fbh = (int)var[1]; fbline = fix[11] ? (int)fix[11] : fbw * 2;
	if (var[6] != 16 || fbw * fbh != 320 * 240 || fbline * (fbh + (int)var[5]) > (int)fix[5]) return -1;
	fbmem = sys_mmap2(0, (int)fix[5], 3, 1, f, 0);
	if ((unsigned)fbmem >= 0xFFFFF000u) return -1;
	fbmem += fbline * (int)var[5];
	return 0;
}
static void fb_save(int back)
{
	int y; for (y = 0; y < fbh; y++) { void *a = fbmem + y * fbline, *b = saved + y * fbw; memcpy(back ? a : b, back ? b : a, (size_t)fbw * 2); }
}

/* 320x200 -> 320x240: jede fuenfte Zeile doppelt, das ergibt das 4:3-Bild des Originals.
 * Der Bildspeicher liegt hochkant: Bildpunkt (x, y) steht in Speicherzeile x, Spalte 239 - y. */
static void blit(void)
{
	int x, n; const byte *src = I_VideoBuffer;
	if (fbh == 240) {                                           /* quer, nur zur Sicherheit */
		for (n = 0; n < 240; n++) { unsigned short *d = (void *)(fbmem + n * fbline); const byte *s = src + n * 5 / 6 * 320; for (x = 0; x < 320; x++) d[x] = pal[s[x]]; }
		return;
	}
	for (x = 0; x < 320; x++) {
		unsigned *d = (void *)(fbmem + x * fbline); const byte *s = src + 199 * 320 + x;
		for (n = 40; n; n--) {
			unsigned a = pal[s[0]], b = pal[s[-320]], c = pal[s[-640]], e = pal[s[-960]], f = pal[s[-1280]];
			d[0] = a | b << 16; d[1] = c | e << 16; d[2] = f | f << 16;
			d += 3; s -= 1600;
		}
	}
}
void I_InitGraphics(void) { I_VideoBuffer = Z_Malloc(320 * 200, PU_STATIC, 0); memset(I_VideoBuffer, 0, 320 * 200); printf("Bild %dx%d, Zeile %d\n", fbw, fbh, fbline); log_flush(); }
void I_FinishUpdate(void)
{
	unsigned t = now_ms(), u;
	sys_alarm(30);                                              /* haengt das Spiel, beendet es der Kernel */
	blit();
	u = now_ms(); blit_ms += u - t;
	if (!frames++) t_first = u; else if (u - t_last > frame_max) frame_max = u - t_last;
	t_last = u;
}
void I_SetPalette(byte *p)
{
	int i; const byte *g = gammatable[usegamma];
	for (i = 0; i < 256; i++, p += 3) pal[i] = (unsigned short)((g[p[0]] >> 3) << 11 | (g[p[1]] >> 2) << 5 | g[p[2]] >> 3);
}
int I_GetPaletteIndex(int r, int g, int b) { return 0; }
void I_ReadScreen(byte *d) { memcpy(d, I_VideoBuffer, 320 * 200); }
void I_StartFrame(void) {} void I_UpdateNoBlit(void) {} void I_BeginRead(void) {} void I_EndRead(void) {} void I_SetWindowTitle(char *t) {}
void I_GraphicsCheckCommandLine(void) {} void I_SetGrabMouseCallback(grabmouse_callback_t f) {} void I_EnableLoadingDisk(void) {}
void I_BindVideoVariables(void) {} void I_DisplayFPSDots(boolean on) {} void I_CheckIsScreensaver(void) {}

/* ---- Zeit ---- */
static unsigned t0;
int I_GetTimeMS(void) { unsigned t = now_ms(); if (!t0) t0 = t; return (int)(t - t0); }
int I_GetTime(void) { return I_GetTimeMS() * 7 / 200; }          /* 35 Takte je Sekunde */
void I_Sleep(int ms) { msleep(ms); }
void I_InitTimer(void) {} void I_WaitVBL(int n) { msleep(n * 1000 / 70 % 1000); }

/* ---- Eingabe: laeuft einmal je Spieltakt ---- */
static int ts = -1, rc = -1; static unsigned t_input, t_touch; static int touching, tx, ty;
/* Treiber auf "jede Funkmeldung durchlassen" stellen. Geaendert wird nur sein Zeitwert im Arbeitsspeicher, und nur, wenn der Kernel genau passt. */
static int km = -1;
static int kmem(unsigned a, void *p, int n, int wr)
{
	long long pos;
	if (sys_llseek(km, 0, a, &pos, 0) < 0) return 0;
	return (wr ? sys_write(km, p, n) : sys_read(km, p, n)) == n;
}
static void treiber_open(void)
{
	unsigned c[14], l[6];
	if (rc < 0) return;
	km = sys_open("/dev/kmem", O_RDWR, 0);
	if (km >= 0 && kmem(RT_CODE, c, sizeof c, 0) && kmem(RT_LITS, l, sizeof l, 0) && !memcmp(c, rt_code, sizeof c) && l[0] == RT_PRESS && l[5] == RT_NEXT) rc_fast = 1;
	else if (km >= 0) { sys_close(km); }
	printf("Fernbedienungs-Treiber %s (%d)\n", rc_fast ? "schnell" : "normal", km);
}
static int press_new(void) { static unsigned last = ~0u; unsigned n; int r; if (!rc_fast || !kmem(RT_PRESS, &n, 4, 0)) return -1; r = n != last; last = n; return r; }
static void treiber_next(unsigned v) { if (rc_fast && !kmem(RT_NEXT, &v, 4, 1)) rc_fast = 0; }
static void input_open(void)
{
	char b[8]; int i;
	ts = sys_open("/dev/ts", O_NONBLOCK, 0); rc = sys_open("/dev/remote", O_NONBLOCK, 0);
	for (i = 0; ts >= 0 && i < 512 && sys_read(ts, b, 8) == 8; i++) ;       /* alte Ereignisse verwerfen */
	for (i = 0; rc >= 0 && i < 512 && sys_read(rc, b, 8) == 8; i++) ;
	printf("Touch %d, Fernbedienung %d\n", ts, rc);
	treiber_open();
	t_input = now_ms();
}
static void input_close(void) { char b[8]; int i; treiber_next(0); for (i = 0; rc >= 0 && i < 512 && sys_read(rc, b, 8) == 8; i++) ; }
void I_StartTic(void)
{
	struct { short p, x, y, pad; } te; struct { unsigned id; unsigned char battery, key; unsigned short pad; } ke;
	unsigned now = now_ms(); int i;
	for (i = 0; rc >= 0 && i < 16 && sys_read(rc, &ke, 8) == 8; i++) { t_input = now; rc_event(ke.key, now, press_new()); }
	treiber_next(1);
	/* Ecke = Menue, dort Auswahl mit dem Finger, 3 s halten = beenden */
	for (i = 0; ts >= 0 && i < 64 && sys_read(ts, &te, 8) == 8; i++) {
		t_input = now;
		if (te.p) { tx = te.x; ty = te.y; if (!touching) { touching = 1; t_touch = now; } rc_tap(tx, ty, 0); }
		else if (touching) { touching = 0; rc_tap(tx, ty, 1); }
	}
	if ((touching && now - t_touch > 3000) || now - t_input > IDLE_MS) I_Quit();
	rc_tic(now);
}
void I_InitJoystick(void) {} void I_BindJoystickVariables(void) {}

/* ---- Ton: eigener Prozess mischt 8 Kanaele nach /dev/dsp (16000 Hz, 16 Bit, stereo) ----
 * Der Kernel haelt einen Ring von 64 KB (1 s) und spielt ihn endlos weiter. Deshalb wird nur wenig
 * vorausgeschrieben und bei leerem Puffer angehalten. */
#define CH 8
#define AHEAD 6144                    /* Bytes Vorlauf, 96 ms; der Kernel startet erst ueber 4096 */
static struct shared { volatile struct { int seq, sfx, vol, done; } c[CH]; volatile int underrun, err; } *sh;
static struct { const byte *data; int len, step; } snd[NUMSFX];
static int snd_pid;

static void mixer(void)
{
	static short out[512]; static int seq[CH], cur[CH]; static unsigned pos[CH];
	int f, rate = 16000, i, k, quiet = 0; int sp[4];
	sys_nice(-10);
	f = sys_open("/dev/dsp", O_WRONLY, 0);
	if (f < 0) { sh->err = f; sys_exit(1); }
	if (sys_ioctl(f, 0xC0045002, &rate) < 0) { sh->err = -1000; sys_exit(1); }
	for (i = 0; i < CH; i++) cur[i] = -1;
	for (;;) {
		int queued, active = 0;
		if (sys_getppid() == 1) sys_exit(0);                    /* Spiel ist weg */
		for (i = 0; i < CH; i++) {
			if (sh->c[i].seq != seq[i]) { seq[i] = sh->c[i].seq; cur[i] = sh->c[i].sfx; pos[i] = 0; }
			if (cur[i] >= 0) active = 1;
		}
		if (active) quiet = 0; else quiet++;
		if (quiet > 60) {                                       /* lange still: Wiedergabe anhalten */
			if (quiet == 61) sys_ioctl(f, 0x5000, 0);
			msleep(15); continue;
		}
		if (sys_ioctl(f, 0x8010500C, sp) < 0) { sh->err = -1001; sys_exit(1); }
		queued = 65535 - sp[3];
		if (queued > 32768) { sys_ioctl(f, 0x5000, 0); sh->underrun++; queued = 0; }   /* ueberholt: neu beginnen */
		while (queued < AHEAD) {
			for (k = 0; k < 256; k++) {
				int v = 0;
				for (i = 0; i < CH; i++) if (cur[i] >= 0) {
					unsigned p = pos[i] >> 14;
					if ((int)p >= snd[cur[i]].len) { cur[i] = -1; sh->c[i].done = seq[i]; continue; }
					v += (snd[cur[i]].data[p] - 128) * sh->c[i].vol; pos[i] += (unsigned)snd[cur[i]].step;
				}
				v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
				out[k * 2] = out[k * 2 + 1] = (short)v;            /* ein Lautsprecher: beide Seiten gleich */
			}
			k = sys_write(f, out, sizeof out);
			if (k <= 0) { sh->err = k; sys_exit(1); }
			queued += k;
		}
		msleep(10);
	}
}
void I_PrecacheSounds(sfxinfo_t *s, int n)
{
	int i, total = 0; char name[12];
	if (M_CheckParm("-nosound")) return;
	sh = sys_mmap2(0, 4096, 3, 0x21, -1, 0);                       /* gemeinsam, ohne Datei */
	if ((unsigned)sh >= 0xFFFFF000u) { printf("Ton: kein gemeinsamer Speicher %d\n", (int)sh); sh = 0; return; }
	for (i = 1; i < n; i++) {
		int l, len; byte *d;
		if (s[i].link) continue;
		snprintf(name, 9, "ds%s", s[i].name);
		if ((l = W_CheckNumForName(name)) < 0 || (len = W_LumpLength(l)) < 48 || !(d = malloc((size_t)len))) continue;
		W_ReadLump(l, d);
		if (d[0] != 3 || d[1]) { free(d); continue; }
		snd[i].data = d + 24; snd[i].len = len - 40; snd[i].step = (int)(((unsigned)(d[2] | d[3] << 8) << 14) / 16000); total += len;
	}
	for (i = 1; i < n; i++) if (s[i].link) snd[i] = snd[s[i].link - s];
	log_flush();
	snd_pid = sys_fork();
	if (!snd_pid) mixer();
	printf("Ton: %d KB Geraeusche, Prozess %d\n", total >> 10, snd_pid);
	if (snd_pid < 0) sh = 0;
}
void I_ShutdownSound(void)
{
	int st;
	if (!sh) return;
	printf("Ton: Fehler %d, Aussetzer %d\n", sh->err, sh->underrun);
	sh = 0; sys_kill(snd_pid, SIGKILL);
	while (sys_wait4(snd_pid, &st, 0, 0) == -4) ;
}
int I_GetSfxLumpNum(sfxinfo_t *s) { return s - S_sfx; }
int I_StartSound(sfxinfo_t *s, int c, int vol, int sep)
{
	if (!sh || c < 0 || c >= CH || !snd[s - S_sfx].data) return -1;
	sh->c[c].sfx = s - S_sfx; sh->c[c].vol = vol; sh->c[c].seq++;
	return c;
}
void I_StopSound(int c) { if (sh && c >= 0 && c < CH) { sh->c[c].sfx = -1; sh->c[c].seq++; sh->c[c].done = sh->c[c].seq; } }
boolean I_SoundIsPlaying(int c) { return sh && c >= 0 && c < CH && sh->c[c].done != sh->c[c].seq && !sh->err; }
void I_UpdateSoundParams(int c, int vol, int sep) { if (sh && c >= 0 && c < CH) sh->c[c].vol = vol; }
void I_InitSound(boolean p) {} void I_UpdateSound(void) {} void I_BindSoundVariables(void) {}
/* Musik gibt es nicht */
int snd_musicdevice = SNDDEVICE_NONE;
void I_InitMusic(void) {} void I_ShutdownMusic(void) {} void I_SetMusicVolume(int v) {} void I_PauseSong(void) {} void I_ResumeSong(void) {}
void *I_RegisterSong(void *d, int l) { return 0; } void I_UnRegisterSong(void *h) {} void I_PlaySong(void *h, boolean l) {} void I_StopSong(void) {}
boolean I_MusicIsPlaying(void) { return false; }

/* ---- WAD-Datei ---- */
typedef struct { wad_file_t wad; int fd; } tt_wad_t;
extern wad_file_class_t stdc_wad_file;
static wad_file_t *wopen(char *p)
{
	int fd = sys_open(p, O_RDONLY, 0); tt_wad_t *w;
	if (fd < 0) return 0;
	w = malloc(sizeof *w); w->fd = fd; w->wad.file_class = &stdc_wad_file; w->wad.mapped = 0; w->wad.length = (unsigned)sys_lseek(fd, 0, 2);
	return &w->wad;
}
static void wclose(wad_file_t *w) { sys_close(((tt_wad_t *)w)->fd); free(w); }
static size_t wread(wad_file_t *w, unsigned o, void *b, size_t n)
{
	int fd = ((tt_wad_t *)w)->fd, r; size_t g = 0;
	sys_lseek(fd, (int)o, 0);
	while (g < n && (r = sys_read(fd, (char *)b + g, (int)(n - g))) > 0) g += (size_t)r;
	return g;
}
wad_file_class_t stdc_wad_file = { wopen, wclose, wread };

/* ---- Einstellungen: statt der langen Doom-Datei nur die Werte aus dem Menue ---- */
static int *const cfg[] = { &sfxVolume, &showMessages, &screenblocks, &detailLevel, &usegamma };
static const int cfg_max[] = { 15, 1, 11, 1, 4 }, cfg_min[] = { 0, 0, 3, 0, 0 };
#define NCFG 5
static int cfg_old[NCFG];
void M_LoadDefaults(void)
{
	char t[NCFG + 1]; int i; FILE *f;
	sfxVolume = 12; screenblocks = 10;
	if ((f = fopen(BASE "doom.cfg", "r"))) {
		if (fread(t, 1, NCFG, f) == NCFG) for (i = 0; i < NCFG; i++) if (t[i] - 'A' >= cfg_min[i] && t[i] - 'A' <= cfg_max[i]) *cfg[i] = t[i] - 'A';
		fclose(f);
	}
	for (i = 0; i < NCFG; i++) cfg_old[i] = *cfg[i];
}
void M_SaveDefaults(void)
{
	char t[NCFG]; int i, ch = 0; FILE *f;
	for (i = 0; i < NCFG; i++) { t[i] = (char)('A' + *cfg[i]); ch |= *cfg[i] != cfg_old[i]; }
	if (ch && (f = fopen(BASE "doom.cfg", "w"))) { fwrite(t, 1, NCFG, f); fclose(f); }
}
void M_BindVariable(char *n, void *v) {} void M_SetConfigDir(char *d) {} void M_SetConfigFilenames(char *a, char *b) {}
char *M_GetSaveGameDir(char *n) { return BASE; }

/* ---- System ---- */
boolean net_client_connected = false, drone = false;
static atexit_func_t exitf[16]; static boolean exite[16]; static int nexit;
void I_AtExit(atexit_func_t f, boolean e) { if (nexit < 16) { exitf[nexit] = f; exite[nexit++] = e; } }
byte *I_ZoneBase(int *size)
{
	byte *p; *size = 6 << 20;
	if (!(p = malloc((size_t)*size))) I_Error("Speicher");
	return p;
}
static void meminfo(void)
{
	int f = sys_open("/proc/meminfo", O_RDONLY, 0), n; char t[400];
	if (f < 0) return;
	n = sys_read(f, t, sizeof t - 1); sys_close(f);
	if (n > 0) { t[n] = 0; printf("%s\n", t); }
}
void exit(int code)
{
	unsigned ms = t_last - t_first;
	if (frames > 1 && ms > 99) printf("Bilder %u in %u ms = %u.%u je s, laengstes %u ms, Ausgabe %u ms je Bild\n", frames, ms,
		frames * 1000 / ms, frames * 1000 % ms * 10 / ms, frame_max, blit_ms / frames);
	meminfo();
	log_flush();
	sys_exit(code);
	for (;;) ;
}
static void leave(int err) { static int in; if (in++) return; sys_alarm(30); input_close(); while (nexit--) if (!err || exite[nexit]) exitf[nexit](); }
void I_Quit(void) { leave(0); printf("Beendet\n"); exit(0); }
void I_Error(char *e, ...)
{
	va_list a; va_start(a, e); printf("FEHLER: "); vfprintf(stderr, e, a); printf("\n"); va_end(a);
#ifdef PROBE
	{ player_t *q = &players[consoleplayer]; printf("PROBE tic %d karte %d x %d y %d z %d w %x leben %d tote %d zufall %d\n", gametic, gamemap, q->mo->x, q->mo->y, q->mo->z, q->mo->angle, q->health, q->killcount, P_Random()); }
#endif
	leave(1); exit(2);
}
boolean I_ConsoleStdout(void) { return false; }
boolean I_GetMemoryValue(unsigned o, void *v, int size)          /* wie DOS 6.22 an Adresse 0 */
{
	static const byte m[10] = { 0x57, 0x92, 0x19, 0, 0xF4, 6, 0x70, 0, 0x16, 0 };
	if (o + (unsigned)size > 10) return false;
	memcpy(v, m + o, (size_t)size); return true;
}
void I_Tactile(int a, int b, int c) {} void I_Endoom(byte *p) {} void I_PrintDivider(void) {}
void I_PrintBanner(char *m) { puts(m); } void I_PrintStartupBanner(char *m) { puts(m); }
void StatCopy(void *s) {} void StatDump(void) {} void W_Checksum(byte *d) { memset(d, 0, 20); }

#ifndef EXTRA_ARGS
#define EXTRA_ARGS
#endif
static void game(void)
{
	static char *argv[] = { "doom", "-iwad", BASE "doom1.wad", EXTRA_ARGS };
	sys_alarm(60);
	printf("Doom fuer TomTom, Version 7\n"); meminfo(); log_flush();
	key_nextweapon = 0x91; key_prevweapon = 0x92;
	input_open();
	myargc = sizeof argv / sizeof *argv; myargv = argv;
	D_DoomMain();
	for (;;) doomgeneric_Tick();
}

__attribute__((used)) static void start2(void)
{
	int dog = 0, stopped = 0, pid, st = 0, fb;
	msleep(700);                                                /* Startvorgang des Navigationsprogramms abwarten */
	if (signal_ttn(0, &dog) && !dog) { signal_ttn(SIGSTOP, 0); stopped = 1; }
	fb = fb_open();
	if (!fb) {
		fb_save(0);
		pid = sys_fork();
		if (!pid) game();
		if (pid > 0) while (sys_wait4(pid, &st, 0, 0) == -4) ;
		fb_save(1);
		if (st & 127) {                                         /* abgestuerzt oder haengen geblieben: an das Protokoll anhaengen */
			int f = sys_open(BASE "doom.log", O_WRONLY | O_CREAT | O_APPEND, 0666);
			st = snprintf(big, sizeof big, "ABBRUCH durch Signal %d\n", st & 127);
			if (f >= 0) { sys_write(f, big, st); sys_fsync(f); sys_close(f); }
		}
	}
	if (stopped) signal_ttn(SIGCONT, 0);
	sys_exit(0);
}
__asm__(".text\n.align 2\n.globl _start\n_start:\n\tbic sp, sp, #7\n\tbl start2\n");
