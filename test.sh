#!/bin/sh
# Spielt alle Szenarien aus tests/ im Simulator durch. Bilder und Ton landen in build/bilder/<name>.
# Erwartet: Spiel endet geordnet, die Navigation (Prozesse 77 und 78) laeuft danach weiter.
cd "$(dirname "$0")" || exit 1
clang -O2 -w -o build/armtest tools/armtest.c || exit 1
bad=0
lauf() {
	mkdir -p "build/bilder/$1" "build/daten/$1"; cp tomtom/doom/doom1.wad "build/daten/$1/"
	perl -e 'alarm 100; exec @ARGV' build/armtest build/doom "tests/$1.txt" "build/bilder/$1" "build/daten/$1" "${MIPS:-100}" > "build/$1.txt" 2>&1
}
lauf spiel; mkdir -p build/daten/laden; cp build/daten/spiel/doomsav0.dsg build/daten/laden/
for t in laden absturz quer_tonlos ohne_fernbedienung waffen halten halten_langsam finger; do lauf $t & done; wait
for t in spiel laden absturz quer_tonlos ohne_fernbedienung waffen halten halten_langsam finger; do
	ok=1; grep -q FEHLER "build/$t.txt" "build/daten/$t/doom.log" && ok=0
	case $t in
	absturz) grep -q 'ABBRUCH durch Signal 11' "build/daten/$t/doom.log" || ok=0;;
	waffen) ;;
	halten) grep -q 'Treiber schnell' "build/daten/$t/doom.log" || ok=0;;
	halten_langsam) grep -q 'Treiber normal' "build/daten/$t/doom.log" || ok=0;;
	*) grep -q 'exit 0 (Rolle 1)' "build/$t.txt" || ok=0;;
	esac
	grep -q 'exit 0 (Rolle 0)' "build/$t.txt" || ok=0
	[ $t = absturz ] || [ "$(grep -c 'sig=18' "build/$t.txt")" = 2 ] || ok=0
	[ $ok = 1 ] && echo "ok      $t" || { echo "FEHLER  $t"; bad=1; }
done
exit $bad
