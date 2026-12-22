#ifndef STEUERUNG_H
#define STEUERUNG_H
/* Fernbedienungs-Codes, am Geraet bestaetigt */
enum { RC_MENU_R = 1, RC_TASTATUR, RC_HOCH, RC_RECHTS, RC_VOL_PLUS, RC_MENU_L, RC_LINKS, RC_RUNTER, RC_VOL_MINUS, RC_OK };
void rc_event(int code, unsigned now, int fresh);   /* ein Ereignis aus /dev/remote; fresh: 1 neuer Druck, 0 Wiederholung, -1 unbekannt */
extern int rc_turn, rc_fast;
void rc_tic(unsigned now);               /* einmal je Spieltakt (35/s), danach sind die Tasten fuer diesen Takt gesetzt */
void rc_tap(int x, int y, int up);       /* Finger auf dem Bildschirm, up: losgelassen */
void rc_menu(void);                      /* Menue auf/zu, z. B. vom Touchscreen */
#endif
