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
curl --fail --silent --show-error --location --proto '=https' --retry 3 -o "$lavoro/pluginval.zip" \
  "https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_VERSIONE/pluginval_macOS.zip" || { fallita "scaricamento di pluginval"; exit 1; }
echo "$PLUGINVAL_SHA256  $lavoro/pluginval.zip" | shasum -a 256 -c - || { fallita "somma SHA-256 di pluginval"; exit 1; }
ditto -x -k "$lavoro/pluginval.zip" "$lavoro"
pv="$lavoro/pluginval.app/Contents/MacOS/pluginval"
prova_pluginval() {   # titolo, file, opzioni...
  local file=$2; shift 2
  "$pv" --strictness-level 10 --validate-in-process --timeout-ms 600000 "$@" > "$file" 2>&1
  local c=$?
  cat "$file"
  [ $c = 0 ] && grep -q '^SUCCESS' "$file" && ! grep -q -E 'FAILED|!!!' "$file"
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
