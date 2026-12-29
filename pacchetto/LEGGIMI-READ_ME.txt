HYPNOSIS CORE per macOS / for macOS (beta) - VOLT MACHYNE
=========================================================

ITALIANO
--------
Requisiti: @REQUISITI_IT@
Versione beta: controllata in automatico, non ancora provata in Ableton Live e Logic Pro.

QUESTA VERSIONE NON E' FIRMATA CON UN CERTIFICATO APPLE E NON E' AUTENTICATA (NOTARIZZATA) DA APPLE.
Ha solo una firma "ad-hoc", che non dice chi l'ha creata. Per questo macOS al primo avvio la blocca.
Installala solo se l'hai scaricata dalla pagina ufficiale del progetto e se la somma SHA-256 dello zip
corrisponde a quella pubblicata. Per calcolarla, nel Terminale: shasum -a 256 <file.zip>

Installazione (per il tuo utente)
1. Chiudi la DAW.
2. Nel Finder: menu Vai > Vai alla cartella... e scrivi  ~/Library/Audio/Plug-Ins
3. Copia "HYPNOSIS CORE.vst3" nella cartella VST3 e "HYPNOSIS CORE.component" nella cartella Components.
   Se una cartella manca, creala con quel nome.
4. "HYPNOSIS CORE.app" e' il programma a se' stante: mettilo in Applicazioni solo se ti serve.

Primo avvio (indicazioni ufficiali di Apple)
1. Apri la DAW e cerca il plugin (oppure apri l'app). macOS mostra un avviso: chiudilo senza spostare
   il file nel Cestino.
2. Apri Impostazioni di Sistema > Privacy e sicurezza e scorri fino a Sicurezza.
3. Accanto al messaggio su HYPNOSIS CORE fai clic su "Apri comunque" (o prima su "Apri", se compare).
   Il pulsante resta disponibile per circa un'ora dopo il tentativo.
4. Conferma con la password del Mac. Poi riapri la DAW e fai ripetere la ricerca dei plugin.
VST3, AU e app sono tre file distinti: la conferma puo' essere chiesta per ognuno.
Non serve, e non va fatto, disattivare Gatekeeper o le protezioni del Mac. Apple avverte che
autorizzare software non verificato e' un rischio: se hai dubbi, non farlo.
Pagina Apple: https://support.apple.com/it-it/102445

Logic Pro: il plugin e' fra i normali effetti audio. In Logic il comando MIDI
non riceve note. Il sidechain audio e' previsto, ma non e' stato provato in Logic.

Disinstallazione: togli i file copiati. I preset personali sono in
~/Library/Audio/Presets/VOLT MACHYNE/HYPNOSIS CORE

ENGLISH
-------
Requirements: @REQUISITI_EN@
Beta version: checked automatically, not tested in Ableton Live or Logic Pro yet.

THIS BUILD IS NOT SIGNED WITH AN APPLE CERTIFICATE AND IS NOT NOTARISED BY APPLE.
It only has an "ad-hoc" signature, which does not identify who made it, so macOS blocks it the first
time. Install it only if you downloaded it from the official project page and the SHA-256 of the zip
matches the published one. To compute it, in Terminal: shasum -a 256 <file.zip>

Installation (for your user)
1. Quit your DAW.
2. In Finder: Go > Go to Folder... and type  ~/Library/Audio/Plug-Ins
3. Copy "HYPNOSIS CORE.vst3" to the VST3 folder and "HYPNOSIS CORE.component" to the Components folder.
   If a folder is missing, create it with that name.
4. "HYPNOSIS CORE.app" is the standalone program: put it in Applications only if you need it.

First launch (Apple's official steps)
1. Open your DAW and let it scan (or open the app). macOS shows a warning: close it without moving the
   file to the Trash.
2. Open System Settings > Privacy & Security and scroll down to Security.
3. Next to the message about HYPNOSIS CORE click "Open Anyway" (or "Open" first, if shown).
   The button stays available for about an hour after the attempt.
4. Confirm with your Mac password. Then reopen the DAW and rescan plugins.
VST3, AU and app are three separate files: you may be asked once for each.
You do not need to, and should not, turn off Gatekeeper or any Mac protection. Apple warns that
allowing unverified software is a risk: if in doubt, do not do it.
Apple page: https://support.apple.com/102445

Logic Pro: the plugin is among the normal audio effects. In Logic the MIDI
switch receives no notes. The audio sidechain is supported by design but has
not been tested in Logic.

Uninstall: remove the copied files. Your presets are in
~/Library/Audio/Presets/VOLT MACHYNE/HYPNOSIS CORE
