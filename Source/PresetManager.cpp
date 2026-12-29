//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PresetManager.cpp
//==============================================================================
#include "PresetManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hypnosis
{
namespace
{
constexpr const char* intestazionePreset = "HYPNOSIS CORE PRESET";
constexpr const char* intestazioneStato = "HYPNOSIS CORE STATE";
constexpr int versioneFormato = 1;

//--- preset di fabbrica ------------------------------------------------------------
struct Fabbrica
{
    const char* banco;
    const char* nome;
    float hyp, rate, pitch, fase;
    int caos;
    float mix, taglio, filtro, gradi;
    int aggancio;
    float duck;
    int cavita, modello;
    float tension, uscita;
};

// Il primo coincide con i valori iniziali del plugin. "uscita" e' tarata con le prove (volume come l'originale).
constexpr Fabbrica fabbrica[] = {
//    banco           nome                   hyp    rate   pitch  fase caos mix    taglio  filtro  gradi   agg duck  cav mod tension uscita
    { "GROUND STATE", "SLOW TIDE",           0.35f, 0.50f, 1.00f, 1.00f, 0, 0.35f, 180.0f, 130.0f, 0.0f,   1, 0.80f, 0, 0, 0.150f, 0.0f },
    { "GROUND STATE", "QUIET PRESSURE",      0.02f, 0.25f, 0.60f, 0.60f, 0, 0.36f, 120.0f, 60.0f,  0.0f,   1, 0.80f, 0, 0, 0.000f, -0.1f },
    { "GROUND STATE", "LOW LANTERN",         0.17f, 0.35f, 0.40f, 1.00f, 0, 0.48f, 150.0f, 100.0f, 120.0f, 0, 0.40f, 1, 0, 0.000f, -0.8f },
    { "GROUND STATE", "SOFT MACHINERY",      0.45f, 0.90f, 0.80f, 0.50f, 0, 0.35f, 240.0f, 260.0f, 45.0f,  1, 0.55f, 0, 0, 0.300f, -0.7f },
    { "GROUND STATE", "CLEAN BASEMENT",      0.00f, 0.50f, 1.00f, 1.00f, 0, 0.88f, 210.0f, 235.0f, 90.0f,  0, 0.90f, 0, 0, 0.000f, -0.8f },
    { "GROUND STATE", "BREATHING WALL",      0.85f, 0.25f, 1.00f, 0.30f, 0, 0.55f, 120.0f, 85.0f,  225.0f, 1, 0.65f, 1, 0, 0.130f, -0.3f },
    { "GROUND STATE", "PAPER MOON",          0.39f, 1.00f, 0.20f, 1.00f, 0, 0.00f, 240.0f, 140.0f, 0.0f,   0, 0.00f, 0, 0, 0.000f, 0.0f },
    { "GROUND STATE", "LONG CORRIDOR",       0.18f, 0.20f, 1.00f, 0.80f, 0, 0.54f, 285.0f, 355.0f, 0.0f,   1, 0.79f, 1, 0, 0.790f, -1.5f },

    { "CATACOMBS",    "DEEP BUNKER RUMBLE",  0.68f, 1.42f, 1.00f, 1.00f, 0, 0.65f, 165.0f, 90.0f,  30.0f,   1, 0.82f, 1, 2, 0.724f, -2.4f },
    { "CATACOMBS",    "BLACK CISTERN",       0.50f, 0.20f, 0.80f, 1.00f, 0, 1.00f, 120.0f, 95.0f,  0.0f,   1, 0.09f, 1, 2, 0.270f, -3.2f },
    { "CATACOMBS",    "VAULT NINE",          0.30f, 0.40f, 1.00f, 0.60f, 0, 0.80f, 180.0f, 85.0f,  90.0f,  0, 0.95f, 1, 0, 0.530f, -0.9f },
    { "CATACOMBS",    "IRON SLEEP",          0.45f, 0.15f, 0.50f, 1.00f, 0, 0.97f, 220.0f, 205.0f, 0.0f,   1, 1.00f, 1, 1, 0.530f, -2.3f },
    { "CATACOMBS",    "COLD STAIRWELL",      0.84f, 0.60f, 1.00f, 1.00f, 1, 0.55f, 300.0f, 400.0f, 135.0f, 0, 0.34f, 1, 1, 0.260f, -1.2f },
    { "CATACOMBS",    "BURIED ENGINE",       0.31f, 0.75f, 0.30f, 0.90f, 0, 0.81f, 120.0f, 70.0f,  0.0f,   1, 0.42f, 0, 0, 1.000f, -0.8f },
    { "CATACOMBS",    "NO DAYLIGHT",         0.84f, 0.30f, 1.00f, 1.00f, 1, 0.72f, 175.0f, 70.0f,  305.0f,  1, 0.08f, 1, 2, 0.350f, -1.5f },
    { "CATACOMBS",    "TOMB SIGNAL",         0.28f, 0.10f, 0.00f, 1.00f, 0, 1.00f, 200.0f, 130.0f, 135.0f, 0, 0.53f, 1, 0, 0.000f, -3.0f },

    { "SPIRALS",      "ENDLESS STAIR",       0.92f, 1.00f, 1.00f, 1.00f, 0, 0.61f, 205.0f, 185.0f, 0.0f,   1, 0.98f, 1, 0, 0.690f, -1.5f },
    { "SPIRALS",      "THIRD EYELID",        1.00f, 0.50f, 0.50f, 1.00f, 1, 0.06f, 300.0f, 220.0f, 0.0f,   1, 0.36f, 1, 1, 0.090f, 0.1f },
    { "SPIRALS",      "SLOW ORBIT",          1.00f, 0.12f, 1.00f, 1.00f, 0, 0.68f, 220.0f, 105.0f, 0.0f,   1, 0.00f, 0, 0, 0.000f, -1.7f },
    { "SPIRALS",      "MERCURY THOUGHT",     0.71f, 2.00f, 1.00f, 0.40f, 1, 0.33f, 275.0f, 235.0f, 180.0f, 0, 0.59f, 1, 1, 0.230f, -0.5f },
    { "SPIRALS",      "GLASS PENDULUM",      0.72f, 1.50f, 0.00f, 1.00f, 0, 0.16f, 300.0f, 400.0f, 90.0f,  0, 0.87f, 1, 1, 0.000f, 0.1f },
    { "SPIRALS",      "VERTIGO ROOM",        0.67f, 3.00f, 1.00f, 1.00f, 1, 0.31f, 125.0f, 100.0f, 90.0f,  0, 0.14f, 1, 0, 0.490f, -0.4f },
    { "SPIRALS",      "WARM DELIRIUM",       0.93f, 0.70f, 1.00f, 0.20f, 0, 0.74f, 210.0f, 110.0f, 135.0f, 0, 0.46f, 0, 0, 0.830f, -1.5f },
    { "SPIRALS",      "SLEEPWALKER",         0.81f, 0.35f, 0.80f, 0.80f, 0, 0.20f, 270.0f, 250.0f, 0.0f,   1, 0.91f, 0, 0, 0.720f, -0.5f },

    { "IGNITION",     "RED HORIZON",         0.38f, 1.00f, 0.80f, 0.80f, 0, 0.46f, 180.0f, 160.0f, 0.0f,   1, 0.85f, 0, 0, 0.700f, -0.9f },
    { "IGNITION",     "LAST ASCENT",         0.49f, 2.00f, 1.00f, 1.00f, 0, 0.44f, 165.0f, 185.0f, 0.0f,   1, 0.70f, 0, 0, 1.000f, -1.0f },
    { "IGNITION",     "PRESSURE DOOR",       0.04f, 1.00f, 0.50f, 0.50f, 0, 0.90f, 165.0f, 140.0f, 0.0f,   1, 0.80f, 1, 1, 0.900f, -2.0f },
    { "IGNITION",     "SIREN FIELD",         0.79f, 4.00f, 1.00f, 1.00f, 1, 0.13f, 255.0f, 300.0f, 0.0f,   1, 0.85f, 0, 0, 1.000f, -0.5f },
    { "IGNITION",     "MOLTEN CEILING",      0.18f, 0.50f, 0.30f, 1.00f, 0, 1.00f, 300.0f, 400.0f, 0.0f,   1, 0.51f, 1, 1, 0.980f, -3.0f },
    { "IGNITION",     "STAMPEDE",            0.21f, 0.50f, 1.00f, 1.00f, 0, 1.00f, 195.0f, 115.0f, 0.0f,   1, 1.00f, 0, 0, 0.520f, -1.7f },
    { "IGNITION",     "WHITE KNUCKLES",      0.63f, 2.50f, 0.60f, 1.00f, 0, 0.64f, 300.0f, 400.0f, 0.0f,   1, 0.47f, 0, 0, 1.000f, -1.5f },
    { "IGNITION",     "FINAL DESCENT",       0.58f, 0.25f, 1.00f, 1.00f, 0, 0.90f, 150.0f, 155.0f, 180.0f, 0, 0.40f, 1, 2, 0.890f, -3.1f },

    { "FOUNDRY",      "ANVIL CHOIR",         0.15f, 0.50f, 0.50f, 0.50f, 0, 0.77f, 300.0f, 400.0f, 180.0f, 0, 0.91f, 1, 1, 0.130f, -1.5f },
    { "FOUNDRY",      "CONCRETE LUNG",       0.56f, 0.25f, 0.80f, 0.80f, 0, 0.87f, 185.0f, 130.0f, 0.0f,   1, 0.18f, 1, 0, 0.000f, -3.6f },
    { "FOUNDRY",      "TURBINE HALL",        0.61f, 2.00f, 0.90f, 0.30f, 0, 0.84f, 285.0f, 210.0f, 0.0f,   1, 0.19f, 1, 1, 0.770f, -3.4f },
    { "FOUNDRY",      "RUST CATHEDRAL",      0.45f, 0.40f, 1.00f, 1.00f, 1, 0.83f, 250.0f, 260.0f, 90.0f,  0, 0.00f, 1, 1, 0.560f, -3.0f },
    { "FOUNDRY",      "PISTON GHOST",        0.07f, 0.50f, 1.00f, 1.00f, 0, 0.53f, 220.0f, 145.0f, 180.0f, 0, 0.97f, 1, 0, 0.210f, -1.0f },
    { "FOUNDRY",      "SLAG RIVER",          0.35f, 0.60f, 0.70f, 0.70f, 0, 1.00f, 300.0f, 400.0f, 0.0f,   1, 0.70f, 0, 0, 0.150f, -2.7f },
    { "FOUNDRY",      "HOLLOW GIRDER",       0.49f, 1.20f, 0.40f, 1.00f, 0, 0.47f, 300.0f, 400.0f, 200.0f, 0, 0.23f, 1, 0, 0.180f, -1.6f },
    { "FOUNDRY",      "DEAD REACTOR",        0.57f, 0.15f, 0.20f, 0.60f, 1, 1.00f, 210.0f, 120.0f, 90.0f,  0, 0.86f, 1, 2, 0.840f, -2.4f },

    { "NIGHT SHIFT",  "SUB HAZE",            0.20f, 0.50f, 1.00f, 1.00f, 0, 0.80f, 130.0f, 60.0f,  75.0f,   1, 0.03f, 0, 0, 0.000f, -0.8f },
    { "NIGHT SHIFT",  "COUNTERWEIGHT",       0.20f, 0.50f, 0.60f, 0.60f, 0, 0.80f, 170.0f, 115.0f, 90.0f,  1, 0.30f, 0, 0, 0.100f, -1.6f },
    { "NIGHT SHIFT",  "NO MERCY PUMP",       0.30f, 1.00f, 0.70f, 0.70f, 0, 1.00f, 215.0f, 190.0f, 0.0f,   1, 1.00f, 1, 2, 0.350f, -2.8f },
    { "NIGHT SHIFT",  "OPEN THROTTLE",       0.23f, 0.50f, 0.50f, 0.50f, 0, 0.54f, 240.0f, 190.0f, 90.0f,  0, 0.05f, 0, 0, 0.260f, -0.9f },
    { "NIGHT SHIFT",  "ECHO TUNNEL",         0.14f, 0.50f, 0.50f, 1.00f, 0, 0.29f, 155.0f, 95.0f,  0.0f,   1, 0.06f, 0, 0, 0.720f, -0.6f },
    { "NIGHT SHIFT",  "TENSION WIRE",        0.00f, 0.50f, 1.00f, 1.00f, 0, 0.00f, 210.0f, 160.0f, 0.0f,   0, 0.00f, 0, 0, 0.650f, -0.2f },
    { "NIGHT SHIFT",  "FEVER CLOCK",         1.00f, 5.00f, 0.70f, 1.00f, 0, 0.45f, 220.0f, 230.0f, 0.0f,   1, 0.35f, 1, 1, 0.200f, -1.1f },
    { "NIGHT SHIFT",  "STATIC PRAYER",       1.00f, 0.10f, 1.00f, 1.00f, 1, 0.74f, 155.0f, 105.0f, 0.0f,   1, 0.00f, 1, 2, 0.770f, -3.0f },
};
constexpr int quantiFabbrica = static_cast<int> (sizeof (fabbrica) / sizeof (fabbrica[0]));

PresetManager::Valori valoriIniziali()
{
    PresetManager::Valori v {};
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = par::voci[i].iniziale;
    return v;
}

//--- formato di testo comune a preset e stato --------------------------------------
struct Documento
{
    int versione = 0;
    bool completo = false, haPreset = false, diFabbrica = false;
    int riconosciuti = 0, rovinati = 0;
    juce::String nome;
    PresetManager::Valori valori = valoriIniziali(), riferimento = valoriIniziali();
};

juce::String numero (float v)
{
    return juce::String (static_cast<double> (v), std::abs (v) < 10.0f ? 6 : 4);     // punto decimale in ogni lingua
}

bool leggiNumero (const juce::String& t, std::size_t i, float& v)
{
    if (t.isEmpty() || t.length() > 32 || ! t.containsOnly ("0123456789.+-eE") || ! t.containsAnyOf ("0123456789"))
        return false;
    const double d = t.getDoubleValue();
    if (! std::isfinite (d))
        return false;
    const auto& voce = par::voci[i];
    const double lim = std::min (static_cast<double> (voce.massimo), std::max (static_cast<double> (voce.minimo), d));
    const bool intero = voce.tipo == par::Tipo::interruttore || voce.tipo == par::Tipo::scelta;
    v = static_cast<float> (intero ? std::round (lim) : lim);
    return true;
}

enum class Lettura { buona, estranea, rovinata };

Lettura analizza (const void* dati, std::size_t byte, const char* intestazione, Documento& d)
{
    const auto* testo = static_cast<const char*> (dati);
    if (testo == nullptr || byte == 0 || byte > static_cast<std::size_t> (PresetManager::fileMassimo))
        return Lettura::estranea;
    if (byte >= 3 && std::memcmp (testo, "\xef\xbb\xbf", 3) == 0)
    {
        testo += 3;
        byte -= 3;
    }
    const std::size_t lunga = std::strlen (intestazione);
    if (byte < lunga || std::memcmp (testo, intestazione, lunga) != 0)
        return Lettura::estranea;
    if (std::memchr (testo, 0, byte) != nullptr || ! juce::CharPointer_UTF8::isValidString (testo, static_cast<int> (byte)))
        return Lettura::rovinata;

    const auto righe = juce::StringArray::fromLines (juce::String::fromUTF8 (testo, static_cast<int> (byte)));
    if (righe[0].trimEnd() != intestazione)
        return Lettura::estranea;

    for (int r = 1; r < righe.size(); ++r)
    {
        const juce::String chiave = righe[r].upToFirstOccurrenceOf ("=", false, false).trim();
        const juce::String valore = righe[r].fromFirstOccurrenceOf ("=", false, false).trim();
        if (chiave == "end")                 { d.completo = true; break; }
        if (chiave == "version")             d.versione = valore.length() < 9 ? valore.getIntValue() : -1;
        else if (chiave == "name")         { d.nome = valore.substring (0, 200); d.haPreset = true; }
        else if (chiave == "factory")        d.diFabbrica = valore == "1";
        else if (chiave.startsWith ("p.") || chiave.startsWith ("r."))
        {
            const juce::String id = chiave.substring (2);
            for (std::size_t i = 0; i < par::voci.size(); ++i)
            {
                if (id != par::voci[i].id)
                    continue;
                const bool ok = leggiNumero (valore, i, (chiave[0] == 'p' ? d.valori : d.riferimento)[i]);
                ++(ok ? d.riconosciuti : d.rovinati);
            }
        }
    }
    return Lettura::buona;
}

juce::String scriviPreset (const juce::String& nome, const PresetManager::Valori& v)
{
    juce::String t;
    t << intestazionePreset << "\nversion=" << versioneFormato << "\nname=" << nome << "\n";
    for (std::size_t i = 0; i < v.size(); ++i)
        if (par::voci[i].nelPreset)
            t << "p." << par::voci[i].id << "=" << numero (v[i]) << "\n";
    return t << "end\n";
}

PresetManager::Risultato fatto (const juce::String& nome)       { return { PresetManager::Esito::fatto, {}, nome }; }
PresetManager::Risultato errore (const char* messaggio)         { return { PresetManager::Esito::errore, messaggio, {} }; }

/** Legge e controlla un file di preset. Restituisce il messaggio d'errore, vuoto se buono. */
const char* leggiFile (const juce::File& f, Documento& d)
{
    if (! f.existsAsFile())
        return "Preset file not found.";
    if (f.getSize() > PresetManager::fileMassimo)
        return "This file is too large to be a HYPNOSIS CORE preset.";
    juce::MemoryBlock dati;
    {
        juce::FileInputStream in (f);
        if (! in.openedOk())
            return "The preset file cannot be opened.";
        in.readIntoMemoryBlock (dati, PresetManager::fileMassimo + 1);
    }
    switch (analizza (dati.getData(), dati.getSize(), intestazionePreset, d))
    {
        case Lettura::estranea:  return "This is not a HYPNOSIS CORE preset.";
        case Lettura::rovinata:  return "The preset file is damaged.";
        case Lettura::buona:     break;
    }
    if (d.versione > versioneFormato)
        return "This preset was made with a newer version of HYPNOSIS CORE. Please update the plugin.";
    if (d.versione < 1 || ! d.completo || d.rovinati > 0 || d.riconosciuti == 0)
        return "The preset file is damaged or incomplete.";
    return "";
}

/** Prima un file di appoggio nella stessa cartella, poi lo scambio: un'interruzione non rovina il vecchio. */
bool scriviSicuro (const juce::File& destinazione, const juce::String& testo)
{
    if (destinazione.existsAsFile() && ! destinazione.hasWriteAccess())
        return false;                   // su Mac lo scambio sovrascriverebbe anche un file di sola lettura
    const juce::File appoggio = destinazione.getSiblingFile (destinazione.getFileName() + ".tmp");
    bool ok = false;
    {
        juce::FileOutputStream out (appoggio);
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            const auto n = testo.getNumBytesAsUTF8();
            ok = out.write (testo.toRawUTF8(), n);
            out.flush();
            ok = ok && out.getStatus().wasOk();
        }
    }
    ok = ok && appoggio.replaceFileIn (destinazione);
    if (! ok)
        appoggio.deleteFile();
    return ok;
}
} // namespace

//==============================================================================
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& parametri, const juce::File& cartella)
    : apvts (parametri), cartellaUtente (cartella)
{
    for (std::size_t i = 0; i < parametro.size(); ++i)
    {
        parametro[i] = apvts.getParameter (par::voci[i].id);
        jassert (parametro[i] != nullptr);
    }
    nomeCorrente = fabbrica[0].nome;
    riferimento = getFactoryValues (0);
}

juce::File PresetManager::cartellaStandard()
{
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Audio/Presets/VOLT MACHYNE/HYPNOSIS CORE");      // base = ~/Library
   #else
    return base.getChildFile ("VOLT MACHYNE").getChildFile ("HYPNOSIS CORE").getChildFile ("Presets");
   #endif
}

//--- fabbrica --------------------------------------------------------------------
int PresetManager::getNumFactoryPresets() noexcept { return quantiFabbrica; }

PresetManager::Info PresetManager::getFactoryInfo (int indice)
{
    if (indice < 0 || indice >= quantiFabbrica)
        return {};
    return { fabbrica[indice].nome, fabbrica[indice].banco, true };
}

PresetManager::Valori PresetManager::getFactoryValues (int indice)
{
    Valori v = valoriIniziali();
    if (indice < 0 || indice >= quantiFabbrica)
        return v;
    const Fabbrica& f = fabbrica[indice];
    v[par::hypnosis] = f.hyp;             v[par::hypnosisRate] = f.rate;
    v[par::pitchMod] = f.pitch;           v[par::phaseMod] = f.fase;
    v[par::chaosMode] = static_cast<float> (f.caos);
    v[par::hypnosisSync] = 1.0f;          // sempre agganciati al BPM del progetto
    v[par::rumbleMix] = f.mix;            v[par::rumbleCrossover] = f.taglio;
    v[par::rumbleCutoff] = f.filtro;      v[par::rumblePhase] = f.gradi;
    v[par::subPhaseLock] = static_cast<float> (f.aggancio);
    v[par::rumbleDuck] = f.duck;
    v[par::cavityOn] = static_cast<float> (f.cavita);
    v[par::cavityModel] = static_cast<float> (f.modello);
    v[par::tension] = f.tension;          v[par::outputGain] = f.uscita;
    return v;
}

//--- elenco ----------------------------------------------------------------------
void PresetManager::refreshUserPresets()
{
    std::vector<Personale> nuovi;
    if (cartellaUtente.isDirectory())
    {
        for (const auto& f : cartellaUtente.findChildFiles (juce::File::findFiles, false, juce::String ("*") + estensione))
        {
            if (f.getFileName().startsWithChar ('.') || ! f.hasFileExtension (estensione))
                continue;
            nuovi.push_back ({ f.getFileNameWithoutExtension(), f });
            if (static_cast<int> (nuovi.size()) >= personaliMassimi)
                break;
        }
        std::sort (nuovi.begin(), nuovi.end(), [] (const Personale& a, const Personale& b) { return a.nome.compareNatural (b.nome) < 0; });
    }
    const juce::ScopedLock l (blocco);
    personali = std::move (nuovi);
    letto = true;
    ++revisione;
}

bool PresetManager::elencoLetto()
{
    bool serve = false;
    {
        const juce::ScopedLock l (blocco);
        serve = ! letto;
    }
    if (serve)
        refreshUserPresets();
    return true;
}

int PresetManager::getNumPresets()
{
    elencoLetto();
    const juce::ScopedLock l (blocco);
    return quantiFabbrica + static_cast<int> (personali.size());
}

PresetManager::Info PresetManager::getPreset (int indice)
{
    if (indice < quantiFabbrica)
        return getFactoryInfo (indice);
    elencoLetto();
    const juce::ScopedLock l (blocco);
    const auto i = static_cast<std::size_t> (indice - quantiFabbrica);
    return i < personali.size() ? Info { personali[i].nome, bancoPersonale, false } : Info {};
}

juce::StringArray PresetManager::getBanks()
{
    juce::StringArray b;
    for (const auto& f : fabbrica)
        b.addIfNotAlreadyThere (f.banco);
    b.add (bancoPersonale);
    return b;
}

std::vector<int> PresetManager::getPresetsInBank (const juce::String& banco)
{
    std::vector<int> v;
    const int n = getNumPresets();
    for (int i = 0; i < n; ++i)
        if (getPreset (i).banco == banco)
            v.push_back (i);
    return v;
}

juce::File PresetManager::filePersonale (int indice)
{
    elencoLetto();
    const juce::ScopedLock l (blocco);
    const int i = indice - quantiFabbrica;
    return i >= 0 && i < static_cast<int> (personali.size()) ? personali[static_cast<std::size_t> (i)].file : juce::File();
}

//--- corrente --------------------------------------------------------------------
int PresetManager::getCurrentIndex()
{
    elencoLetto();
    const juce::ScopedLock l (blocco);
    if (correnteDiFabbrica)
    {
        for (int i = 0; i < quantiFabbrica; ++i)
            if (nomeCorrente == fabbrica[i].nome)
                return i;
        return -1;
    }
    for (std::size_t i = 0; i < personali.size(); ++i)
        if (personali[i].nome.equalsIgnoreCase (nomeCorrente))
            return quantiFabbrica + static_cast<int> (i);
    return -1;
}

juce::String PresetManager::getCurrentName() const
{
    const juce::ScopedLock l (blocco);
    return nomeCorrente;
}

bool PresetManager::isCurrentFactory() const
{
    const juce::ScopedLock l (blocco);
    return correnteDiFabbrica;
}

bool PresetManager::isModified() const
{
    const juce::ScopedLock l (blocco);
    for (std::size_t i = 0; i < parametro.size(); ++i)
        if (par::voci[i].nelPreset && std::abs (parametro[i]->getValue() - parametro[i]->convertTo0to1 (riferimento[i])) > 1.0e-4f)
            return true;
    return false;
}

void PresetManager::segnaCorrente (const juce::String& nome, bool diFabbrica, const Valori& v)
{
    const juce::ScopedLock l (blocco);
    nomeCorrente = nome;
    correnteDiFabbrica = diFabbrica;
    riferimento = v;
    ++revisione;
}

PresetManager::Valori PresetManager::valoriAttuali() const
{
    Valori v {};
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = parametro[i]->convertFrom0to1 (parametro[i]->getValue());
    return v;
}

void PresetManager::applica (const Valori& v, bool soloPreset, bool gesti)
{
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        if (soloPreset && ! par::voci[i].nelPreset)
            continue;
        auto& p = *parametro[i];
        const float nuovo = p.convertTo0to1 (juce::jlimit (par::voci[i].minimo, par::voci[i].massimo, v[i]));
        if (std::abs (nuovo - p.getValue()) <= 0.0f)
            continue;
        if (gesti)
            p.beginChangeGesture();
        p.setValueNotifyingHost (nuovo);
        if (gesti)
            p.endChangeGesture();
    }
}

PresetManager::Risultato PresetManager::loadPreset (int indice)
{
    if (indice >= 0 && indice < quantiFabbrica)
    {
        const Valori v = getFactoryValues (indice);
        applica (v, true, true);
        segnaCorrente (fabbrica[indice].nome, true, v);
        return fatto (fabbrica[indice].nome);
    }
    const juce::File f = filePersonale (indice);
    if (f == juce::File())
        return errore ("Preset not found.");
    Documento d;
    const char* messaggio = leggiFile (f, d);
    if (messaggio[0] != 0)
        return errore (messaggio);
    applica (d.valori, true, true);
    segnaCorrente (f.getFileNameWithoutExtension(), false, d.valori);
    return fatto (f.getFileNameWithoutExtension());
}

PresetManager::Risultato PresetManager::spostati (int passo)
{
    const int n = getNumPresets();
    int i = getCurrentIndex();
    if (i < 0)
        i = passo > 0 ? -1 : 0;
    Risultato r;
    for (int prova = 0; prova < n; ++prova)          // un file personale rovinato si salta
    {
        i = (i + passo + n) % n;
        r = loadPreset (i);
        if (r.ok())
            break;
    }
    return r;
}

//--- personali ---------------------------------------------------------------------
juce::String PresetManager::nomePulito (const juce::String& scritto)
{
    juce::String t;
    int quanti = 0;
    for (auto p = scritto.getCharPointer(); ! p.isEmpty() && quanti < 1000; ++quanti)
    {
        const juce::juce_wchar c = p.getAndAdvance();
        const auto u = static_cast<std::uint32_t> (c);
        const bool invisibile = u < 32 || (u >= 0x7f && u < 0xa0) || (u >= 0x200b && u <= 0x200f) || (u >= 0x2028 && u <= 0x202e)
                             || (u >= 0x2060 && u <= 0x206f) || u == 0xfeff || (u >= 0xd800 && u < 0xe000) || (u >= 0xfff0 && u <= 0xffff);
        if (invisibile)
            continue;
        t << juce::String::charToString (juce::String ("<>:\"/\\|?*").containsChar (c) ? static_cast<juce::juce_wchar> ('-') : c);
    }
    // Niente punto iniziale (file nascosto su Mac), niente punti o spazi finali (vietati su Windows).
    t = t.trimCharactersAtStart (". ").substring (0, nomeMassimo);
    while (t.getNumBytesAsUTF8() > 200)
        t = t.dropLastCharacters (1);
    t = t.trimCharactersAtEnd (". ");

    const juce::String primo = t.upToFirstOccurrenceOf (".", false, false).trim().toUpperCase();
    static const juce::StringArray riservati { "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$", "CLOCK$" };
    const bool porta = primo.length() == 4 && (primo.startsWith ("COM") || primo.startsWith ("LPT"))
                    && (juce::CharacterFunctions::isDigit (primo[3]) || primo[3] == 0xb9 || primo[3] == 0xb2 || primo[3] == 0xb3);
    if (porta || riservati.contains (primo))
        t = ("_" + t).substring (0, nomeMassimo);
    return t;
}

juce::File PresetManager::fileDi (const juce::String& nome) const
{
    return cartellaUtente.getChildFile (nome + estensione);
}

PresetManager::Risultato PresetManager::saveUserPreset (const juce::String& nome, bool sovrascrivi)
{
    const juce::String pulito = nomePulito (nome);
    if (pulito.isEmpty())
        return errore ("Please enter a valid preset name.");
    const juce::File f = fileDi (pulito);
    if (f.isDirectory())
        return errore ("This name cannot be used.");
    if (f.existsAsFile() && ! sovrascrivi)
        return { Esito::esisteGia, "A preset with this name already exists.", pulito };
    if (! cartellaUtente.isDirectory() && cartellaUtente.createDirectory().failed())
        return errore ("The preset folder cannot be created.");
    const Valori v = valoriAttuali();
    if (! scriviSicuro (f, scriviPreset (pulito, v)))
        return errore ("The preset could not be saved. Check free space and permissions.");
    segnaCorrente (pulito, false, v);
    refreshUserPresets();
    return fatto (pulito);
}

PresetManager::Risultato PresetManager::renameUserPreset (int indice, const juce::String& nuovoNome)
{
    if (indice < quantiFabbrica)
        return errore ("Factory presets cannot be renamed.");
    const juce::File vecchio = filePersonale (indice);
    const juce::String pulito = nomePulito (nuovoNome);
    if (vecchio == juce::File() || ! vecchio.existsAsFile())
        return errore ("Preset file not found.");
    if (pulito.isEmpty())
        return errore ("Please enter a valid preset name.");
    const juce::String nomeVecchio = vecchio.getFileNameWithoutExtension();
    if (pulito == nomeVecchio)
        return fatto (pulito);

    const juce::File nuovo = fileDi (pulito);
    if (nomeVecchio.equalsIgnoreCase (pulito))
    {
        // Cambiano solo maiuscole e minuscole: per il disco e' lo stesso file, si passa da un nome diverso.
        const juce::File ponte = vecchio.getSiblingFile (vecchio.getFileName() + ".tmp");
        if (! vecchio.moveFileTo (ponte))
            return errore ("The preset could not be renamed.");
        if (! ponte.moveFileTo (nuovo))
        {
            ponte.moveFileTo (vecchio);
            return errore ("The preset could not be renamed.");
        }
    }
    else
    {
        if (nuovo.exists())
            return { Esito::esisteGia, "A preset with this name already exists.", pulito };
        if (! vecchio.moveFileTo (nuovo))
            return errore ("The preset could not be renamed.");
    }
    {
        const juce::ScopedLock l (blocco);
        if (! correnteDiFabbrica && nomeCorrente.equalsIgnoreCase (nomeVecchio))
            nomeCorrente = pulito;
    }
    refreshUserPresets();
    return fatto (pulito);
}

PresetManager::Risultato PresetManager::deleteUserPreset (int indice)
{
    if (indice < quantiFabbrica)
        return errore ("Factory presets cannot be deleted.");
    const juce::File f = filePersonale (indice);
    if (f == juce::File())
        return errore ("Preset not found.");
    if (f.existsAsFile() && ! cestino (f))
        return errore ("The preset could not be moved to the Trash.");
    refreshUserPresets();
    return fatto (f.getFileNameWithoutExtension());
}

PresetManager::Risultato PresetManager::importPreset (const juce::File& file)
{
    Documento d;
    const char* messaggio = leggiFile (file, d);
    if (messaggio[0] != 0)
        return errore (messaggio);
    juce::String base = nomePulito (file.getFileNameWithoutExtension());
    if (base.isEmpty())
        base = "Imported";
    juce::File f = fileDi (base);
    if (file != f)
    {
        for (int n = 2; f.exists() && n < 1000; ++n)
            f = fileDi (nomePulito (base.substring (0, nomeMassimo - 5) + " " + juce::String (n)));
        if (f.exists())
            return errore ("Too many presets with the same name.");
        if (! cartellaUtente.isDirectory() && cartellaUtente.createDirectory().failed())
            return errore ("The preset folder cannot be created.");
        if (! scriviSicuro (f, scriviPreset (f.getFileNameWithoutExtension(), d.valori)))
            return errore ("The preset could not be saved. Check free space and permissions.");
    }
    refreshUserPresets();
    applica (d.valori, true, true);
    segnaCorrente (f.getFileNameWithoutExtension(), false, d.valori);
    return fatto (f.getFileNameWithoutExtension());
}

PresetManager::Risultato PresetManager::exportPreset (const juce::File& destinazione)
{
    if (destinazione == juce::File() || destinazione.isDirectory())
        return errore ("Please choose a file name.");
    const juce::File f = destinazione.hasFileExtension (estensione) ? destinazione
                       : destinazione.getSiblingFile (destinazione.getFileName() + estensione);
    const juce::String nome = f.getFileNameWithoutExtension();
    if (! scriviSicuro (f, scriviPreset (nome, valoriAttuali())))
        return errore ("The preset could not be exported. Check free space and permissions.");
    return fatto (nome);
}

//--- stato del progetto ----------------------------------------------------------------
juce::String PresetManager::creaStato() const
{
    const Valori v = valoriAttuali();
    juce::String t;
    t << intestazioneStato << "\nversion=" << versioneFormato << "\n";
    const juce::ScopedLock l (blocco);
    t << "name=" << nomeCorrente << "\nfactory=" << (correnteDiFabbrica ? 1 : 0) << "\n";
    for (std::size_t i = 0; i < v.size(); ++i)
        t << "p." << par::voci[i].id << "=" << numero (v[i]) << "\n";
    for (std::size_t i = 0; i < v.size(); ++i)
        if (par::voci[i].nelPreset)
            t << "r." << par::voci[i].id << "=" << numero (riferimento[i]) << "\n";
    return t << "end\n";
}

bool PresetManager::applicaStato (const void* dati, std::size_t byte)
{
    // Tollerante: vale tutto cio' che si legge, il resto torna al valore iniziale. Anche da versioni future.
    Documento d;
    if (analizza (dati, byte, intestazioneStato, d) != Lettura::buona || d.riconosciuti == 0)
        return false;
    applica (d.valori, false, false);
    // Il nome arriva da fuori: solo caratteri visibili e lunghezza ragionevole.
    const juce::String nome = d.haPreset ? nomePulito (d.nome) : juce::String();
    segnaCorrente (nome.isEmpty() ? juce::String ("UNTITLED") : nome, d.diFabbrica, d.haPreset ? d.riferimento : d.valori);
    return true;
}
} // namespace hypnosis
