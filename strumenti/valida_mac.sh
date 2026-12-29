#!/bin/bash
# auval e pluginval (livello 10) sui plugin macOS gia' firmati.
#   bash strumenti/valida_mac.sh <etichetta> <cartella dei plugin> <cartella risultati>
# Servono PLUGINVAL_VERSIONE e PLUGINVAL_SHA256 nell'ambiente. Pensato per una macchina usa e getta:
# copia i plugin in ~/Library/Audio/Plug-Ins.
set -u
etichetta=$1; dove=$2; ris=$3
mkdir -p "$ris"
riepilogo=${GITHUB_STEP_SUMMARY:-$ris/riepilogo_$etichetta.md}
male=0
esito() { echo "$1: $2"; printf -- '- %s: %s\n' "$1" "$2" >> "$riepilogo"; }
fallita() { esito "$1" "**FALLITA**"; echo "::error::$1: fallita su $etichetta"; male=1; }
printf '### Validazione su %s\n\n' "$etichetta" >> "$riepilogo"

vst="$HOME/Library/Audio/Plug-Ins/VST3/HYPNOSIS CORE.vst3"
au="$HOME/Library/Audio/Plug-Ins/Components/HYPNOSIS CORE.component"
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components"
ditto "$dove/HYPNOSIS CORE.vst3" "$vst" && ditto "$dove/HYPNOSIS CORE.component" "$au" || { echo "::error::copia dei plugin non riuscita"; exit 1; }

# Il registro degli Audio Unit si aggiorna da solo, ma con calma: lo si fa ripartire e si aspetta.
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
trovato=0
for i in 1 2 3 4 5 6 7 8 9 10; do
  auval -a > "$ris/auval_elenco_$etichetta.txt" 2>&1
  if grep -q 'aufx Hypc Vltm' "$ris/auval_elenco_$etichetta.txt"; then trovato=1; break; fi
  sleep 3
done
[ $trovato = 1 ] || echo "::warning::AU non ancora in elenco: si prova comunque"
auval -v aufx Hypc Vltm > "$ris/auval_$etichetta.txt" 2>&1
codice=$?
cat "$ris/auval_$etichetta.txt"
if [ $codice = 0 ] && grep -q 'AU VALIDATION SUCCEEDED' "$ris/auval_$etichetta.txt"; then esito "auval (aufx Hypc Vltm)" "superata"; else fallita "auval (aufx Hypc Vltm)"; fi

# pluginval ufficiale, versione fissa, somma verificata prima di aprirlo.
lavoro="$ris/pluginval_app"
mkdir -p "$lavoro"
# Guasti di rete: piu' tentativi con attesa crescente (circa 8 minuti in tutto). Finiti quelli, si FALLISCE.
scarica_pluginval() {
  local attesa n=0
  for attesa in 0 10 30 60 120 240; do
    n=$((n + 1))
    [ "$attesa" = 0 ] || { echo "scaricamento di pluginval: nuovo tentativo ($n di 6) fra $attesa secondi"; sleep "$attesa"; }
    curl --fail --silent --show-error --location --proto '=https' --connect-timeout 20 --max-time 120 -o "$lavoro/pluginval.zip" \
      "https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_VERSIONE/pluginval_macOS.zip" && return 0
  done
  return 1
}
scarica_pluginval || { fallita "scaricamento di pluginval"; exit 1; }
echo "$PLUGINVAL_SHA256  $lavoro/pluginval.zip" | shasum -a 256 -c - || { fallita "somma SHA-256 di pluginval"; exit 1; }
ditto -x -k "$lavoro/pluginval.zip" "$lavoro"
pv="$lavoro/pluginval.app/Contents/MacOS/pluginval"
# Soli avvisi ammessi, e solo per l'AU: nascono dal modo in cui JUCE ospita gli AU, non dal plugin.
# - "program is -1": l'AU parte senza preset di fabbrica scelto (AUBase: presetNumber = -1).
# - "non-main buses": chi ospita un AU con JUCE rifiuta sempre un bus spento, quindi ogni AU con sidechain.
# Testo esatto, riga intera, al massimo una volta ciascuno, sempre scritti nel riepilogo.
avviso_programma='!!! WARNING: Current program is -1... Is this correct?'
avviso_bus='!!! WARNING: Disabling non-main buses failed'
avvisi_regolari() {   # titolo, file
  local n1 n2 tutti
  tutti=$(grep -c -F '!!!' "$2")
  [ "$tutti" = 0 ] && return 0
  [ "$1" = AU ] || return 1
  n1=$(grep -c -x -F -e "$avviso_programma" "$2")
  n2=$(grep -c -x -F -e "$avviso_bus" "$2")
  [ "$n1" -le 1 ] && [ "$n2" -le 1 ] && [ "$tutti" = $((n1 + n2)) ]
}
prova_pluginval() {   # titolo, file, opzioni...
  local titolo=$1 file=$2; shift 2
  "$pv" --strictness-level 10 --validate-in-process --timeout-ms 600000 "$@" > "$file" 2>&1
  local c=$?
  cat "$file"
  grep -F '!!!' "$file" | while IFS= read -r riga; do
    esito "pluginval 10, $titolo, avviso" "\`$riga\`"
    echo "::warning::pluginval $titolo su $etichetta: $riga"
  done
  [ $c = 0 ] && grep -q '^SUCCESS' "$file" && ! grep -q 'FAILED' "$file" && avvisi_regolari "$titolo" "$file"
}
if prova_pluginval VST3 "$ris/pluginval_vst3_$etichetta.txt" --skip-gui-tests --validate "$vst"; then esito "pluginval 10, VST3" "superata"; else fallita "pluginval 10, VST3"; fi
if prova_pluginval AU "$ris/pluginval_au_$etichetta.txt" --skip-gui-tests --validate "$au"; then esito "pluginval 10, AU" "superata"; else fallita "pluginval 10, AU"; fi
# Con la finestra: dipende da cio' che la macchina permette, quindi il risultato e' solo informativo.
if prova_pluginval finestra "$ris/pluginval_vst3_finestra_$etichetta.txt" --validate "$vst"; then
  esito "pluginval 10, VST3 con finestra (informativa)" "superata"
else
  esito "pluginval 10, VST3 con finestra (informativa)" "NON superata, da leggere nei risultati"
  echo "::warning::pluginval con finestra non superato su $etichetta: leggere pluginval_vst3_finestra_$etichetta.txt"
fi
printf '\n' >> "$riepilogo"
exit $male
