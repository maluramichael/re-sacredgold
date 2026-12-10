#!/bin/sh
# Orakel-Lauf im Container (docs/slice.md): startet das Original Sacred.exe unter Wine in Xvfb (1024x768x24, virtueller
# Desktop von Wine, damit der Moduswechsel des Spiels gelingt) und arbeitet ein Szenario ab. Ergebnis in /out:
# Bilder <name>.png, log.txt mit Millisekunden seit dem Start von Sacred.exe je Befehl.
#   docker run --rm -v <spiel>:/game:ro -v <ausgabe>:/out -v <szenario>:/scenario.txt:ro re-sacredgold-oracle sh /out/run.sh
# Befehle im Szenario, einer je Zeile, # leitet Kommentare ein:
#   wait <s> | shot <name> | burst <name> <anzahl> <abstand_s> | move <x> <y> | click <x> <y> | rclick <x> <y>
#   put <Datei im Ausgabeordner> <Ziel unter /sg> (kopiert eine Beigabe von tools/oracle.ps1 -Extra ins Spiel, z. B. Save/GAME01.PAK)
#   get <Datei unter /sg> <Name im Ausgabeordner> (holt z. B. einen im Lauf gespeicherten Stand heraus)
#   key <keysym> | hold <keysym> <s> | press <x> <y> <s> (Maustaste gehalten) | type <text> | live (Container bleibt stehen, weiter per docker exec)
set -u
OUT=/out
Xvfb :1 -screen 0 1024x768x24 -nolisten tcp >$OUT/xvfb.log 2>&1 &
export DISPLAY=:1
# Tongerät, das alles verwirft: ohne Tongerät legt DirectShow den Ton-Renderer nicht an (VFW_E_NO_AUDIO_HARDWARE),
# und Sacred bricht die Filme ab (Logos nur rund 11 s schwarz statt 21 s, kein Intro).
printf 'pcm.!default { type null }\nctl.!default { type hw card 0 }\n' >"$HOME/.asoundrc"
sleep 1
wineboot -i >$OUT/wineboot.log 2>&1
winecfg -v ${WINVER:-winxp} >>$OUT/wineboot.log 2>&1
# Spiel auf tmpfs (/sg): das Original bleibt unberührt, alles Geschriebene (Einstellungen, Spielstände) landet im
# Container. Dateien unter 16 MB und World/sectors.wldx als Kopie, größere als Verweis. Sacred öffnet
# World/sectors.wldx mit GENERIC_WRITE (gemessen mit WINEDEBUG=trace+file, dazu bin/TYPE_NPC_*/DefPos.bin); als
# Verweis auf das schreibgeschützte Original scheitert das still, die Sektoren bleiben leer, und beim Laden des
# Helden (Schritt "Scripts") schreibt 0x49354A über einen Nullzeiger plus Zellversatz (0x634C50 liefert 0 + 32 * Zelle).
# Wine gibt Verzeichnisse unsortiert an FindFirstFile weiter, NTFS liefert sie sortiert (Großschreibung, dann
# ordinal). tmpfs liefert die zuletzt angelegten Einträge zuerst, also je Verzeichnis rückwärts anlegen.
mirror() {
  ls -A "/game/$1" | LC_ALL=C sort -rf | while read -r n; do
    f="/game/$1/$n"
    if [ -d "$f" ]; then mkdir "/sg/$1/$n"
    elif [ "$(stat -c %s "$f")" -lt 16777216 ] || [ "$n" = sectors.wldx ]; then cp "$f" "/sg/$1/$n"
    else ln -s "$f" "/sg/$1/$n"; fi
  done
  ls -A "/game/$1" | while read -r n; do [ -d "/game/$1/$n" ] && mirror "$1/$n"; done
}
mirror .
cd /sg
# Eigene Einstellungen (tools/oracle.ps1 -Settings), ohne sie gelten die Vorgaben des Spiels (zeichnet dann in 16 Bit).
[ -f $OUT/Settings.cfg ] && cp $OUT/Settings.cfg /sg/Settings.cfg
T0=$(date +%s%3N)
WINEDEBUG=${WDBG:-err+all,fixme-all} wine explorer /desktop=sacred,1024x768 Sacred.exe >$OUT/wine.log 2>&1 &
ms() { echo $(( $(date +%s%3N) - T0 )); }
log() { echo "$(ms) $*" >>$OUT/log.txt; }
: >$OUT/log.txt
# Szenarien aus einem Windows-Arbeitsbaum haben CRLF.
tr -d '\r' </scenario.txt | grep -v '^[[:space:]]*#' | while read -r cmd a b c; do
  [ -z "$cmd" ] && continue
  case $cmd in
    wait)   sleep "$a" ;;
    shot)   import -window root "$OUT/$a.png"; log shot "$a" ;;
    burst)  i=0; while [ $i -lt "$b" ]; do
              import -window root "$OUT/$a-$(printf %03d $i).png"; log shot "$a-$(printf %03d $i)"
              sleep "$c"; i=$((i+1)); done ;;
    move)   xdotool mousemove "$a" "$b"; log move "$a" "$b" ;;
    click)  xdotool mousemove "$a" "$b" sleep 0.1 click 1; log click "$a" "$b" ;;
    rclick) xdotool mousemove "$a" "$b" sleep 0.1 click 3; log rclick "$a" "$b" ;;
    key)    xdotool key "$a"; log key "$a" ;;
    # Gehalten: Filme fragen GetAsyncKeyState nur einmal je Bild ab (0x6A11DD), ein kurzer Druck fällt dazwischen.
    hold)   xdotool keydown "$a" sleep "$b" keyup "$a"; log hold "$a" "$b" ;;
    press)  xdotool mousemove "$a" "$b" mousedown 1 sleep "$c" mouseup 1; log press "$a" "$b" "$c" ;;
    type)   xdotool type --delay 80 "$a"; log type "$a" ;;
    put)    mkdir -p "$(dirname "/sg/$b")"; cp "$OUT/$a" "/sg/$b"; log put "$a" "$b" ;;
    get)    cp "/sg/$a" "$OUT/$b"; log get "$a" "$b" ;;
    live)   log live; sleep infinity ;;
    *)      log "unbekannt: $cmd" ;;
  esac
done
xwininfo -root -tree >$OUT/windows.txt 2>&1
wineserver -k
