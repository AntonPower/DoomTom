#ifndef TREIBER_H
#define TREIBER_H
/* Fernbedienungs-Treiber im Kernel des GO 700 (2.6.13). Solange ein Knopf gedrueckt ist, funkt die Fernbedienung laufend
 * dieselbe Drucknummer. Der Treiber laesst davon aber nur alle 25 Kernel-Takte eine Meldung durch, zuerst nach 160.
 * RT_NEXT ist der Zeitpunkt, ab dem er die naechste durchlaesst (0 = nie). Steht dort 1, meldet er jede Funkmeldung. */
#define RT_CODE  0xc00f5a60u          /* Programmstelle, an der der passende Kernel erkannt wird */
#define RT_PRESS 0xc01f6fd4u          /* laufende Nummer des letzten Drucks */
#define RT_NEXT  0xc023e2bcu
#define RT_LITS  0xc00f5af0u          /* Adressverweise des Treibers: [0] RT_PRESS, [5] RT_NEXT */
static const unsigned rt_code[14] = { 0xe59f709c, 0xe5972000, 0xe3520000, 0x0a000013, 0xe59f5090, 0xe5953000, 0xe1530002, 0x3a00000f, 0xe59f3060, 0xe1a0000c, 0xe5d31004, 0xe5d42000, 0xebfffeac, 0xe3a01001 };
#endif
