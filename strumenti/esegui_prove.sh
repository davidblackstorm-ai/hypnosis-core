#!/bin/bash
# Esegue i programmi di prova uno alla volta e prepara il riepilogo.
#   bash strumenti/esegui_prove.sh <etichetta> <cartella risultati> NOME=eseguibile [NOME=eseguibile ...]
# Le soglie stanno nei programmi di prova e qui non si toccano. Una prova che misura il TEMPO del processore
# su una macchina condivisa puo' fallire senza un difetto: resta visibile nel riepilogo come AVVISO, ma da
# sola non ferma il lavoro. Qualsiasi altra prova fallita, un blocco o un'uscita anomala fermano il lavoro.
# Va avviato dalla cartella principale del progetto. Compatibile con la bash 3.2 di macOS.
set -u
[ $# -ge 3 ] || { echo "uso: $0 <etichetta> <cartella risultati> NOME=eseguibile ..."; exit 2; }
etichetta=$1; dove=$2; shift 2
mkdir -p "$dove"
riepilogo=${GITHUB_STEP_SUMMARY:-$dove/riepilogo_$etichetta.md}
scrivi() { printf '%s\n' "$*" >> "$riepilogo"; }

# Solo righe che misurano il tempo del processore.
tempi='(di un core \(limite|di un core con musica,|di un core in tutto, limite 80|finestra ridotta: |computer in difficolta)'

scrivi "### Prove su $etichetta"
scrivi ""
scrivi "| Prova | Esito | Superate | Fallite | Avvisi CPU |"
scrivi "|---|---|---|---|---|"
fermo=0
dettagli="$dove/dettagli_$etichetta.txt"
: > "$dettagli"
for coppia in "$@"; do
  nome=${coppia%%=*}; exe=${coppia#*=}
  file="$dove/${nome}_$etichetta.txt"
  echo "== $nome ($etichetta)"
  if [ ! -x "$exe" ]; then
    echo "::error::manca il programma di prova $nome"
    scrivi "| $nome | **MANCA** | 0 | 0 | 0 |"
    fermo=1
    continue
  fi
  case "$exe" in /*) ;; *) exe="./$exe" ;; esac
  "$exe" > "$file" 2>&1
  codice=$?
  echo "CODICE: $codice" >> "$file"
  buone=$(grep -a -c '^ok ' "$file")
  cattive=$(grep -a -c '^FALLITA' "$file")
  cpu=$(grep -a '^FALLITA' "$file" | grep -a -c -E "$tempi")
  esito="superata"
  if ! grep -a -q '^ESITO: ' "$file" || [ "$codice" -gt 1 ]; then
    esito="**INTERROTTA (codice $codice)**"; fermo=1
    echo "::error::$nome su $etichetta: programma interrotto, codice $codice"
  elif [ "$cattive" -gt "$cpu" ]; then
    esito="**FALLITA**"; fermo=1
    echo "::error::$nome su $etichetta: $((cattive - cpu)) prove fallite"
  elif [ "$cpu" -gt 0 ]; then
    esito="superata, con avvisi CPU"
    echo "::warning::$nome su $etichetta: $cpu misure di CPU oltre il limite su macchina condivisa"
  elif [ "$codice" -ne 0 ] || [ "$buone" -eq 0 ]; then
    esito="**ESITO INCOERENTE (codice $codice)**"; fermo=1
    echo "::error::$nome su $etichetta: codice $codice senza prove fallite"
  fi
  scrivi "| $nome | $esito | $buone | $cattive | $cpu |"
  grep -a '^FALLITA' "$file" | sed "s/^/$nome: /" >> "$dettagli"
  cat "$file"
done
scrivi ""
if [ -s "$dettagli" ]; then
  scrivi "Righe fallite, comprese quelle di CPU (soglie originali):"
  scrivi ""
  scrivi '```'
  cat "$dettagli" >> "$riepilogo"
  scrivi '```'
  scrivi ""
fi
scrivi "Le misure di CPU sono indicative: la macchina e' condivisa. Tutte le righe sono nei file dei risultati."
if grep -q 'task_info' Tests/PluginTests.cpp 2>/dev/null && grep -q 'task_info' Tests/GraficaTests.cpp 2>/dev/null; then :; else
  scrivi ""
  scrivi "**Non misurato su Mac:** la memoria del processo (righe \"20 istanze\", \"un'ora di audio\", \"50 aperture\"): su macOS il programma di prova restituisce sempre 0 MB. La memoria audio per istanza e' invece misurata."
fi
scrivi ""
exit $fermo
