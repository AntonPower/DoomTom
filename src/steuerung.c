/* Steuerung allein mit der Fernbedienung.
 *
 * Der Treiber meldet nur Druecken und Wiederholungen, nie Loslassen, und immer nur einen Knopf. Losgelassen gilt ein Knopf,
 * wenn die Wiederholungen ausbleiben. Schnell (fast) kommt jede Funkmeldung an, siehe treiber.h; die Wartezeit richtet sich nach
 * dem gemessenen Abstand. Sonst wiederholt der Treiber erst nach 0,8 s, dann alle 0,125 s, und Codes 1, 2 und 10 nie. */
#include "sys.h"
#include "doomstat.h"
#include "doomkeys.h"
#include "d_event.h"
#include "m_controls.h"
#include "steuerung.h"

extern int saveStringEnter, messageToPrint;
extern boolean messageNeedsInput;

#define K_NEXT 0x91
#define K_PREV 0x92
enum { P_FIRE, P_USE, P_NEXT, P_PREV, P_MAP, PULSES };
static const unsigned char pkey[PULSES] = { KEY_FIRE, KEY_USE, K_NEXT, K_PREV, KEY_TAB };
static const unsigned char ptics[PULSES] = { 10, 3, 1, 1, 1 };
#define STEP 4                                                  /* Takte, die ein kurzer Druck mindestens laeuft */
#define TAP_TICS 8                                              /* kurzer Druck: 8 * 180 = 7,9 Grad */
#define TAP_TURN 180
#define TOT_TICS 45                                             /* so lange nach dem Tod erscheint das Menue, erst faellt der Spieler um */
#define HOLD_MS 170                                             /* ab hier gilt der Knopf als festgehalten */
int rc_turn, rc_fast;                                           /* Drehung in diesem Takt, + = links (g_game.c) */
static int left[PULSES], step, menu_mode = -1, last_time;
static unsigned char down[256];
static int cur, dead, reps, gap = 85, wpn, turn_dir, turn_t, shown;     /* dead: Knopf wirkt erst nach neuem Druck wieder */
static unsigned t_press, t_last, t_menu;
static unsigned w_last, w_pending; static int w_state;         /* Waffenknopf ohne schnellen Treiber: 0 frei, 1 gedrueckt, 2 vielleicht gehalten, 3 gehalten */

static void post(int k, int on)
{
	event_t e; memset(&e, 0, sizeof e);
	e.type = on ? ev_keydown : ev_keyup; e.data1 = k; e.data2 = on ? k : 0;
	D_PostEvent(&e);
}
static void key(int k, int on) { if (down[k] != on) { down[k] = (unsigned char)on; post(k, on); } }
static void tap(int k) { post(k, 1); post(k, 0); }
static void reset(void) { int i; dead = 1; step = turn_dir = wpn = w_state = 0; for (i = 0; i < PULSES; i++) left[i] = 0; for (i = 0; i < 256; i++) if (down[i]) key(i, 0); }
static int in_menu(void) { return menuactive || messageToPrint || demoplayback || gamestate == GS_DEMOSCREEN; }
static int held(unsigned now)
{
	unsigned t = rc_fast ? 2 * gap + 30 : reps ? 220 : cur == RC_MENU_R || cur == RC_OK ? 300 : 900;
	return cur && !dead && now - t_last < t;
}

void rc_menu(void) { tap(messageToPrint && messageNeedsInput ? key_menu_abort : KEY_ESCAPE); }

void rc_tap(int x, int y, int up)                                     /* Finger; x, y auf dem Bildschirm 320x240 */
{
	extern int M_Touch(int, int, int);
	int k = M_Touch(x, y * 5 / 6, up);
	if (k) tap(k);
}

static void weapon(unsigned now)
{
	unsigned gap = now - w_last;
	w_last = now;
	if (w_state == 3 && gap < 400) return;                      /* wird weiter gehalten */
	if (w_state == 2 && gap < 260) { w_state = 3; left[P_PREV] = 1; left[P_MAP] = 1; return; }   /* gehalten: Karte, Waffe zurueck */
	if (w_state == 2) left[P_NEXT] = 1;
	if (w_state == 1 && gap > 650 && gap < 1000) { w_state = 2; w_pending = now; return; }
	w_state = 1; left[P_NEXT] = 1;
}

static void menu_key(int c, unsigned now, int fresh)
{
	int ask = messageToPrint && messageNeedsInput, k = 0;
	switch (c) {
	case RC_HOCH: k = KEY_UPARROW; break;
	case RC_RUNTER: k = KEY_DOWNARROW; break;
	case RC_LINKS: case RC_MENU_L: k = KEY_LEFTARROW; break;
	case RC_RECHTS: case RC_MENU_R: k = KEY_RIGHTARROW; break;
	}
	if (k) {
		if (!fresh && rc_fast && (now - t_press < 450 || now - t_menu < 125)) return;
		t_menu = now; tap(k); return;
	}
	if (!fresh) return;
	if (c == RC_OK) tap(ask ? key_menu_confirm : KEY_ENTER);
	else if (c == RC_VOL_PLUS || ask || saveStringEnter) rc_menu();
	else tap(KEY_BACKSPACE);
}

/* fresh: neuer Druck, 0 = Wiederholung, -1 = unbekannt (Treiber nicht schnell) */
void rc_event(int c, unsigned now, int fresh)
{
	unsigned g = now - t_last; int i;
	if (c != cur) fresh = 1;
	else if (fresh < 0) fresh = !(g < 260 || (!reps && g > 650 && g < 1000));
	if (fresh) {
		if (cur && shown < 60) { shown++; printf("Knopf %d: %u ms, %d Meldungen, Abstand %d\n", cur, t_last - t_press, reps + 1, gap); }
		cur = c; dead = reps = 0; t_press = now;
	} else {
		reps++;
		if (rc_fast) { gap = (int)g > gap ? (int)g : (gap * 7 + (int)g) / 8; if (gap > 115) gap = 115; if (gap < 35) gap = 35; }
	}
	t_last = now;
	if (in_menu()) { menu_key(c, now, fresh); return; }
	if (c == RC_VOL_MINUS && !rc_fast) { weapon(now); return; }
	if (!fresh) return;
	step = 0;
	switch (c) {
	case RC_HOCH: case RC_RUNTER: case RC_MENU_L: case RC_MENU_R: step = STEP; break;
	case RC_LINKS: case RC_RECHTS:
		i = c == RC_LINKS ? 1 : -1;
		turn_t = turn_dir == i && turn_t < TAP_TICS ? turn_t - TAP_TICS : 0;    /* schneller Doppeldruck: Rest des ersten mitnehmen */
		turn_dir = i; break;
	case RC_OK: left[P_FIRE] = ptics[P_FIRE]; break;
	case RC_TASTATUR: left[P_USE] = ptics[P_USE]; break;
	case RC_VOL_MINUS: wpn = 1; break;
	case RC_VOL_PLUS: rc_menu(); break;
	}
}

static int turning(unsigned now, int h)
{
	int t;
	if (!turn_dir) return 0;
	t = turn_t++;
	if (t < TAP_TICS) return turn_dir * TAP_TURN;
	if (!h || cur != (turn_dir > 0 ? RC_LINKS : RC_RECHTS)) { turn_dir = 0; return 0; }
	if (!reps || t_last - t_press < HOLD_MS) { turn_t--; return 0; }        /* noch nicht entschieden: warten */
	if (rc_fast && now - t_last > (unsigned)gap + 20) return turn_dir * 320;        /* wohl gerade losgelassen */
	t = 480 + (t - TAP_TICS) * 80;
	return turn_dir * (t > 960 ? 960 : t);
}

void rc_tic(unsigned now)
{
	int m = in_menu(), i, h, go;
	if (m != menu_mode || gamestate != GS_LEVEL || leveltime < last_time || players[consoleplayer].playerstate != PST_LIVE) {
		int f = left[P_FIRE], u = left[P_USE];
		if (m != menu_mode || leveltime < last_time) reset();
		if (!m) { left[P_FIRE] = f; left[P_USE] = u; }          /* Zwischenbild ueberspringen, nach dem Tod neu beginnen */
	}
	menu_mode = m; last_time = leveltime; rc_turn = 0;
	{
		extern int M_PlayerDead(void); extern void M_StartControlPanel(void); static int tot; player_t *p = &players[consoleplayer];
		if (m || !M_PlayerDead()) tot = 0;
		else if (++tot >= TOT_TICS) { if (p->damagecount > 16) p->damagecount = 16; M_StartControlPanel(); return; }   /* sonst Rot auf Rot */
	}
	if (m) return;
	if (w_state == 2 && now - w_pending > 260) { w_state = 1; left[P_NEXT] = 1; }
	h = held(now);
	if (wpn && t_last - t_press >= 500) { wpn = 0; left[P_MAP] = 1; }
	else if (wpn && (!h || cur != RC_VOL_MINUS)) { wpn = 0; left[P_NEXT] = 1; }
	go = (h || step) && !dead ? cur : 0; if (step) step--;
	key(KEY_UPARROW, go == RC_HOCH); key(KEY_DOWNARROW, go == RC_RUNTER);
	key(KEY_STRAFE_L, go == RC_MENU_L); key(KEY_STRAFE_R, go == RC_MENU_R);
	key(KEY_RSHIFT, 1);                                         /* immer rennen */
	rc_turn = turning(now, h);
#ifdef SPUR
	{ static int o; int v = go * 10000 + rc_turn; if (v != o) printf("SPUR %u go %d turn %d\n", now % 100000, go, rc_turn); o = v; { static int sum, on; if (rc_turn) sum += rc_turn, on = 1; else if (on) { printf("SPUR gedreht %d (%d Zehntelgrad)\n", sum, sum * 3600 / 65536); sum = on = 0; } } }
#endif
	if (h && cur == RC_OK && reps && !left[P_FIRE]) left[P_FIRE] = 1;       /* Dauerfeuer */
	for (i = 0; i < PULSES; i++) { key(pkey[i], left[i] > 0); if (left[i]) left[i]--; }
}
