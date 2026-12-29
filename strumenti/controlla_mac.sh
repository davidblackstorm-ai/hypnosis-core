#!/bin/bash
# Controlla i tre prodotti macOS: architetture, versione minima, librerie, codici AU, firma ad-hoc.
#   bash strumenti/controlla_mac.sh <cartella con VST3, AU e app> <versione minima attesa per Intel>
set -u
dove=$1; minimo=$2
male=0
errore() { echo "::error::$1"; male=1; }
# Versione minima scritta nel binario per una architettura (comando LC_VERSION_MIN_MACOSX o LC_BUILD_VERSION).
versione_minima() {
  otool -arch "$1" -l "$2" | awk '/LC_VERSION_MIN_MACOSX/ {v = 1} v && $1 == "version" && r == "" {r = $2} $1 == "minos" && r == "" {r = $2} END {print r}'
}
for nome in "HYPNOSIS CORE.vst3" "HYPNOSIS CORE.component" "HYPNOSIS CORE.app"; do
  p="$dove/$nome"; exe="$p/Contents/MacOS/HYPNOSIS CORE"
  if [ ! -f "$exe" ]; then errore "manca $nome"; continue; fi
  arch=$(lipo -archs "$exe")
  echo "$nome: architetture $arch"
  for a in x86_64 arm64; do
    case " $arch " in *" $a "*) ;; *) errore "$nome: manca $a"; continue ;; esac
    v=$(versione_minima "$a" "$exe")
    echo "  $a: minimo macOS $v"
    [ -n "$v" ] || errore "$nome: versione minima $a non trovata"
    [ "$a" != x86_64 ] || [ "$v" = "$minimo" ] || errore "$nome: minimo Intel $v invece di $minimo"
    [ "$a" != arm64 ] || [ "$v" = "11.0" ] || echo "::warning::$nome: minimo Apple Silicon $v (atteso 11.0, il primo macOS per Apple Silicon)"
  done
  [ "$(printf '%s\n' $arch | wc -l | tr -d ' ')" = 2 ] || errore "$nome: architetture inattese ($arch)"
  # Solo librerie di sistema: il plugin non deve cercare niente nel computer di chi lo ha compilato.
  estranee=$(otool -L "$exe" | grep '^[[:space:]]' | awk '{print $1}' | grep -v -E '^(/System/Library/|/usr/lib/|@rpath/HYPNOSIS CORE|@rpath/HYPNOSIS$)' | sort -u)
  [ -z "$estranee" ] || errore "$nome: librerie non di sistema: $estranee"
  codesign --verify --deep --strict --verbose=2 "$p" || errore "$nome: firma non valida"
  firma=$(codesign -dv "$p" 2>&1)
  case "$firma" in *"Signature=adhoc"*) echo "  firma ad-hoc, come dichiarato" ;; *) errore "$nome: firma diversa da ad-hoc" ;; esac
done
plist="$dove/HYPNOSIS CORE.component/Contents/Info.plist"
for coppia in type=aufx subtype=Hypc manufacturer=Vltm; do
  chiave=${coppia%%=*}; atteso=${coppia#*=}
  vero=$(/usr/libexec/PlistBuddy -c "Print :AudioComponents:0:$chiave" "$plist" 2>/dev/null)
  echo "AU $chiave: $vero"
  [ "$vero" = "$atteso" ] || errore "AU: $chiave e' '$vero' invece di '$atteso'"
done
/usr/libexec/PlistBuddy -c "Print :NSMicrophoneUsageDescription" "$dove/HYPNOSIS CORE.app/Contents/Info.plist" >/dev/null 2>&1 \
  || errore "app: manca NSMicrophoneUsageDescription, macOS la chiuderebbe quando apre l'ingresso audio"
exit $male
