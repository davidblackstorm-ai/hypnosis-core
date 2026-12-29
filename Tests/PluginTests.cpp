//==============================================================================
//  HYPNOSIS CORE - prove del plugin completo: parametri, tempo, chiave, MIDI, A/B, preset, stato.
//  Programma da console, senza finestre, rete o registro di sistema. Scrive pochi file, solo in
//  build/tmp/prova_preset (si avvia dalla cartella del progetto), e li toglie uno per uno.
//  Con "--tara" stampa soltanto l'Output consigliato per ogni preset di fabbrica.
//  Con "--rumble" stampa soltanto il corpo aggiunto alla cassa, "--corpo" esegue solo le prove sul rumble (E035).
//  Con "--livelli" stampa soltanto il volume di ogni preset a -18, -6 e 0 dBFS.
//==============================================================================
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

#include <chrono>
#include <complex>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <thread>

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
 #include <psapi.h>
#elif JUCE_MAC
 #include <mach/mach.h>
#endif

//--- contatore di allocazioni del solo thread di prova ---------------------------
namespace { thread_local long allocazioni = 0; }
void* operator new (std::size_t n)
{
    ++allocazioni;
    if (void* p = std::malloc (n > 0 ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

namespace
{
using namespace hypnosis;
using Segnale = std::vector<float>;
using Sorgente = HypnosisCoreProcessor::SorgenteChiave;
constexpr double pi = base::pi;

//--- LIMITI, dichiarati prima delle misure ------------------------------------------
namespace limiti
{
constexpr double clickHf = -80.0;            // dBFS di picco sopra 5 kHz
constexpr double duckMinimo = 0.15, duckRipresa = 0.80;
constexpr double volumePreset = 1.5;         // dB, media dei tre materiali
constexpr double volumeMateriale = 3.0;      // dB, ogni materiale da solo
constexpr double piccoPreset = -0.1;         // dBFS con ingresso a -6 dBFS
constexpr double distanzaPreset = 3.0;       // dB, criterio fissato in E013 prima di misurare
constexpr double cpu48 = 3.5, cpuB = 0.05;   // % di un core
constexpr double ram48 = 2.0;                // MB per istanza
}

int superate = 0, fallite = 0;
void titolo (const char* t) { std::printf ("\n== %s\n", t); }
void prova (bool ok, const char* formato, ...)
{
    std::printf (ok ? "ok       " : "FALLITA  ");
    va_list a;
    va_start (a, formato);
    std::vprintf (formato, a);
    va_end (a);
    std::printf ("\n");
    ++(ok ? superate : fallite);
}
double dB (double v) { return 20.0 * std::log10 (std::max (std::abs (v), 1.0e-15)); }

struct Caso
{
    std::uint32_t s;
    explicit Caso (std::uint32_t seme) : s (seme) {}
    std::uint32_t intero() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uno() { return static_cast<float> (intero() >> 8) / 16777216.0f; }
    float bip() { return 2.0f * uno() - 1.0f; }
    int fino (int n) { return static_cast<int> (intero() % static_cast<std::uint32_t> (n)); }
};

//--- segnali ---------------------------------------------------------------------------
Segnale seno (double hz, double fs, double sec, double amp)
{
    Segnale x (static_cast<std::size_t> (fs * sec));
    for (std::size_t n = 0; n < x.size(); ++n)
        x[n] = static_cast<float> (amp * std::sin (2.0 * pi * hz * static_cast<double> (n) / fs));
    return x;
}
Segnale casse (double bpm, double tau, double fs, double sec, double amp = 0.8)
{
    Segnale x (static_cast<std::size_t> (fs * sec));
    double fase = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        const double t = std::fmod (static_cast<double> (n) / fs, 60.0 / bpm);
        fase = t < 0.5 / fs ? 0.0 : fase + 2.0 * pi * (50.0 + 190.0 * std::exp (-t / 0.025)) / fs;
        x[n] = static_cast<float> (amp * std::sin (fase) * std::exp (-t / tau) * std::min (1.0, t / 0.0005));
    }
    return x;
}
double picco (const Segnale& x, std::size_t da = 0)
{
    double p = 0.0;
    for (std::size_t i = da; i < x.size(); ++i) p = std::max (p, static_cast<double> (std::abs (x[i])));
    return p;
}
bool finiti (const Segnale& x) { for (float v : x) if (! base::finito (v)) return false; return true; }
bool identici (const Segnale& a, const Segnale& b, std::size_t da = 0)
{
    return a.size() == b.size() && std::memcmp (a.data() + da, b.data() + da, (a.size() - da) * sizeof (float)) == 0;
}
double piccoHf (const Segnale& x, double fs, double daSec)
{
    std::array<base::Svf, 4> s;
    std::array<base::SvfCoef, 4> c;
    const std::array<double, 4> k {{ 1.9615705608, 1.6629392246, 1.1111404660, 0.3901806440 }};
    for (std::size_t j = 0; j < 4; ++j) c[j].imposta (std::tan (pi * 5000.0 / fs), k[j]);
    double p = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        double v = static_cast<double> (x[n]);
        for (std::size_t j = 0; j < 4; ++j) { s[j].passo (v, c[j]); v = s[j].alto (v, c[j]); }
        if (static_cast<double> (n) > daSec * fs) p = std::max (p, std::abs (v));
    }
    return dB (p);
}

//--- host finto ----------------------------------------------------------------------------
juce::File cartellaProva() { return juce::File::getCurrentWorkingDirectory().getChildFile ("build/tmp/prova_preset"); }

struct Testina : juce::AudioPlayHead
{
    bool presente = true, conBpm = true, suona = true;
    double bpm = 138.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! presente) return {};
        PositionInfo p;
        if (conBpm) p.setBpm (bpm);
        p.setIsPlaying (suona);
        return p;
    }
};

struct Host
{
    HypnosisCoreProcessor p { cartellaProva() };
    Testina t;
    double fs;
    bool chiaveAttiva;
    int canaliChiave, nc;

    explicit Host (double frequenza = 48000.0, bool conChiave = false, int cChiave = 2, int canali = 2)
        : fs (frequenza), chiaveAttiva (conChiave), canaliChiave (cChiave), nc (canali)
    {
        p.setPlayHead (&t);
        p.enableAllBuses();
        forma (conChiave);
    }
    ~Host() { p.setPlayHead (nullptr); }

    bool forma (bool conChiave)
    {
        chiaveAttiva = conChiave;
        juce::AudioProcessor::BusesLayout l;
        const auto set = nc == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        l.inputBuses.add (set);
        l.inputBuses.add (! conChiave ? juce::AudioChannelSet::disabled()
                          : canaliChiave == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        l.outputBuses.add (set);
        const bool ok = p.setBusesLayout (l);
        p.setRateAndBufferSizeDetails (fs, 512);
        p.prepareToPlay (fs, 512);
        return ok;
    }
    void metti (std::size_t i, float v)
    {
        auto* q = p.apvts.getParameter (par::voci[i].id);
        q->setValueNotifyingHost (q->convertTo0to1 (v));
    }
    void metti (const PresetManager::Valori& v) { for (std::size_t i = 0; i < v.size(); ++i) metti (i, v[i]); }

    /** Elabora sul posto; "ogni" riceve la posizione e il blocco MIDI prima di ogni blocco. */
    template <typename F>
    void passa (Segnale& l, Segnale& r, const Segnale* chiave, int blocco, F&& ogni)
    {
        juce::MidiBuffer midi;
        for (std::size_t q = 0; q < l.size(); q += static_cast<std::size_t> (blocco))
        {
            const int n = static_cast<int> (std::min (l.size() - q, static_cast<std::size_t> (blocco)));
            midi.clear();
            ogni (q, midi);
            const int totale = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            juce::AudioBuffer<float> b (totale, n);
            b.clear();
            b.copyFrom (0, 0, l.data() + q, n);
            if (nc > 1) b.copyFrom (1, 0, r.data() + q, n);
            if (chiave != nullptr && chiaveAttiva)
                for (int c = nc; c < totale; ++c) b.copyFrom (c, 0, chiave->data() + q, n);
            const long prima = allocazioni;
            p.processBlock (b, midi);
            sporche += allocazioni - prima;
            midiUscito = midiUscito || ! midi.isEmpty();
            std::copy_n (b.getReadPointer (0), n, l.data() + q);
            if (nc > 1) std::copy_n (b.getReadPointer (1), n, r.data() + q);
        }
    }
    void passa (Segnale& l, Segnale& r, const Segnale* chiave = nullptr, int blocco = 256)
    {
        passa (l, r, chiave, blocco, [] (std::size_t, juce::MidiBuffer&) {});
    }
    long sporche = 0;
    bool midiUscito = false;
};

/** Solo rumble e ducking, gli altri stadi a zero. */
void soloRumble (Host& h, float duck = 1.0f)
{
    h.metti (par::hypnosis, 0.0f); h.metti (par::tension, 0.0f); h.metti (par::rumbleMix, 1.0f); h.metti (par::rumbleDuck, duck);
}

//==================================================================================
void parametri()
{
    titolo ("PARAMETRI");
    Host h;
    const auto& tutti = h.p.getParameters();
    prova (tutti.size() == static_cast<int> (par::quanti), "%d parametri, uno per ogni voce della tabella", tutti.size());

    bool unici = true, giusti = true;
    juce::Array<int> impronte;
    for (const auto& v : par::voci)
    {
        int im = 0;                                 // stessa formula del formato VST3 di JUCE
        for (const char* c = v.id; *c != 0; ++c) im = static_cast<int> (31u * static_cast<unsigned> (im) + static_cast<unsigned char> (*c));
        im &= 0x7fffffff;
        unici = unici && ! impronte.contains (im);
        impronte.add (im);
        auto* q = h.p.apvts.getParameter (v.id);
        giusti = giusti && q != nullptr && std::abs (q->convertFrom0to1 (q->getValue()) - v.iniziale) < 1.0e-3f
              && std::abs (q->convertFrom0to1 (0.0f) - v.minimo) < 1.0e-3f && std::abs (q->convertFrom0to1 (1.0f) - v.massimo) < 1.0e-3f;
    }
    prova (unici && giusti, "ID unici anche come numeri VST3; limiti e valori iniziali come in tabella");

    const auto scrive = [&] (std::size_t i, const char* t)
    {
        auto* q = h.p.apvts.getParameter (par::voci[i].id);
        return q->convertFrom0to1 (q->getValueForText (juce::String::fromUTF8 (t)));
    };
    const auto mostra = [&] (std::size_t i, float v) { h.metti (i, v); return h.p.apvts.getParameter (par::voci[i].id)->getCurrentValueAsText(); };
    const bool testi = mostra (par::tension, 0.724f) == "72.4 %" && mostra (par::hypnosis, 0.68f) == "68 %" && mostra (par::hypnosisRate, 1.42f) == "1.42 Hz"
                    && mostra (par::rumbleCrossover, 165.0f) == "165 Hz" && mostra (par::rumblePhase, 180.0f) == juce::String::fromUTF8 ("180\xc2\xb0")
                    && mostra (par::outputGain, -2.4f) == "-2.4 dB" && mostra (par::outputGain, 3.0f) == "+3.0 dB" && mostra (par::outputGain, -0.01f) == "0.0 dB"
                    && mostra (par::cavityModel, 2.0f) == "BUNKER" && mostra (par::scSource, 0.0f) == "AUTO";
    prova (testi, "testi con unita': 72.4 %%, 1.42 Hz, 165 Hz, 180 gradi, -2.4 dB, BUNKER");
    const bool lette = std::abs (scrive (par::tension, "72,4%") - 0.724f) < 1.0e-4f && std::abs (scrive (par::rumbleCutoff, "90") - 90.0f) < 0.01f
                    && std::abs (scrive (par::outputGain, " -2.4 dB ") + 2.4f) < 1.0e-3f && std::abs (scrive (par::rumblePhase, "999") - 360.0f) < 0.01f
                    && std::abs (scrive (par::hypnosisRate, "ciao") - 0.5f) < 1.0e-4f && std::abs (scrive (par::cavityModel, "STEEL") - 1.0f) < 0.01f;
    prova (lette, "valori scritti a mano: virgola, punto, unita', fuori limite e testo senza numeri");
    double scarto = 0.0;
    for (std::size_t i = 0; i < par::voci.size(); ++i)
        for (int k = 0; k <= 50; ++k)
        {
            if (par::voci[i].tipo == par::Tipo::interruttore || par::voci[i].tipo == par::Tipo::scelta) continue;
            auto* q = h.p.apvts.getParameter (par::voci[i].id);
            const float v = static_cast<float> (k) / 50.0f;
            const double u = static_cast<double> (q->convertFrom0to1 (q->getValueForText (q->getText (v, 0))) - q->convertFrom0to1 (v));
            const double passo = par::voci[i].tipo == par::Tipo::percento ? 0.0051 : par::voci[i].tipo == par::Tipo::percentoFine ? 0.00051
                               : par::voci[i].tipo == par::Tipo::decibel ? 0.051 : 0.51;
            scarto = std::max (scarto, std::abs (u) / passo);
        }
    prova (scarto <= 1.0, "testo -> valore -> testo: scarto massimo %.2f volte mezza cifra mostrata (limite 1)", scarto);

    prova (h.p.getBypassParameter() == h.p.apvts.getParameter ("bypass") && h.p.acceptsMidi() && ! h.p.producesMidi() && ! h.p.isMidiEffect(),
           "bypass dell'host = parametro A/B; accetta MIDI, non ne emette, resta un effetto audio");
    prova (h.p.getLatencySamples() == 0, "latenza dichiarata %d campioni", h.p.getLatencySamples());

    using S = juce::AudioChannelSet;
    const auto accetta = [&] (S in, S k, S out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in); l.inputBuses.add (k); l.outputBuses.add (out);
        return h.p.checkBusesLayoutSupported (l);
    };
    prova (accetta (S::mono(), S::disabled(), S::mono()) && accetta (S::stereo(), S::mono(), S::stereo()) && accetta (S::mono(), S::stereo(), S::mono())
               && accetta (S::stereo(), S::stereo(), S::stereo()) && ! accetta (S::mono(), S::disabled(), S::stereo())
               && ! accetta (S::create5point1(), S::disabled(), S::create5point1()) && h.p.getBus (true, 1)->getName() == "Sidechain",
           "mono e stereo, bus \"Sidechain\" assente, mono o stereo; altri formati rifiutati");
}

//==================================================================================
/** La stessa catena montata a mano: se il plugin da' gli stessi bit, ogni parametro arriva dove deve. */
void collegamenti()
{
    titolo ("OGNI PARAMETRO ARRIVA AL SUONO");
    const double fs = 48000.0;
    Caso caso (77);
    bool uguali = true;
    for (int giro = 0; giro < 12; ++giro)
    {
        Host h (fs);
        PresetManager::Valori v {};
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const auto& q = par::voci[i];
            v[i] = q.minimo + caso.uno() * (q.massimo - q.minimo);
            if (q.tipo == par::Tipo::interruttore || q.tipo == par::Tipo::scelta) v[i] = std::round (v[i]);
        }
        v[par::bypass] = v[par::midiTrigger] = v[par::scSource] = 0.0f;
        h.metti (v);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = h.p.apvts.getRawParameterValue (par::voci[i].id)->load();
        h.p.reset();
        Segnale l = casse (138, 0.12, fs, 1.5, 0.5), r = l;
        for (std::size_t i = 0; i < r.size(); ++i) r[i] = 0.7f * r[i] + 0.05f * caso.bip();
        Segnale a = l, b = r;
        h.passa (l, r, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { h.t.bpm = 120.0 + static_cast<double> (q / 9600); });

        HypnoticEngine e; RumbleShaper s; TensionMacro t; base::Morbido g { 1.0 };
        e.prepare (fs, 512); s.prepare (fs, 512); t.prepare (fs, 512); g.prepara (fs, 0.040);
        for (std::size_t q = 0; q < a.size(); q += 256)
        {
            const int n = static_cast<int> (std::min<std::size_t> (256, a.size() - q));
            const double bpm = 120.0 + static_cast<double> (q / 9600);
            const bool os = v[par::oversample4x] > 0.5f;
            e.setTempo (bpm); e.setSyncEnabled (v[par::hypnosisSync] > 0.5f); e.setRateHz (v[par::hypnosisRate]); e.setHypnosis (v[par::hypnosis]);
            e.setPitchMod (v[par::pitchMod]); e.setPhaseMod (v[par::phaseMod]); e.setChaosMode (v[par::chaosMode] > 0.5f); e.setOversampling (os);
            s.setMix (v[par::rumbleMix]); s.setCrossoverHz (v[par::rumbleCrossover]); s.setCutoffHz (v[par::rumbleCutoff]);
            s.setPhaseDegrees (v[par::rumblePhase]); s.setDucking (v[par::rumbleDuck]); s.setSubPhaseLock (v[par::subPhaseLock] > 0.5f);
            s.setCavity (v[par::cavityOn] > 0.5f, static_cast<RumbleShaper::CavityModel> (static_cast<int> (v[par::cavityModel])));
            s.setTensionModulation (TensionMacro::rumbleClosureOctaves (v[par::tension]), TensionMacro::rumbleResonance (v[par::tension]));
            t.setTempo (bpm); t.setTension (v[par::tension]); t.setOversampling (os);
            g.imposta (std::pow (10.0, 0.05 * static_cast<double> (v[par::outputGain])));
            float* c[2] = { a.data() + q, b.data() + q };
            e.process (c, 2, n); s.process (c, 2, n); t.process (c, 2, n);
            for (int i = 0; i < n; ++i) { const auto k = static_cast<float> (g.prossimo()); c[0][i] *= k; c[1][i] *= k; }
        }
        uguali = uguali && identici (a, l) && identici (b, r);
    }
    prova (uguali, "12 regolazioni casuali con BPM che cambia: plugin identico bit per bit alla catena montata a mano");

    juce::String muti;
    for (std::size_t i = 0; i < par::rumbleMix + 10; ++i)
    {
        if (i >= par::oversample4x) break;
        Segnale esito[2];
        for (int k = 0; k < 2; ++k)
        {
            Host h (fs);
            h.metti (par::hypnosis, 0.7f); h.metti (par::rumbleMix, 0.7f); h.metti (par::cavityOn, 1.0f); h.metti (par::tension, 0.5f);
            h.metti (par::subPhaseLock, 0.0f); h.metti (par::rumblePhase, 90.0f);
            h.metti (i, k == 0 ? par::voci[i].minimo : i == par::rumblePhase ? 180.0f : par::voci[i].massimo);
            h.p.reset();
            Segnale l = casse (138, 0.12, fs, 2.0, 0.5), r = l;
            h.passa (l, r);
            esito[k] = l;
        }
        double diff = 0.0, tot = 0.0;
        for (std::size_t n = 0; n < esito[0].size(); ++n)
        {
            diff += std::pow (static_cast<double> (esito[0][n] - esito[1][n]), 2.0);
            tot += std::pow (static_cast<double> (esito[0][n]), 2.0);
        }
        if (10.0 * std::log10 (diff / tot + 1e-30) < -45.0) muti << par::voci[i].id << " ";
    }
    prova (muti.isEmpty(), "ogni controllo cambia il suono (differenza almeno -45 dB) %s", muti.toRawUTF8());
}

//==================================================================================
void tempo()
{
    titolo ("BPM DEL PROGETTO");
    Host h;
    Segnale l (48000, 0.0f), r = l;
    double peggio = 0.0;
    h.passa (l, r, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&)
    {
        if (q > 0) peggio = std::max (peggio, std::abs (h.p.getHostBpm() - h.t.bpm));
        h.t.bpm = 100.0 + 0.37 * static_cast<double> (q / 256);
    });
    prova (peggio < 1.0e-9 && h.p.isTempoFromHost() && h.p.isHostPlaying(), "BPM automatizzato a ogni blocco: valore mostrato sempre uguale (scarto %.1e)", peggio);

    // Eco della Tension: un colpo a 1 kHz torna dopo 3/16 del BPM in vigore, anche se il BPM cambia mentre suona.
    double errore = 0.0;
    for (const double bpm : { 128.0, 150.0 })
    {
        Host k;
        k.metti (par::hypnosis, 0.0f); k.metti (par::rumbleMix, 0.0f); k.metti (par::tension, 1.0f);
        k.t.bpm = 100.0;
        Segnale a (96000, 0.0f);
        for (std::size_t i = 0; i < 480; ++i) a[48000 + i] = static_cast<float> (0.5 * std::sin (2.0 * pi * 1000.0 * static_cast<double> (i) / 48000.0) * std::sin (pi * static_cast<double> (i) / 480.0));
        Segnale b = a, secco = a;
        k.passa (a, b, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { k.t.bpm = q < 24000 ? 100.0 : bpm; });
        const auto atteso = static_cast<int> (48000.0 * 60.0 / bpm * 0.75);
        double migliore = 0.0;
        int dove = 0;
        for (int rit = atteso - 400; rit < atteso + 400; ++rit)
        {
            double s = 0.0;
            for (std::size_t i = 0; i < 480; ++i) s += static_cast<double> (secco[48000 + i] * a[48000 + i + static_cast<std::size_t> (rit)]);
            if (std::abs (s) > migliore) { migliore = std::abs (s); dove = rit; }
        }
        errore = std::max (errore, std::abs (dove - atteso) / 48.0);
    }
    prova (errore < 1.0, "cambio di BPM mentre suona: eco 3/16 al posto nuovo entro %.2f ms (limite 1; i filtri dell'eco spostano la fase)", errore);

    Host s;
    s.t.presente = false;
    Segnale a (4800, 0.0f), b = a;
    s.passa (a, b);
    const bool senza = std::abs (s.p.getHostBpm() - 120.0) < 1e-9 && ! s.p.isTempoFromHost() && ! s.p.isHostPlaying();
    s.p.setPlayHead (nullptr);
    s.passa (a, b);
    const bool nullo = std::abs (s.p.getHostBpm() - 120.0) < 1e-9 && ! s.p.isTempoFromHost();
    s.p.setPlayHead (&s.t);
    s.t.presente = true;
    bool assurdi = true;
    for (const double x : { 0.0, -5.0, std::nan (""), HUGE_VAL })
    {
        s.t.bpm = x;
        s.passa (a, b);
        assurdi = assurdi && std::abs (s.p.getHostBpm() - 120.0) < 1e-9 && ! s.p.isTempoFromHost() && finiti (a);
    }
    prova (senza && nullo && assurdi, "senza host, senza tempo o con BPM assurdi: 120 e segnale \"niente sync\"");
}

//==================================================================================
struct Duck { double minimo = 1.0, prima = 1.0; };
/** Guadagno del ducking sotto ogni cassa e subito prima della successiva, fra due istanti. */
struct Spia
{
    Host& h;
    double periodo, da, a;
    Duck d {};
    double peggioSotto = 0.0, minimoDelColpo = 1.0;
    int colpo = -1;
    Spia (Host& host, double bpm, double daSec, double aSec) : h (host), periodo (60.0 / bpm), da (daSec), a (aSec) {}
    void operator() (std::size_t q)
    {
        const double t = static_cast<double> (q) / h.fs;
        if (std::floor (t / periodo) * periodo < da || t > a) return;       // solo casse viste dall'inizio
        const double g = static_cast<double> (h.p.getDuckGain()), f = std::fmod (t, periodo);
        const int c = static_cast<int> (t / periodo);
        if (c != colpo) { if (colpo >= 0) peggioSotto = std::max (peggioSotto, minimoDelColpo); colpo = c; minimoDelColpo = 1.0; }
        if (f < 0.15) minimoDelColpo = std::min (minimoDelColpo, g);
        if (f > periodo - 0.02) d.prima = std::min (d.prima, g);
        d.minimo = std::min (d.minimo, g);
    }
};

void sidechain()
{
    titolo ("SIDECHAIN: SORGENTE DELLA CHIAVE");
    const double fs = 48000.0, bpm = 140.0;
    const Segnale cassa = casse (bpm, 0.12, fs, 6.0, 0.5), muto (cassa.size(), 0.0f);

    const auto lancia = [&] (bool bus, float scelta, const Segnale* chiave, Segnale ingresso, Host** fuori = nullptr, int cChiave = 2)
    {
        static std::unique_ptr<Host> h;
        h = std::make_unique<Host> (fs, bus, cChiave);
        soloRumble (*h);
        h->metti (par::scSource, scelta);
        Segnale r = ingresso;
        h->passa (ingresso, r, chiave);
        if (fuori != nullptr) *fuori = h.get();
        return ingresso;
    };
    Host* h = nullptr;
    const Segnale rif = lancia (false, 0, nullptr, cassa);
    Segnale soffio (cassa.size());
    Caso c (5);
    for (auto& v : soffio) v = 0.0003f * c.bip();       // -70 dBFS: rumore di fondo di una scheda audio

    const bool m1 = identici (rif, lancia (true, 0, &muto, cassa, &h)) && h->p.getKeySource() == Sorgente::interna;
    const bool m2 = identici (rif, lancia (true, 0, &soffio, cassa, &h)) && h->p.getKeySource() == Sorgente::interna;
    prova (m1 && m2, "E010 - AUTO, bus attivo ma muto (\"No Input\") o con solo fruscio a -70 dBFS: identico al bus spento");

    {
        Host k (fs, true);
        soloRumble (k);
        Spia s (k, bpm, 1.0, 5.9);
        Segnale l = cassa, r = l;
        k.passa (l, r, &muto, 64, [&] (std::size_t q, juce::MidiBuffer&) { s (q); });
        prova (s.peggioSotto < limiti::duckMinimo && s.d.prima > limiti::duckRipresa, "E010 - AUTO con \"No Input\": sotto OGNI cassa <= %.3f (limite 0,15), prima della successiva >= %.2f (minimo 0,80)", s.peggioSotto, s.d.prima);
    }
    {
        // Chiave vera da 2 s, pausa da 4 s: basso continuo sull'ingresso, cassa solo sulla chiave.
        Segnale chiave = muto;
        for (std::size_t i = 96000; i < 192000; ++i) chiave[i] = cassa[i];
        Host k (fs, true);
        soloRumble (k);
        Segnale l = seno (55, fs, 6.0, 0.25), r = l;
        bool primaInterna = true, dopoEsterna = true;
        double minimo = 1.0, pausa = 1.0;
        k.passa (l, r, &chiave, 64, [&] (std::size_t q, juce::MidiBuffer&)
        {
            const double t = static_cast<double> (q) / fs, g = static_cast<double> (k.p.getDuckGain());
            if (t > 0.1 && t < 1.99) primaInterna = primaInterna && k.p.getKeySource() == Sorgente::interna;
            if (t > 2.1) dopoEsterna = dopoEsterna && k.p.getKeySource() == Sorgente::esterna;
            if (t > 2.5 && t < 4.0) minimo = std::min (minimo, g);
            if (t > 5.0) pausa = std::min (pausa, g);
        });
        prova (primaInterna && dopoEsterna && minimo < limiti::duckMinimo && pausa > 0.97,
               "AUTO: interno finche' la chiave tace, poi esterno (minimo %.3f) e resta esterno nella pausa di 2 s (guadagno %.3f)", minimo, pausa);

        // Ritorno all'interno: arresto, ripartenza, reset, bus spento.
        Segnale z (4800, 0.0f), z2 = z, zk = z;
        k.t.suona = false; k.passa (z, z2, &zk);
        const bool fermo = k.p.getKeySource() == Sorgente::interna;
        const Segnale botta = seno (60, fs, 0.1, 0.5);
        k.passa (z, z2, &botta);
        const bool riagganciata = k.p.getKeySource() == Sorgente::esterna;
        k.t.suona = true; k.passa (z, z2, &zk);
        const bool riparte = k.p.getKeySource() == Sorgente::interna;
        k.passa (z, z2, &botta); k.p.reset(); k.passa (z, z2, &zk);
        const bool azzerato = k.p.getKeySource() == Sorgente::interna;
        k.passa (z, z2, &botta);
        const bool di = k.p.getKeySource() == Sorgente::esterna;
        k.p.getBus (true, 1)->enable (false);
        k.chiaveAttiva = false;
        k.passa (z, z2);
        const bool spento = k.p.getKeySource() == Sorgente::interna;
        prova (fermo && riagganciata && riparte && azzerato && di && spento, "AUTO torna interno con stop, ripartenza, reset e bus spento (%d%d%d%d%d%d)", fermo, riagganciata, riparte, azzerato, di, spento);
    }
    {
        const Segnale altra = casse (97, 0.12, fs, 6.0, 0.5);
        const bool interno = identici (rif, lancia (true, 1, &altra, cassa, &h)) && h->p.getKeySource() == Sorgente::interna;
        const Segnale forzata = lancia (true, 2, &muto, cassa, &h);
        const bool esterno = h->p.getKeySource() == Sorgente::esterna && h->p.getDuckGain() > 0.999f;
        const Segnale senzaBus = lancia (false, 2, nullptr, cassa, &h);
        prova (interno && esterno && identici (forzata, senzaBus) && ! identici (forzata, rif),
               "INTERNAL ignora la chiave; EXTERNAL la segue anche muta (nessun ducking), con o senza bus");
        const Segnale s = lancia (true, 0, &altra, cassa), mo = lancia (true, 0, &altra, cassa, nullptr, 1);
        prova (identici (s, mo) && ! identici (s, rif), "chiave mono e stereo: stesso risultato");
    }
    {
        Segnale z = muto;
        const Segnale forte = casse (140, 0.2, fs, 6.0, 1.0);
        bool tace = true;
        for (const float scelta : { 0.0f, 1.0f, 2.0f }) tace = tace && picco (lancia (true, scelta, &forte, z)) <= 0.0;
        prova (tace, "chiave a 0 dBFS con ingresso muto: uscita = silenzio assoluto in tutti i modi");
    }
    {
        // Peggior caso: la chiave va e viene, il trasporto parte e si ferma, la scelta cambia, su un tono puro.
        Host k (fs, true);
        soloRumble (k, 0.7f);
        Segnale l = seno (60, fs, 6.0, 0.25), r = l, chiave = muto;
        for (std::size_t i = 0; i < chiave.size(); ++i) if ((i / 12000) % 2 == 1) chiave[i] = cassa[i];
        k.passa (l, r, &chiave, 64, [&] (std::size_t q, juce::MidiBuffer&)
        {
            if (q % 14400 == 0) k.t.suona = ! k.t.suona;
            if (q % 19200 == 0) k.metti (par::scSource, static_cast<float> ((q / 19200) % 3));
        });
        const double hf = piccoHf (l, fs, 0.1);
        prova (hf < limiti::clickHf, "cambi continui di sorgente, trasporto e chiave: residuo sopra 5 kHz %.1f dBFS (limite -80)", hf);
    }
    {
        Segnale chiave = muto;
        for (std::size_t i = 70001; i < chiave.size(); ++i) chiave[i] = cassa[i];
        Segnale primo;
        bool stessi = true;
        for (const int blocco : { 64, 37, 512, 4096 })
        {
            Host k (fs, true);
            soloRumble (k);
            Segnale l = seno (55, fs, 6.0, 0.25), r = l;
            k.passa (l, r, &chiave, blocco);
            if (primo.empty()) primo = l; else stessi = stessi && identici (primo, l);
        }
        prova (stessi, "aggancio della chiave sul campione esatto: identico con blocchi da 37, 64, 512, 4096");
    }
}

//==================================================================================
void note()
{
    titolo ("MIDI TRIGGER");
    const double fs = 48000.0;
    const Segnale basso = seno (55, fs, 4.0, 0.25);
    const auto lancia = [&] (bool acceso, int blocco, const std::vector<int>& istanti, const juce::MidiMessage& m, Host& h, Segnale* gain = nullptr)
    {
        soloRumble (h);
        h.metti (par::midiTrigger, acceso ? 1.0f : 0.0f);
        Segnale l = basso, r = l;
        h.passa (l, r, nullptr, blocco, [&] (std::size_t q, juce::MidiBuffer& mb)
        {
            for (const int i : istanti)
                if (i >= static_cast<int> (q) && i < static_cast<int> (q) + blocco) mb.addEvent (m, i - static_cast<int> (q));
            if (gain != nullptr) gain->push_back (h.p.getDuckGain());
        });
        return l;
    };
    const auto on = juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (100));
    std::vector<int> quarti;
    for (int i = 0; i < 9; ++i) quarti.push_back (24011 + i * 20571);       // 140 BPM, mai sul bordo dei blocchi

    Host a, b, c0, d, e, f;
    Segnale gain;
    const Segnale senza = lancia (true, 256, {}, on, a);
    const Segnale con = lancia (true, 64, quarti, on, b, &gain);
    std::size_t primo = 0;
    while (primo < con.size() && std::abs (con[primo] - senza[primo]) <= 0.0f) ++primo;
    prova (static_cast<int> (primo) >= quarti[0] && static_cast<int> (primo) <= quarti[0] + 8, "la nota al campione %d agisce dal campione %d (limite +8)", quarti[0], static_cast<int> (primo));

    double sotto = 0.0, prima = 1.0;
    for (std::size_t k = 0; k + 1 < quarti.size(); ++k)
    {
        double m = 1.0;
        for (std::size_t g = 0; g < gain.size(); ++g)
        {
            const int t = static_cast<int> (g) * 64;
            if (t >= quarti[k] && t < quarti[k] + 7200) m = std::min (m, static_cast<double> (gain[g]));
            if (t > quarti[k + 1] - 960 && t < quarti[k + 1]) prima = std::min (prima, static_cast<double> (gain[g]));
        }
        sotto = std::max (sotto, m);
    }
    prova (sotto < limiti::duckMinimo && prima > limiti::duckRipresa, "OGNI nota abbassa il rumble a <= %.3f (limite 0,15) e risale a >= %.2f prima della successiva (minimo 0,80)", sotto, prima);
    prova (identici (con, lancia (true, 37, quarti, on, c0)) && identici (con, lancia (true, 4096, quarti, on, d)), "stesso risultato con blocchi da 37, 64 e 4096");

    const bool spento = identici (senza, lancia (false, 256, quarti, on, e));
    const bool altri = identici (senza, lancia (true, 256, quarti, juce::MidiMessage::noteOff (1, 36), f));
    Host g; const bool zero = identici (senza, lancia (true, 256, quarti, juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (0)), g));
    Host i; const bool cc = identici (senza, lancia (true, 256, quarti, juce::MidiMessage::controllerEvent (1, 1, 64), i));
    prova (spento && altri && zero && cc, "MIDI Trigger spento, Note Off, velocity 0 e controller: nessun effetto");
    prova (! b.midiUscito && ! i.midiUscito, "nessun messaggio MIDI in uscita");

    {
        // Dopo la prima nota la cassa in ingresso non comanda piu'; a trasporto ripartito si', finche' non arriva un'altra nota.
        Host h;
        soloRumble (h);
        h.metti (par::midiTrigger, 1.0f);
        Segnale l = casse (140, 0.12, fs, 6.0, 0.5), r = l;
        double conCassa = 1.0, dopoNota = 1.0, riparte = 1.0;
        Sorgente s1 {}, s2 {}, s3 {};
        h.passa (l, r, nullptr, 64, [&] (std::size_t q, juce::MidiBuffer& mb)
        {
            const double t = static_cast<double> (q) / fs, x = static_cast<double> (h.p.getDuckGain());
            if (q == 96000) mb.addEvent (on, 3);
            if (q >= 192000) h.t.suona = q >= 192640;
            if (t > 0.5 && t < 2.0) { conCassa = std::min (conCassa, x); s1 = h.p.getKeySource(); }
            if (t > 3.2 && t < 4.0) { dopoNota = std::min (dopoNota, x); s2 = h.p.getKeySource(); }
            if (t > 4.6) { riparte = std::min (riparte, x); s3 = h.p.getKeySource(); }
        });
        prova (conCassa < 0.15 && dopoNota > 0.97 && riparte < 0.15 && s1 == Sorgente::interna && s2 == Sorgente::midi && s3 == Sorgente::interna,
               "prima della prima nota lavora l'audio (%.3f), poi solo le note (%.3f), da capo a ogni ripartenza (%.3f)", conCassa, dopoNota, riparte);
    }
    {
        Host h;
        soloRumble (h);
        h.metti (par::midiTrigger, 1.0f);
        Segnale l = seno (60, fs, 4.0, 0.25), r = l;
        Caso c (9);
        h.passa (l, r, nullptr, 128, [&] (std::size_t, juce::MidiBuffer& mb) { if (c.fino (12) == 0) mb.addEvent (on, c.fino (128)); });
        const double hf = piccoHf (l, fs, 0.1);
        prova (hf < limiti::clickHf, "note fitte e irregolari: residuo sopra 5 kHz %.1f dBFS (limite -80)", hf);
    }
}

//==================================================================================
void confronto()
{
    titolo ("A/B (BYPASS)");
    const double fs = 48000.0;
    const auto spinto = [] (Host& h) { h.metti (par::hypnosis, 1.0f); h.metti (par::rumbleMix, 1.0f); h.metti (par::tension, 1.0f); h.metti (par::outputGain, 6.0f); };
    {
        Host h (fs);
        spinto (h);
        Segnale l = casse (138, 0.2, fs, 3.0, 0.5), r = l;
        Caso c (3);
        for (auto& v : r) v += 0.1f * c.bip();
        const Segnale ol = l, orr = r;
        h.passa (l, r, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { if (q >= 48000) h.metti (par::bypass, 1.0f); });
        std::size_t ultimo = 0;
        for (std::size_t i = 0; i < l.size(); ++i) if (std::abs (l[i] - ol[i]) > 0.0f || std::abs (r[i] - orr[i]) > 0.0f) ultimo = i;
        const double ms = (static_cast<double> (ultimo) - 48000.0) / 48.0;
        prova (ms > 0.0 && ms < 26.0 && identici (l, ol, 60000) && identici (r, orr, 60000), "B: identico all'ingresso bit per bit dopo %.1f ms (limite 20 + un blocco)", ms);

        Host k (fs);
        spinto (k);
        k.metti (par::bypass, 1.0f);
        k.p.reset();
        Segnale a = ol, b = orr;
        k.passa (a, b);
        prova (identici (a, ol) && identici (b, orr), "B gia' acceso all'avvio: identico dal primo campione");
    }
    {
        double peggio = -200.0;
        for (const int periodo : { 14400, 1536, 512 })
        {
            Host h (fs);
            h.metti (par::hypnosis, 0.7f); h.metti (par::rumbleMix, 0.8f); h.metti (par::tension, 0.6f);
            Segnale l = seno (60, fs, 5.0, 0.25), r = l;
            h.passa (l, r, nullptr, 64, [&] (std::size_t q, juce::MidiBuffer&) { h.metti (par::bypass, (q / static_cast<std::size_t> (periodo)) % 2 == 1 ? 1.0f : 0.0f); });
            peggio = std::max (peggio, piccoHf (l, fs, 0.1));
        }
        prova (peggio < limiti::clickHf, "passaggi A/B ogni 300, 32 e 11 ms: residuo sopra 5 kHz %.1f dBFS (limite -80)", peggio);
    }
    {
        Host h (fs);
        spinto (h);
        Segnale l = casse (138, 0.3, fs, 4.0, 0.8), r = l;
        for (std::size_t i = 72000; i < l.size(); ++i) l[i] = r[i] = 0.0f;
        h.passa (l, r, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { h.metti (par::bypass, q >= 48000 && q < 96000 ? 1.0f : 0.0f); });
        // Confronto con un plugin mai usato: stessi bit, quindi niente e' rimasto dal suono di prima.
        Host nuovo (fs);
        spinto (nuovo);
        nuovo.metti (par::bypass, 1.0f);
        nuovo.p.reset();
        Segnale z (l.size() - 71936, 0.0f), z2 = z;                                        // 281 blocchi interi
        nuovo.passa (z, z2, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { nuovo.metti (par::bypass, q + 71936 < 96000 ? 1.0f : 0.0f); });
        prova (identici (Segnale (l.begin() + 96000, l.end()), Segnale (z.begin() + 24064, z.end())) && dB (picco (l, 96000)) < -140.0,
               "da B ad A su silenzio, dopo un ingresso forte: identico a un plugin mai usato (%.1f dBFS), nessuna coda vecchia", dB (picco (l, 96000)));

        Host k (fs);
        spinto (k);
        Segnale a = casse (138, 0.12, fs, 6.0, 0.5), b = a;
        k.passa (a, b, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&) { k.metti (par::bypass, q >= 72000 && q < 144000 ? 1.0f : 0.0f); });
        const double regime = picco (Segnale (a.begin() + 24000, a.begin() + 72000)), ritorno = picco (Segnale (a.begin() + 144000, a.begin() + 192000));
        prova (dB (ritorno) - dB (regime) < 1.0, "ritorno ad A mentre suona: picco %+.2f dB rispetto al normale (limite +1)", dB (ritorno) - dB (regime));
    }
    {
        Host h (fs);
        spinto (h);
        juce::AudioBuffer<float> x (4, 256);
        juce::MidiBuffer m;
        bool uguale = true;
        Caso c (8);
        for (int i = 0; i < 40; ++i)
        {
            for (int j = 0; j < 4; ++j) for (int n = 0; n < 256; ++n) x.setSample (j, n, 0.3f * c.bip());
            juce::AudioBuffer<float> y (x);
            h.p.processBlockBypassed (x, m);
            if (i > 6) for (int j = 0; j < 2; ++j) for (int n = 0; n < 256; ++n) uguale = uguale && std::abs (x.getSample (j, n) - y.getSample (j, n)) <= 0.0f;
        }
        prova (uguale, "host che usa la sua funzione di bypass: stesso comportamento di B");
    }
}

//==================================================================================
//  PRESET DI FABBRICA
//==================================================================================
struct Materiale { const char* nome; Segnale l, r; };
constexpr double bpmPreset = 138.0;

std::array<Materiale, 3> materiali (double fs)
{
    const double sec = 16.0 * 60.0 / bpmPreset;             // quattro battute
    const auto n = static_cast<std::size_t> (fs * sec);
    const Segnale cassa = casse (bpmPreset, 0.12, fs, sec, 1.0);
    std::array<Materiale, 3> m {{ { "cassa", cassa, cassa }, { "cassa+basso", cassa, cassa }, { "loop", cassa, cassa } }};
    Caso caso (21);
    base::UnPolo hp[2];
    const double G = base::GUnPolo (7000.0, fs), sedicesimo = 15.0 / bpmPreset;
    double fb = 0.0, f1 = 0.0, f2 = 0.0;
    base::Svf lp, lpA, lpB;
    base::SvfCoef kb, ka;
    kb.imposta (base::gTpt (320.0, fs), 1.2);
    ka.imposta (base::gTpt (2200.0, fs), 0.8);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / fs, ts = std::fmod (t, sedicesimo);
        const int passo = static_cast<int> (t / sedicesimo) % 16;
        // Basso: sedicesimi in levare, dente di sega filtrato a 49 Hz.
        fb = std::fmod (fb + 49.0 / fs, 1.0);
        const double ab = passo % 4 == 0 ? 0.0 : std::min (1.0, ts / 0.003) * std::exp (-ts / 0.09);
        lp.passo (ab * (2.0 * fb - 1.0), kb);
        const double basso = 0.55 * lp.basso;
        // Charleston in levare, stereo; accordo ogni 3/16.
        const double tc = std::fmod (t + 2.0 * sedicesimo, 4.0 * sedicesimo), ac = 0.22 * std::exp (-tc / 0.035);
        const double hl = ac * hp[0].alto (static_cast<double> (caso.bip()), G), hr = ac * hp[1].alto (static_cast<double> (caso.bip()), G);
        const double ta = std::fmod (t, 3.0 * sedicesimo), aa = 0.16 * std::min (1.0, ta / 0.002) * std::exp (-ta / 0.12);
        f1 = std::fmod (f1 + 392.0 / fs, 1.0);
        f2 = std::fmod (f2 + 466.9 / fs, 1.0);
        lpA.passo (aa * (2.0 * f1 - 1.0), ka);
        lpB.passo (aa * (2.0 * f2 - 1.0), ka);
        for (std::size_t k = 1; k < 3; ++k)
        {
            m[k].l[i] += static_cast<float> (basso);
            m[k].r[i] += static_cast<float> (basso);
        }
        m[2].l[i] += static_cast<float> (hl + lpA.basso + 0.4 * lpB.basso);
        m[2].r[i] += static_cast<float> (hr + lpB.basso + 0.4 * lpA.basso);
    }
    for (auto& q : m)
    {
        const auto g = static_cast<float> (0.5 / std::max (picco (q.l), picco (q.r)));      // -6 dBFS
        for (auto& v : q.l) v *= g;
        for (auto& v : q.r) v *= g;
    }
    return m;
}

/** Volume percepito (ponderazione K di BS.1770, 48 kHz) delle ultime tre battute. */
double volume (const Segnale& l, const Segnale& r)
{
    double tot = 0.0;
    const std::size_t da = l.size() / 4;
    for (const Segnale* x : { &l, &r })
    {
        double a1 = 0, a2 = 0, b1 = 0, b2 = 0;
        for (std::size_t i = 0; i < x->size(); ++i)
        {
            const double w = static_cast<double> ((*x)[i]) + 1.69065929318241 * a1 - 0.73248077421585 * a2;
            const double y = 1.53512485958697 * w - 2.69169618940638 * a1 + 1.19839281085285 * a2;
            a2 = a1; a1 = w;
            const double u = y + 1.99004745483398 * b1 - 0.99007225036621 * b2;
            const double z = u - 2.0 * b1 + b2;
            b2 = b1; b1 = u;
            if (i >= da) tot += z * z;
        }
    }
    return 10.0 * std::log10 (tot / static_cast<double> (l.size() - da) + 1.0e-30);
}

//--- distanza fra preset: criterio di E013, fissato prima di misurare -------------------------
constexpr std::size_t istanti = 16, bande = 19;
constexpr double finestraUdibile = 40.0, quotaCelle = 0.10;

/** Livelli (dB, ponderazione K, a volume pareggiato) della quarta battuta: Mid e Side x bande x sedicesimi. */
std::vector<double> impronta (const Segnale& l, const Segnale& r, double fs)
{
    const std::size_t battuta = l.size() / 4, scalda = 2 * battuta, da = 3 * battuta, passo = battuta / istanti;
    const double pareggio = -23.0 - volume (l, r);
    std::vector<double> v;
    v.reserve (2 * bande * istanti);
    for (int side = 0; side < 2; ++side)
        for (std::size_t b = 0; b < bande; ++b)
        {
            const double hz = 31.5 * std::pow (2.0, 0.5 * static_cast<double> (b));
            // Peso K: scaffale +4 dB sopra 1,5 kHz circa e passa-alto a 38 Hz, letti alla frequenza centrale.
            const auto z = std::polar (1.0, -2.0 * pi * hz / fs);
            const auto k1 = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z * z) / (1.0 - 1.69065929318241 * z + 0.73248077421585 * z * z);
            const auto k2 = (1.0 - 2.0 * z + z * z) / (1.0 - 1.99004745483398 * z + 0.99007225036621 * z * z);
            const double peso = dB (std::abs (k1 * k2)) + pareggio;
            base::Svf s1, s2;
            base::SvfCoef c;
            c.imposta (std::tan (pi * hz / fs), 0.5);
            double e = 0.0;
            std::size_t fatte = 0;
            for (std::size_t i = scalda; i < l.size() && fatte < istanti; ++i)
            {
                const double x = 0.5 * static_cast<double> (side == 1 ? l[i] - r[i] : l[i] + r[i]);
                s1.passo (x, c);
                s2.passo (c.k * s1.banda, c);
                if (i < da) continue;
                const double y = c.k * s2.banda;
                e += y * y;
                if ((i - da) % passo == passo - 1)
                {
                    v.push_back (10.0 * std::log10 (e / static_cast<double> (passo) + 1.0e-20) + peso);
                    e = 0.0;
                    ++fatte;
                }
            }
        }
    return v;
}

using Impronte = std::array<std::vector<double>, 3>;        // una per materiale
double distanza (const Impronte& a, const Impronte& b)
{
    double tot = 0.0;
    for (std::size_t m = 0; m < 3; ++m)
    {
        double massimo = -400.0;
        for (std::size_t i = 0; i < a[m].size(); ++i) massimo = std::max ({ massimo, a[m][i], b[m][i] });
        const double soglia = massimo - finestraUdibile;
        std::vector<double> d;
        for (std::size_t i = 0; i < a[m].size(); ++i)
            if (a[m][i] > soglia || b[m][i] > soglia)
                d.push_back (std::abs (std::max (soglia, a[m][i]) - std::max (soglia, b[m][i])));
        std::sort (d.rbegin(), d.rend());
        const auto n = static_cast<std::size_t> (std::ceil (quotaCelle * static_cast<double> (d.size())));
        double s = 0.0;
        for (std::size_t i = 0; i < n; ++i) s += d[i];
        tot += s / static_cast<double> (n) / 3.0;
    }
    return tot;
}
bool distinti (double d, double naturaleA, double naturaleB) { return d >= limiti::distanzaPreset && d > std::max (naturaleA, naturaleB); }

void presetDiFabbrica (bool tara)
{
    titolo ("PRESET DI FABBRICA");
    const double fs = 48000.0;
    const auto m = materiali (fs);
    const int n = PresetManager::getNumFactoryPresets();
    juce::StringArray nomi, banchi;
    bool validi = true;
    for (int i = 0; i < n; ++i)
    {
        const auto info = PresetManager::getFactoryInfo (i);
        const auto v = PresetManager::getFactoryValues (i);
        validi = validi && info.nome.isNotEmpty() && info.nome == PresetManager::nomePulito (info.nome) && ! nomi.contains (info.nome) && v[par::hypnosisSync] > 0.5f;
        nomi.add (info.nome);
        banchi.addIfNotAlreadyThere (info.banco);
        for (std::size_t k = 0; k < v.size(); ++k) validi = validi && base::finito (v[k]) && v[k] >= par::voci[k].minimo && v[k] <= par::voci[k].massimo;
    }
    prova (validi && n == 48, "%d preset in %d banchi: nomi unici, valori nei limiti, tutti agganciati al BPM", n, banchi.size());
    {
        Host h;
        bool uguale = ! h.p.presets.isModified() && h.p.presets.getCurrentIndex() == 0;
        for (std::size_t k = 0; k < par::voci.size(); ++k) uguale = uguale && std::abs (PresetManager::getFactoryValues (0)[k] - par::voci[k].iniziale) < 1.0e-6f;
        const int bunker = nomi.indexOf ("DEEP BUNKER RUMBLE");
        const auto v = PresetManager::getFactoryValues (bunker);
        prova (uguale && bunker > 0 && std::abs (v[par::tension] - 0.724f) < 1e-6f && std::abs (v[par::rumbleCrossover] - 165.0f) < 1e-3f,
               "plugin nuovo = primo preset (%s), non modificato; DEEP BUNKER RUMBLE con Tension 72,4 %%", nomi[0].toRawUTF8());
        std::array<bool, 3> modelli {};
        bool caos = false, aggancioNo = false, senzaCav = false, senzaRumble = false, fase = false;
        for (int i = 0; i < n; ++i)
        {
            const auto q = PresetManager::getFactoryValues (i);
            if (q[par::cavityOn] > 0.5f) modelli[static_cast<std::size_t> (q[par::cavityModel])] = true; else senzaCav = true;
            caos = caos || q[par::chaosMode] > 0.5f; aggancioNo = aggancioNo || q[par::subPhaseLock] < 0.5f;
            senzaRumble = senzaRumble || q[par::rumbleMix] <= 0.0f; fase = fase || q[par::rumblePhase] > 0.0f;
        }
        prova (modelli[0] && modelli[1] && modelli[2] && caos && aggancioNo && senzaCav && senzaRumble && fase, "usati: 3 cavita', Chaos Mode, Phase Align, Sub Phase Lock acceso e spento, con e senza rumble");
    }

    std::vector<Impronte> impronte, altrove;       // altrove = stesso preset con l'attrattore in un altro punto
    std::vector<double> proprie;                   // quanto un preset dista da se stesso per il solo caos
    Impronte doppio, forte;                        // copia esatta e copia a volume diverso del primo preset
    std::array<double, 3> rif {};
    for (std::size_t k = 0; k < 3; ++k) rif[k] = volume (m[k].l, m[k].r);
    int cattivi = 0;
    double peggioVolume = 0.0, peggioMateriale = 0.0, peggioPicco = -100.0, peggioDuck = 0.0;
    for (int i = 0; i < n; ++i)
    {
        std::array<double, 3> dv {};
        double maxPicco = 0.0, duck = 0.0, risale = 1.0;
        bool ok = true;
        const auto v = PresetManager::getFactoryValues (i);
        const auto d = static_cast<double> (v[par::rumbleDuck]);
        for (std::size_t k = 0; k < 3; ++k)
        {
            Host h (fs);
            h.t.bpm = bpmPreset;
            ok = ok && h.p.presets.loadPreset (i).ok() && ! h.p.presets.isModified();
            h.p.reset();
            Segnale l = m[k].l, r = m[k].r;
            Spia s (h, bpmPreset, 1.0, 6.8);
            h.passa (l, r, nullptr, 64, [&] (std::size_t q, juce::MidiBuffer&) { s (q); });
            ok = ok && finiti (l) && finiti (r) && h.sporche == 0;
            maxPicco = std::max ({ maxPicco, picco (l), picco (r) });
            dv[k] = volume (l, r) - rif[k];
            if (v[par::rumbleMix] > 0.0f)
            {
                duck = std::max (duck, s.peggioSotto - (1.0 - d));
                // Con la sola cassa: nel loop anche il basso comanda il ducking (per escluderlo c'e' il Sidechain).
                if (k == 0) risale = std::min (risale, s.d.prima);
            }
            if (k == 0) { impronte.emplace_back(); altrove.emplace_back(); }
            impronte.back()[k] = impronta (l, r, fs);
            const auto copia = [&] (std::size_t silenzioIniziale, float dbInPiu)
            {
                Host altro (fs);
                altro.t.bpm = bpmPreset;
                altro.p.presets.loadPreset (i);
                altro.metti (par::outputGain, v[par::outputGain] + dbInPiu);
                altro.p.reset();
                Segnale prima (silenzioIniziale, 0.0f), prima2 = prima, l2 = m[k].l, r2 = m[k].r;
                altro.passa (prima, prima2);
                altro.passa (l2, r2);
                return impronta (l2, r2, fs);
            };
            altrove.back()[k] = copia (62400, 0.0f);            // 1,3 s di silenzio: il caos va avanti
            if (i == 0) { doppio[k] = copia (0, 0.0f); forte[k] = copia (0, 3.0f); }
        }
        proprie.push_back (distanza (impronte.back(), altrove.back()));
        const double media = (dv[0] + dv[1] + dv[2]) / 3.0, largo = std::max ({ std::abs (dv[0]), std::abs (dv[1]), std::abs (dv[2]) });
        if (tara)
        {
            std::printf ("%-20s media %+5.2f  (%+5.2f %+5.2f %+5.2f)  picco %+5.1f  duck %.3f  risale %.2f  Output consigliato %+.1f\n", nomi[i].toRawUTF8(), media, dv[0], dv[1], dv[2],
                         dB (maxPicco), duck, risale, std::round (10.0 * (static_cast<double> (v[par::outputGain]) - media)) / 10.0);
            continue;
        }
        ok = ok && std::abs (media) <= limiti::volumePreset && largo <= limiti::volumeMateriale && dB (maxPicco) <= limiti::piccoPreset && duck <= 0.15 && risale >= limiti::duckRipresa;
        peggioVolume = std::max (peggioVolume, std::abs (media));
        peggioMateriale = std::max (peggioMateriale, largo);
        peggioPicco = std::max (peggioPicco, dB (maxPicco));
        peggioDuck = std::max (peggioDuck, duck);
        if (! ok)
        {
            ++cattivi;
            std::printf ("         %s: volume %+.2f (%+.2f %+.2f %+.2f), picco %.1f, duck %.3f, risale %.2f\n", nomi[i].toRawUTF8(), media, dv[0], dv[1], dv[2], dB (maxPicco), duck, risale);
        }
    }
    if (! tara)
    {
        prova (cattivi == 0, "%d preset x 3 materiali (cassa, cassa+basso, loop) con BPM %.0f: %d fuori limite", n, bpmPreset, cattivi);
        prova (peggioVolume <= limiti::volumePreset && peggioMateriale <= limiti::volumeMateriale, "volume rispetto all'originale: media peggiore %.2f dB (limite 1,5), singolo materiale %.2f dB (limite 3)", peggioVolume, peggioMateriale);
        prova (peggioPicco <= limiti::piccoPreset, "picco massimo %.1f dBFS con ingresso a -6 dBFS (limite -0,1)", peggioPicco);
        prova (peggioDuck <= 0.15, "ducking sotto OGNI cassa: al massimo %.3f sopra il valore richiesto dalla manopola (limite 0,15)", peggioDuck);
    }
    // Prima si verifica che la prova sappia bocciare i doppioni.
    const double d1 = distanza (impronte[0], doppio), d2 = distanza (impronte[0], forte);
    int bocciate = 0;
    double caosMassimo = 0.0;
    for (const double q : proprie) { bocciate += distinti (q, 0.0, 0.0) ? 0 : 1; caosMassimo = std::max (caosMassimo, q); }
    prova (! distinti (d1, 0.0, 0.0) && ! distinti (d2, 0.0, 0.0) && bocciate == n,
           "la prova sa fallire: bocciate la copia (%.2f dB), la copia a +3 dB di volume (%.2f dB) e tutte le %d copie con il caos altrove (massimo %.2f dB)", d1, d2, bocciate, caosMassimo);

    double vicini = 1.0e9;
    int x = 0, y = 0, sotto = 0, coppie = 0;
    for (std::size_t i = 0; i < impronte.size(); ++i)
        for (std::size_t j = 0; j < i; ++j, ++coppie)
        {
            const double d = distanza (impronte[i], impronte[j]);
            if (! distinti (d, proprie[i], proprie[j])) ++sotto;
            if (tara) std::printf ("coppia %.2f;%s;%s\n", d, nomi[static_cast<int> (i)].toRawUTF8(), nomi[static_cast<int> (j)].toRawUTF8());
            if (d < vicini) { vicini = d; x = static_cast<int> (i); y = static_cast<int> (j); }
        }
    prova (sotto == 0, "E013 - %d coppie: le due piu' vicine (%s / %s) distano %.2f dB sul 10 %% di celle udibili che cambiano di piu' (minimo 3); %d troppo vicine",
           coppie, nomi[x].toRawUTF8(), nomi[y].toRawUTF8(), vicini, sotto);

    {
        Host h (fs);
        Segnale l = seno (60, fs, 48 * 0.15, 0.25), r = l;
        h.passa (l, r, nullptr, 64, [&] (std::size_t q, juce::MidiBuffer&) { if (q % 7232 == 0) h.p.presets.loadNext(); });
        const double hf = piccoHf (l, fs, 0.1);
        prova (hf < limiti::clickHf, "tutti i preset in fila mentre suona, uno ogni 150 ms: residuo sopra 5 kHz %.1f dBFS (limite -80)", hf);
    }
}

//==================================================================================
void presetPersonali()
{
    titolo ("PRESET PERSONALI (solo in build/tmp/prova_preset)");
    const juce::File dir = cartellaProva();
    const auto ripulisci = [&]
    {
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*")) f.deleteFile();
    };
    ripulisci();
    Host h;
    auto& p = h.p.presets;
    juce::File cestinato;
    p.cestino = [&] (const juce::File& f) { cestinato = f; return f.deleteFile(); };
    const int base = PresetManager::getNumFactoryPresets();
    prova (p.getNumPresets() == base && p.getUserFolder() == dir, "cartella vuota: solo i %d di fabbrica", base);

    // Nomi
    const auto pulito = [] (const char* t) { return PresetManager::nomePulito (juce::String::fromUTF8 (t)); };
    juce::String lungo;
    for (int i = 0; i < 300; ++i) lungo << juce::String::fromUTF8 ("\xc3\xa8");
    const bool nomi = pulito ("Kick/Bass: \"Uno\"?") == "Kick-Bass- -Uno--" && pulito ("  fine... ") == "fine" && pulito ("CON") == "_CON" && pulito ("com1.x") == "_com1.x"
                   && pulito ("nul") == "_nul" && pulito ("...") == "" && pulito (" \t\n") == "" && pulito (".nascosto") == "nascosto" && pulito ("a\x01" "b\n") == "ab"
                   && pulito ("Citt\xc3\xa0 \xe2\x82\xac") == juce::String::fromUTF8 ("Citt\xc3\xa0 \xe2\x82\xac") && pulito ("..\\..\\x") == "-..-x" && pulito ("CONCRETE") == "CONCRETE"
                   && PresetManager::nomePulito (lungo).length() == PresetManager::nomeMassimo;
    prova (nomi, "nomi: caratteri vietati, riservati di Windows, punti, invisibili, accenti, 300 caratteri");

    // Salva, richiama, sovrascrivi
    h.metti (par::tension, 0.333f); h.metti (par::rumbleCutoff, 123.4f); h.metti (par::cavityOn, 1.0f); h.metti (par::cavityModel, 1.0f);
    const juce::String mio = juce::String::fromUTF8 ("Il mio b\xc3\xa0sso");
    const bool modificato = p.isModified();
    const auto s1 = p.saveUserPreset (mio, false);
    prova (modificato && s1.ok() && s1.nome == mio && ! p.isModified() && ! p.isCurrentFactory() && p.getCurrentName() == mio && p.getCurrentIndex() == base,
           "salva con nome accentato: diventa il corrente, non modificato %s", s1.messaggio.toRawUTF8());
    h.metti (par::tension, 0.9f);
    const auto s2 = p.saveUserPreset (mio.toUpperCase(), false);
    const bool intatto = s2.esito == PresetManager::Esito::esisteGia && p.isModified();
    h.metti (par::bypass, 1.0f); h.metti (par::midiTrigger, 1.0f); h.metti (par::oversample4x, 1.0f); h.metti (par::scSource, 2.0f);
    p.loadPreset (3);
    const bool ricaricato = p.loadPreset (base).ok() && std::abs (h.p.apvts.getRawParameterValue ("tension")->load() - 0.333f) < 1e-5f
                         && std::abs (h.p.apvts.getRawParameterValue ("rumbleCutoff")->load() - 123.4f) < 1e-3f;
    prova (intatto && ricaricato, "nome gia' usato (anche solo maiuscole diverse): chiede conferma e non tocca il file; richiamo esatto");
    prova (h.p.apvts.getRawParameterValue ("bypass")->load() > 0.5f && h.p.apvts.getRawParameterValue ("midiTrigger")->load() > 0.5f
               && h.p.apvts.getRawParameterValue ("oversample4x")->load() > 0.5f && h.p.apvts.getRawParameterValue ("scSource")->load() > 1.5f,
           "un preset non tocca Bypass, MIDI Trigger, Oversample e Sidechain Source");
    h.metti (par::bypass, 0.0f);
    h.metti (par::tension, 0.9f);
    p.saveUserPreset (mio, true);
    p.loadPreset (0);
    p.loadPreset (base);
    prova (std::abs (h.p.apvts.getRawParameterValue ("tension")->load() - 0.9f) < 1e-5f && dir.getNumberOfChildFiles (juce::File::findFiles) == 1, "sovrascrive dopo conferma, nessun file di appoggio rimasto");

    // Rinomina, elimina, fabbrica intoccabile
    p.saveUserPreset ("Beta", false);
    const int beta = p.getCurrentIndex();
    const auto r1 = p.renameUserPreset (beta, "BETA");
    const bool maiuscole = r1.ok() && p.getCurrentName() == "BETA" && p.getPreset (p.getCurrentIndex()).nome == "BETA";
    const auto r2 = p.renameUserPreset (p.getCurrentIndex(), mio);
    const auto r3 = p.renameUserPreset (p.getCurrentIndex(), "Gamma");
    const bool rinominato = r2.esito == PresetManager::Esito::esisteGia && r3.ok() && p.getCurrentName() == "Gamma" && p.getNumPresets() == base + 2;
    const auto e0 = p.deleteUserPreset (0), e00 = p.renameUserPreset (0, "X");
    const auto e1 = p.deleteUserPreset (p.getCurrentIndex());
    prova (maiuscole && rinominato, "rinomina: solo maiuscole, nome occupato (rifiutato), nome nuovo (%d %d)", maiuscole, rinominato);
    prova (! e0.ok() && ! e00.ok() && e1.ok() && cestinato.getFileNameWithoutExtension() == "Gamma" && p.getNumPresets() == base + 1 && p.getCurrentIndex() == -1,
           "elimina passa dal Cestino (finto, qui); quelli di fabbrica non si toccano");

    // Avanti e indietro, con giro completo
    p.loadPreset (0);
    p.loadPrevious();
    const bool indietro = p.getCurrentIndex() == base && ! p.isCurrentFactory();
    p.loadNext();
    prova (indietro && p.getCurrentIndex() == 0 && p.getPresetsInBank ("CATACOMBS").size() == 8 && p.getPresetsInBank (PresetManager::bancoPersonale).size() == 1 && p.getBanks().size() == 7,
           "avanti e indietro con giro completo; elenco per banchi");

    // Esporta e importa
    h.metti (par::rumbleMix, 0.777f);
    const juce::File fuori = dir.getChildFile ("Scambio");
    const auto x1 = p.exportPreset (fuori);
    const juce::File scambio = dir.getChildFile ("Scambio.hypnosis");
    const juce::MemoryBlock buono = [&] { juce::MemoryBlock b; scambio.loadFileAsData (b); return b; }();
    const juce::File sorgente = dir.getChildFile ("sorgente.dat");
    sorgente.replaceWithData (buono.getData(), buono.getSize());
    p.loadPreset (0);
    const auto i1 = p.importPreset (sorgente);
    const bool importato = x1.ok() && i1.ok() && i1.nome == "sorgente" && std::abs (h.p.apvts.getRawParameterValue ("rumbleMix")->load() - 0.777f) < 1e-5f;
    const auto i2 = p.importPreset (sorgente);
    prova (importato && i2.ok() && i2.nome == "sorgente 2", "esporta e importa: valori uguali; nome occupato -> \"%s\"", i2.nome.toRawUTF8());

    // File cattivi: sempre lo stesso file, riscritto. Nessuno deve cambiare le regolazioni.
    p.loadPreset (0);
    const juce::String testo = juce::String::fromUTF8 (static_cast<const char*> (buono.getData()), static_cast<int> (buono.getSize()));
    int rifiutati = 0, provati = 0;
    juce::StringArray messaggi;
    const auto cattivo = [&] (const void* d, std::size_t n)
    {
        sorgente.replaceWithData (d, n);
        const auto q = p.importPreset (sorgente);
        ++provati;
        if (! q.ok() && q.messaggio.isNotEmpty() && ! p.isModified() && p.getCurrentIndex() == 0) ++rifiutati;
        messaggi.addIfNotAlreadyThere (q.messaggio);
    };
    const auto cattivoTesto = [&] (const juce::String& t) { cattivo (t.toRawUTF8(), t.getNumBytesAsUTF8()); };
    cattivo ("", 0);
    cattivo ("MZ\x90\0\3\0", 6);
    cattivoTesto ("<?xml version=\"1.0\"?><a><a><a>");
    cattivoTesto (testo.replace ("version=1", "version=2"));
    cattivoTesto (testo.replace ("version=1", "version=99999999999999"));
    cattivoTesto (testo.replace ("version=1", ""));
    cattivoTesto (testo.dropLastCharacters (20));
    cattivoTesto (testo.replace ("p.tension=", "p.tension=nan"));
    cattivoTesto (testo.replace ("p.tension=", "p.tension=1e999"));
    cattivoTesto ("HYPNOSIS CORE PRESET\nversion=1\nend\n");
    juce::MemoryBlock zero (buono), utf (buono), enorme (1u << 20, true);
    zero[60] = 0; utf[60] = static_cast<char> (0xff);
    std::memcpy (enorme.getData(), buono.getData(), buono.getSize());
    cattivo (zero.getData(), zero.getSize());
    cattivo (utf.getData(), utf.getSize());
    cattivo (enorme.getData(), enorme.getSize());
    const auto manca = p.importPreset (dir.getChildFile ("non esiste.hypnosis")), cartella = p.importPreset (dir);
    prova (rifiutati == provati && ! manca.ok() && ! cartella.ok(), "%d file vuoti, estranei, rovinati, enormi o di versioni future: tutti rifiutati (%d) con messaggio, %d messaggi diversi", provati, rifiutati, messaggi.size());

    Caso c (31);
    int crash = 0;
    Host z;
    for (int i = 0; i < 3000; ++i)                       // in memoria, senza toccare il disco
    {
        juce::MemoryBlock b;
        z.p.getStateInformation (b);
        for (int k = 0; k <= c.fino (6); ++k) b[c.fino (static_cast<int> (b.getSize()))] = static_cast<char> (c.fino (256));
        if (c.fino (4) == 0) b.setSize (static_cast<std::size_t> (c.fino (static_cast<int> (b.getSize())) + 1));
        z.p.setStateInformation (b.getData(), static_cast<int> (b.getSize()));
        for (std::size_t k = 0; k < par::voci.size(); ++k)
        {
            const float v = z.p.apvts.getRawParameterValue (par::voci[k].id)->load();
            if (! base::finito (v) || v < par::voci[k].minimo - 1e-3f || v > par::voci[k].massimo + 1e-3f) ++crash;
        }
    }
    prova (crash == 0, "3000 stati rovinati a caso: nessun blocco, valori sempre nei limiti");

    // Preset personale rovinato in cartella: avanti/indietro lo salta.
    scambio.replaceWithText ("rovinato");
    p.refreshUserPresets();
    bool gira = true;
    p.loadPreset (base - 1);
    for (int i = 0; i < 5; ++i) gira = gira && p.loadNext().ok();
    prova (gira, "un file rovinato in cartella viene saltato da avanti/indietro");

    ripulisci();
    dir.deleteFile();
    prova (! dir.exists(), "cartella di prova tolta");
}

//==================================================================================
void stato()
{
    titolo ("STATO DEL PROGETTO");
    Host a, b;
    Caso c (12);
    a.p.presets.loadPreset (8);
    for (std::size_t i = 0; i < par::voci.size(); ++i)
        a.p.apvts.getParameter (par::voci[i].id)->setValueNotifyingHost (c.uno());
    juce::MemoryBlock s1, s2;
    a.p.getStateInformation (s1);
    b.p.setStateInformation (s1.getData(), static_cast<int> (s1.getSize()));
    double scarto = 0.0;
    for (const auto& v : par::voci)
    {
        const auto reale = [&] (Host& h) { return h.p.apvts.getRawParameterValue (v.id)->load(); };
        scarto = std::max (scarto, static_cast<double> (std::abs (reale (a) - reale (b)) / (v.massimo - v.minimo)));
        scarto = std::max (scarto, static_cast<double> (std::abs (a.p.apvts.getParameter (v.id)->getValue() - b.p.apvts.getParameter (v.id)->getValue())));
    }
    prova (scarto < 1.0e-5 && b.p.presets.getCurrentName() == "DEEP BUNKER RUMBLE" && b.p.presets.isCurrentFactory() && b.p.presets.isModified() && b.p.presets.getCurrentIndex() == 8,
           "tutti i 20 parametri tornano (scarto %.1e), con nome del preset e segno \"modificato\"", scarto);
    bool stabile = true;
    for (int i = 0; i < 20; ++i)
    {
        b.p.getStateInformation (s2);
        stabile = stabile && s1 == s2;
        b.p.setStateInformation (s2.getData(), static_cast<int> (s2.getSize()));
    }
    prova (stabile, "20 salvataggi e riaperture di fila: dati identici, nessuna deriva (%d byte)", static_cast<int> (s1.getSize()));

    const auto applica = [&] (const juce::String& t) { b.p.setStateInformation (t.toRawUTF8(), static_cast<int> (t.getNumBytesAsUTF8())); };
    const auto vale = [&] (const char* id) { return static_cast<double> (b.p.apvts.getRawParameterValue (id)->load()); };
    applica ("HYPNOSIS CORE STATE\nversion=1\np.tension=0.25\n");
    const bool mancanti = std::abs (vale ("tension") - 0.25) < 1e-5 && std::abs (vale ("rumbleCrossover") - 180.0) < 1e-2 && vale ("hypnosisSync") > 0.5;
    applica ("HYPNOSIS CORE STATE\nversion=7\nname=Domani\np.tension=0.5\np.nuovo=3\nboh\np.rumbleCutoff=9999\np.rumbleMix=abc\n");
    const bool futuro = std::abs (vale ("tension") - 0.5) < 1e-5 && std::abs (vale ("rumbleCutoff") - 400.0) < 1e-2 && std::abs (vale ("rumbleMix") - 0.35) < 1e-5
                     && b.p.presets.getCurrentName() == "Domani" && b.p.presets.getCurrentIndex() == -1;
    applica ("un altro plugin");
    b.p.setStateInformation (nullptr, 0);
    prova (mancanti && futuro && std::abs (vale ("tension") - 0.5) < 1e-5, "dati mancanti -> valori iniziali; versione futura -> legge cio' che conosce; dati estranei -> non cambia niente");
}

//==================================================================================
void grafica()
{
    titolo ("DATI PER LA GRAFICA");
    const double fs = 48000.0;
    Host h (fs, true);
    h.metti (par::rumbleMix, 0.8f); h.metti (par::hypnosis, 0.8f); h.metti (par::outputGain, -6.0f);
    Segnale l = casse (138, 0.12, fs, 3.0, 0.5), r (l.size(), 0.0f), k = l;
    const Segnale il = l, ir = r;
    std::vector<float> u (32768), ru (32768);
    h.passa (l, r, &k);
    const bool chiusa = h.p.getInputPeak (0) <= 0.0f && h.p.getOutputRms (0) <= 0.0f && h.p.readSpectrumTap (u.data(), ru.data(), 32768) == 0;
    prova (chiusa, "grafica chiusa: livelli a zero e nessun campione per lo spettro");

    Host g (fs, true);
    g.metti (par::rumbleMix, 0.8f); g.metti (par::hypnosis, 0.0f); g.metti (par::tension, 0.0f); g.metti (par::outputGain, -6.0f);
    g.p.reset();
    g.p.setVisualsActive (true);
    l = il; r = ir;
    double errore = 0.0, erroreRumble = 0.0, maxDuck = 1.0;
    std::size_t letti = 0;
    float piccoIn = 0.0f, piccoDx = 0.0f, rmsIn = 0.0f;
    bool chiaveVista = false, fuoriRange = false;
    const auto leggi = [&] (std::size_t fine)
    {
        const int n = g.p.readSpectrumTap (u.data(), ru.data(), 32768);
        for (int i = 0; i < n; ++i, ++letti)
        {
            const double somma = 0.5 * static_cast<double> (l[letti] + r[letti]);
            errore = std::max (errore, std::abs (static_cast<double> (u[static_cast<std::size_t> (i)]) - somma));
            // Con Hypnosis e Tension a zero la somma mono e' ingresso + rumble, per il guadagno d'uscita.
            const double solo = somma - 0.5 * static_cast<double> (il[letti] + ir[letti]) * std::pow (10.0, -0.3);
            erroreRumble = std::max (erroreRumble, std::abs (static_cast<double> (ru[static_cast<std::size_t> (i)]) - solo));
        }
        return letti == fine;
    };
    bool allineato = true;
    g.passa (l, r, &k, 256, [&] (std::size_t q, juce::MidiBuffer&)
    {
        allineato = allineato && leggi (q);
        piccoIn = std::max (piccoIn, g.p.getInputPeak (0)); piccoDx = std::max (piccoDx, g.p.getInputPeak (1)); rmsIn = std::max (rmsIn, g.p.getInputRms (0));
        chiaveVista = chiaveVista || g.p.isKeySignalPresent();
        maxDuck = std::min (maxDuck, static_cast<double> (g.p.getDuckGain()));
        float x = 0, z = 0;
        g.p.getAttractorState (x, z);
        fuoriRange = fuoriRange || std::abs (x) > 1.0f || std::abs (z) > 1.0f || std::abs (g.p.getSubCorrelation()) > 1.0f;
    });
    leggi (l.size());
    prova (allineato && letti == l.size() && errore < 1e-6 && erroreRumble < 1e-4, "spettro: nessun campione perso, uscita esatta (%.1e) e solo rumble esatto (%.1e)", errore, erroreRumble);
    prova (std::abs (dB (static_cast<double> (piccoIn)) - dB (picco (il))) < 0.1 && piccoDx <= 0.0f && rmsIn > 0.05f && rmsIn < piccoIn && chiaveVista && maxDuck < 0.4 && ! fuoriRange,
           "livelli: picco ingresso %.2f dBFS (vero %.2f), canale destro muto a zero; chiave vista; ducking %.2f; attrattore e correlazione fra -1 e +1",
           dB (static_cast<double> (piccoIn)), dB (picco (il)), maxDuck);
    prova (g.sporche == 0 && h.sporche == 0, "nessuna allocazione anche con la grafica attiva");
    g.p.setVisualsActive (false);

    {
        const std::unique_ptr<juce::AudioProcessorEditor> e (h.p.createEditor());        // creata ma mai mostrata sullo schermo
        l = il; r = ir;
        h.passa (l, r, &k);
        const bool viva = e != nullptr && h.p.getInputPeak (0) > 0.0f;
        prova (viva, "la finestra provvisoria si crea e accende i dati");
    }
    l = il; r = ir;
    h.passa (l, r, &k);
    prova (h.p.getInputPeak (0) <= 0.0f, "finestra chiusa: i dati si spengono");
}

//==================================================================================
void robustezza()
{
    titolo ("ROBUSTEZZA");
    Caso c (99);
    long sporche = 0;
    double massimo = 0.0;
    bool tuttoFinito = true;
    int blocchi = 0;
    for (const double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (const int nc : { 1, 2 })
        {
            Host h (fs, true, 1 + c.fino (2), nc);
            h.p.setVisualsActive (nc == 2);
            const int totale = std::max (h.p.getTotalNumInputChannels(), h.p.getTotalNumOutputChannels());
            juce::AudioBuffer<float> tutto (totale, 4096);
            juce::MidiBuffer m;
            m.ensureSize (4096);
            for (int i = 0; i < 700; ++i, ++blocchi)
            {
                const int n = std::array<int, 8> {{ 0, 1, 7, 64, 333, 512, 1025, 4096 }}[static_cast<std::size_t> (c.fino (8))];
                juce::AudioBuffer<float> b (tutto.getArrayOfWritePointers(), totale, n);
                const float amp = c.fino (5) == 0 ? 0.0f : c.uno();
                for (int j = 0; j < totale; ++j)
                    for (int k = 0; k < n; ++k)
                        b.setSample (j, k, c.fino (4000) == 0 ? (c.fino (2) == 0 ? std::nanf ("") : HUGE_VALF) : amp * c.bip());
                m.clear();
                for (int k = 0; k < c.fino (4); ++k) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), c.fino (5000));
                if (c.fino (3) == 0)
                {
                    const auto& v = par::voci[static_cast<std::size_t> (c.fino (static_cast<int> (par::bypass)))];       // B lascia passare i NaN dell'ingresso: provato a parte
                    h.p.apvts.getParameter (v.id)->setValueNotifyingHost (c.uno());
                }
                if (c.fino (40) == 0) h.p.presets.loadPreset (c.fino (48));
                if (c.fino (60) == 0) h.p.reset();
                h.t.bpm = 60.0 + 100.0 * static_cast<double> (c.uno());
                h.t.suona = c.fino (30) != 0;
                const long prima = allocazioni;
                h.p.processBlock (b, m);
                sporche += allocazioni - prima;
                for (int j = 0; j < nc; ++j)
                    for (int k = 0; k < n; ++k)
                    {
                        const float v = b.getSample (j, k);
                        tuttoFinito = tuttoFinito && base::finito (v);
                        if (base::finito (v)) massimo = std::max (massimo, static_cast<double> (std::abs (v)));
                    }
                h.p.readSpectrumTap (nullptr, nullptr, 1 << 20);
            }
        }
    prova (tuttoFinito && sporche == 0, "%d blocchi da 0 a 4096, 44,1-192 kHz, mono e stereo, NaN, preset e MIDI a caso: tutto finito, 0 allocazioni (%ld)", blocchi, sporche);
    {
        Host h;
        juce::AudioBuffer<float> vuoto (0, 0);
        juce::MidiBuffer m;
        h.p.processBlock (vuoto, m);
        HypnosisCoreProcessor mai (cartellaProva());
        juce::AudioBuffer<float> b (4, 64);
        b.clear();
        mai.processBlock (b, m);
        prova (true, "blocco senza canali e audio prima della preparazione: nessun blocco");
    }
    {
        // Audio su un thread, grafica, preset, stato e ripreparazione sull'altro.
        Host h (48000.0, true);
        h.p.setVisualsActive (true);
        std::atomic<bool> stop { false }, buono { true };
        std::thread audio ([&]
        {
            Caso q (4);
            juce::AudioBuffer<float> b (4, 128);
            juce::MidiBuffer m;
            while (! stop.load())
            {
                for (int j = 0; j < 4; ++j) for (int k = 0; k < 128; ++k) b.setSample (j, k, 0.3f * q.bip());
                h.p.processBlock (b, m);
                if (! base::finito (b.getSample (0, 5))) buono = false;
            }
        });
        std::vector<float> u (4096), r (4096);
        juce::MemoryBlock s;
        const auto fine = std::chrono::steady_clock::now() + std::chrono::seconds (3);
        int giri = 0;
        while (std::chrono::steady_clock::now() < fine)
        {
            h.p.presets.loadPreset (giri % 48);
            h.p.getStateInformation (s);
            h.p.setStateInformation (s.getData(), static_cast<int> (s.getSize()));
            const int n = h.p.readSpectrumTap (u.data(), r.data(), 4096);
            for (int i = 0; i < n; ++i) if (! base::finito (u[static_cast<std::size_t> (i)])) buono = false;
            if (h.p.presets.isModified()) buono = false;
            ++giri;
        }
        stop = true;
        audio.join();
        prova (buono && giri > 100, "3 s con audio, spettro, preset e stato su due thread insieme (%d giri): tutto finito e coerente", giri);
    }
    {
        // La coda vera deve stare dentro quella dichiarata.
        double peggio = 0.0;
        juce::String chi;
        for (const int i : { 0, 8, 9, 25, 47 })
            for (const double bpm : { 60.0, 138.0 })
            {
                Host h;
                h.p.presets.loadPreset (i);
                h.t.bpm = bpm;
                h.p.reset();
                Segnale l = casse (138, 0.12, 48000.0, 14.0, 0.5), r = l;
                for (std::size_t n = 96000; n < l.size(); ++n) l[n] = r[n] = 0.0f;
                h.passa (l, r);
                std::size_t ultimo = 96000;
                const double soglia = 0.001 * picco (l);
                for (std::size_t n = 96000; n < l.size(); ++n) if (static_cast<double> (std::abs (l[n])) > soglia) ultimo = n;
                const double q = (static_cast<double> (ultimo) - 96000.0) / 48000.0 / h.p.getTailLengthSeconds();
                if (q > peggio) { peggio = q; chi = h.p.presets.getCurrentName(); }
            }
        prova (peggio <= 1.0, "coda a -60 dB sempre entro quella dichiarata all'host (al massimo %.0f %%, %s)", 100.0 * peggio, chi.toRawUTF8());
    }
}

//==================================================================================
double usoCpu (Host& h, int blocco)
{
    const double fs = h.fs;
    const Segnale x = casse (138, 0.12, fs, 1.0, 0.5);
    std::vector<double> t;
    const int totale = std::max (h.p.getTotalNumInputChannels(), h.p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> b (totale, blocco);
    juce::MidiBuffer m;
    for (int giro = 0; giro < 10; ++giro)
    {
        double tot = 0.0;
        for (std::size_t q = 0; q + static_cast<std::size_t> (blocco) <= x.size(); q += static_cast<std::size_t> (blocco))
        {
            for (int j = 0; j < totale; ++j) b.copyFrom (j, 0, x.data() + q, blocco);
            const auto a = std::chrono::steady_clock::now();
            h.p.processBlock (b, m);
            tot += std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count();
        }
        if (giro > 0) t.push_back (100.0 * tot);
    }
    std::sort (t.begin(), t.end());
    return t[t.size() / 2];
}

void prestazioni()
{
    titolo ("PROCESSORE E MEMORIA (mediana di 9 misure, blocchi da 128)");
    for (const double fs : { 48000.0, 96000.0 })
    {
        const double k = fs / 48000.0;
        Host h (fs, true);
        const double normale = usoCpu (h, 128);
        h.p.setVisualsActive (true);
        const double conGrafica = usoCpu (h, 128);
        for (const auto& [i, v] : { std::pair<std::size_t, float> { par::hypnosis, 1.0f }, { par::rumbleMix, 1.0f }, { par::tension, 1.0f }, { par::oversample4x, 1.0f },
                                    { par::cavityOn, 1.0f }, { par::chaosMode, 1.0f }, { par::subPhaseLock, 1.0f } }) h.metti (i, v);
        const double peggiore = usoCpu (h, 128);
        h.p.setVisualsActive (false);
        h.metti (par::bypass, 1.0f);
        const double originale = usoCpu (h, 128);
        prova (peggiore <= limiti::cpu48 * k && originale <= limiti::cpuB * k,
               "%6.0f Hz: preset iniziale %.2f %%, con grafica %.2f %%, tutto al massimo %.2f %% di un core (limite %.1f); in B %.4f %% (limite %.2f)",
               fs, normale, conGrafica, peggiore, limiti::cpu48 * k, originale, limiti::cpuB * k);
        const double mb = static_cast<double> (h.p.getMemoryBytes()) / 1048576.0;
        prova (mb <= limiti::ram48 * k, "%6.0f Hz: memoria audio per istanza %.2f MB (limite %.1f)", fs, mb, limiti::ram48 * k);
    }
}
//==================================================================================
//  SCENARI REALI: tempo, trasporto, esportazione, ripristino, molte istanze, durata, livelli.
//  Soglie scritte prima di misurare.
//==================================================================================
using Valori = PresetManager::Valori;

/** Regolazione "tutto in funzione" usata dagli scenari. */
void tuttoAcceso (Host& h)
{
    for (const auto& [i, v] : { std::pair<std::size_t, float> { par::hypnosis, 0.8f }, { par::hypnosisRate, 1.42f }, { par::chaosMode, 1.0f }, { par::rumbleMix, 0.7f }, { par::rumbleCutoff, 90.0f },
                                { par::rumblePhase, 270.0f }, { par::subPhaseLock, 1.0f }, { par::rumbleDuck, 0.82f }, { par::cavityOn, 1.0f }, { par::cavityModel, 2.0f }, { par::tension, 0.72f }, { par::outputGain, -3.0f } })
        h.metti (i, v);
}

struct Stereo { Segnale l, r; };
Stereo rendi (Host& h, const Stereo& in, int blocco, const Segnale* chiave = nullptr)
{
    Stereo s = in;
    h.passa (s.l, s.r, chiave, blocco);
    return s;
}
bool uguali (const Stereo& a, const Stereo& b) { return identici (a.l, b.l) && identici (a.r, b.r); }
double scartoDb (const Stereo& a, const Stereo& b)
{
    double p = 0.0;
    for (std::size_t i = 0; i < a.l.size(); ++i)
        p = std::max ({ p, static_cast<double> (std::abs (a.l[i] - b.l[i])), static_cast<double> (std::abs (a.r[i] - b.r[i])) });
    return dB (p);
}
Stereo musicaStereo (double fs, double sec)
{
    const auto m = materiali (fs);
    const auto n = static_cast<std::size_t> (fs * sec);
    Stereo s { Segnale (n), Segnale (n) };
    for (std::size_t i = 0; i < n; ++i) { s.l[i] = m[2].l[i % m[2].l.size()]; s.r[i] = m[2].r[i % m[2].r.size()]; }
    return s;
}

/** Stessa musica a blocchi diversi, variabili e in esportazione (non in tempo reale): identica bit per bit. */
void esportazione()
{
    int casi = 0, diversi = 0;
    for (const double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const auto in = musicaStereo (fs, 4.0);
        const Segnale chiave = casse (138.0, 0.12, fs, 4.0, 0.7);
        for (const bool conChiave : { false, true })
        {
            const auto lancia = [&] (int blocco, bool offline, bool variabili)
            {
                Host h (fs, conChiave);
                tuttoAcceso (h);
                h.p.setNonRealtime (offline);
                h.p.reset();
                Stereo s = in;
                if (! variabili)
                {
                    h.passa (s.l, s.r, conChiave ? &chiave : nullptr, blocco);
                    return s;
                }
                Caso c (123);
                for (std::size_t q = 0; q < s.l.size();)
                {
                    const auto n = std::min (s.l.size() - q, static_cast<std::size_t> (1 + c.fino (4096)));
                    Segnale l (s.l.begin() + static_cast<std::ptrdiff_t> (q), s.l.begin() + static_cast<std::ptrdiff_t> (q + n)), r (s.r.begin() + static_cast<std::ptrdiff_t> (q), s.r.begin() + static_cast<std::ptrdiff_t> (q + n)), k;
                    if (conChiave) k.assign (chiave.begin() + static_cast<std::ptrdiff_t> (q), chiave.begin() + static_cast<std::ptrdiff_t> (q + n));
                    h.passa (l, r, conChiave ? &k : nullptr, 4096);
                    std::copy (l.begin(), l.end(), s.l.begin() + static_cast<std::ptrdiff_t> (q));
                    std::copy (r.begin(), r.end(), s.r.begin() + static_cast<std::ptrdiff_t> (q));
                    q += n;
                }
                return s;
            };
            const auto rif = lancia (512, false, false);
            for (const int blocco : { 16, 64, 1024, 4096 })
            {
                ++casi;
                diversi += uguali (rif, lancia (blocco, blocco >= 1024, false)) ? 0 : 1;
            }
            ++casi;
            diversi += uguali (rif, lancia (0, true, true)) ? 0 : 1;
        }
    }
    prova (diversi == 0, "esportazione: blocchi 16-4096, variabili e non in tempo reale, 44,1-192 kHz, con e senza chiave: %d confronti, %d diversi (limite: identici bit per bit)", casi, diversi);
}

/** BPM in rampa e a salti, trasporto, mono. */
void trasporto()
{
    {
        Host h;
        tuttoAcceso (h);
        h.metti (par::chaosMode, 0.0f);
        Segnale l = seno (200.0, 48000.0, 14.0, 0.25), r = l;
        Caso c (8);
        h.passa (l, r, nullptr, 256, [&] (std::size_t q, juce::MidiBuffer&)
        {
            const double t = static_cast<double> (q) / 48000.0;
            h.t.bpm = t < 8.0 ? 90.0 + 12.0 * t : (q % 24576 < 12288 ? 60.0 : 174.0) + static_cast<double> (c.uno());
        });
        const double hf = piccoHf (l, 48000.0, 1.0);
        prova (finiti (l) && finiti (r) && picco (l) < 1.0 && hf < limiti::clickHf, "BPM in rampa 90-186 e poi a salti 60/174 mentre suona: residuo sopra 5 kHz %.1f dBFS (limite -80), picco %.1f dBFS", hf, dB (picco (l)));
    }
    {
        const auto in = musicaStereo (48000.0, 8.0);
        const auto lancia = [&] (bool muovi)
        {
            Host h;
            tuttoAcceso (h);
            h.p.reset();
            Stereo s = in;
            h.passa (s.l, s.r, nullptr, 480, [&] (std::size_t q, juce::MidiBuffer&) { h.t.suona = ! muovi || (q / 9600) % 3 != 1; });
            return s;
        };
        prova (uguali (lancia (false), lancia (true)), "stop e play ripetuti (chiave interna, senza note): il suono non salta e non cambia (identico bit per bit)");
    }
    {
        const auto in = musicaStereo (48000.0, 6.0);
        Stereo mono = in;
        mono.r = mono.l;
        Host s (48000.0), m (48000.0, false, 1, 1);
        tuttoAcceso (s); tuttoAcceso (m);
        s.p.reset(); m.p.reset();
        const auto a = rendi (s, mono, 512);
        const auto b = rendi (m, mono, 512);
        Segnale somma (a.l.size());
        for (std::size_t i = 0; i < somma.size(); ++i) somma[i] = 0.5f * (a.l[i] + a.r[i]);
        double p = 0.0;
        for (std::size_t i = 0; i < somma.size(); ++i) p = std::max (p, static_cast<double> (std::abs (somma[i] - b.l[i])));
        prova (finiti (b.l) && dB (p) < -90.0, "istanza mono contro somma mono dell'istanza stereo: scarto %.1f dBFS (limite -90)", dB (p));
    }
    {
        Host h (48000.0, true, 2, 1);        // traccia mono con chiave stereo
        tuttoAcceso (h);
        h.metti (par::scSource, 2.0f);
        Segnale l (96000, 0.0f), r = l;
        const Segnale k = casse (138.0, 0.12, 48000.0, 2.0, 1.0);
        h.passa (l, r, &k, 128);
        prova (picco (l) <= 0.0, "traccia mono con chiave stereo a 0 dBFS e ingresso muto: uscita zero esatto (picco %.1e)", picco (l));
    }
}

/** Salvataggio e riapertura; la stessa istanza gia' usata deve rendere come una nuova. */
void ripristino()
{
    const auto in = musicaStereo (48000.0, 6.0);
    int casi = 0, diversi = 0, usateDiverse = 0;
    double peggio = -400.0;
    for (const int preset : { 0, 8, 12, 27, 33, 47 })
    {
        Host a;
        a.p.presets.loadPreset (preset);
        a.metti (par::oversample4x, preset % 2 == 0 ? 1.0f : 0.0f);
        a.p.prepareToPlay (48000.0, 512);
        const auto rifA = rendi (a, in, 512);
        juce::MemoryBlock stato;
        a.p.getStateInformation (stato);

        Host b;                                  // istanza nuova
        b.p.setStateInformation (stato.getData(), static_cast<int> (stato.getSize()));
        b.p.prepareToPlay (48000.0, 512);
        const auto nuova = rendi (b, in, 512);
        ++casi;
        diversi += uguali (rifA, nuova) ? 0 : 1;

        Host c;                                  // istanza gia' usata con altro
        c.p.presets.loadPreset ((preset + 17) % 48);
        c.t.bpm = 90.0;
        (void) rendi (c, in, 256);
        c.t.bpm = 138.0;
        c.p.setStateInformation (stato.getData(), static_cast<int> (stato.getSize()));
        c.p.prepareToPlay (48000.0, 512);
        const auto usata = rendi (c, in, 512);
        peggio = std::max (peggio, scartoDb (rifA, usata));
        usateDiverse += scartoDb (rifA, usata) > -120.0 ? 1 : 0;
    }
    prova (diversi == 0, "salva e riapri in un'istanza nuova (%d preset, anche col 4x): stessa resa bit per bit (%d diverse)", casi, diversi);
    prova (usateDiverse == 0, "istanza gia' usata con un altro suono, poi stato e ripreparazione: resa come la nuova (scarto peggiore %.0f dBFS, limite -120)", peggio);
}

/** Tutti i parametri automatizzati insieme. */
void tuttiInsieme()
{
    Host h (48000.0, true);
    h.p.setVisualsActive (true);
    Caso c (31);
    const auto in = musicaStereo (48000.0, 40.0);
    Stereo s = in;
    const Segnale k = casse (138.0, 0.12, 48000.0, 40.0, 0.7);
    h.passa (s.l, s.r, &k, 128, [&] (std::size_t, juce::MidiBuffer& m)
    {
        for (std::size_t i = 0; i < par::voci.size(); ++i)
            if (c.fino (6) == 0)
                h.p.apvts.getParameter (par::voci[i].id)->setValueNotifyingHost (c.uno());
        if (c.fino (20) == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), c.fino (128));
        h.t.bpm = 100.0 + 70.0 * static_cast<double> (c.uno());
        h.t.suona = c.fino (200) != 0;
        h.p.readSpectrumTap (nullptr, nullptr, 1 << 20);
    });
    const double p = std::max (picco (s.l), picco (s.r));
    prova (finiti (s.l) && finiti (s.r) && dB (p) < 18.0 && h.sporche == 0, "40 s con tutti i 20 parametri, BPM, trasporto e note a caso: tutto finito, picco %+.1f dBFS (limite +18), allocazioni %ld", dB (p), h.sporche);
}

double memoriaPrivataMB()
{
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX m {};
    m.cb = sizeof (m);
    if (K32GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&m), sizeof (m)))
        return static_cast<double> (m.PrivateUsage) / 1048576.0;
   #elif JUCE_MAC
    task_vm_info_data_t m {};
    mach_msg_type_number_t quante = TASK_VM_INFO_COUNT;
    if (task_info (mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t> (&m), &quante) == KERN_SUCCESS)
        return static_cast<double> (m.phys_footprint) / 1048576.0;
   #endif
    return 0.0;
}

void ventiIstanze()
{
    constexpr int quante = 20;
    const auto in = musicaStereo (48000.0, 4.0);
    const double prima = memoriaPrivataMB();
    std::vector<std::unique_ptr<Host>> h;
    for (int i = 0; i < quante; ++i)
    {
        h.push_back (std::make_unique<Host>());
        h.back()->p.presets.loadPreset ((i * 7) % 48);
        h.back()->p.prepareToPlay (48000.0, 256);
    }
    const double memoria = (memoriaPrivataMB() - prima) / quante;
    std::vector<Stereo> uscite (quante);
    const auto a = std::chrono::steady_clock::now();
    std::array<std::thread, 4> t;
    for (int j = 0; j < 4; ++j)
        t[static_cast<std::size_t> (j)] = std::thread ([&, j]
        {
            for (int i = j; i < quante; i += 4)
                uscite[static_cast<std::size_t> (i)] = rendi (*h[static_cast<std::size_t> (i)], in, 256);
        });
    for (auto& x : t) x.join();
    const double secondi = std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count();
    int interferite = 0;
    for (int i = 0; i < quante; ++i)
    {
        Host sola;
        sola.p.presets.loadPreset ((i * 7) % 48);
        sola.p.prepareToPlay (48000.0, 256);
        interferite += uguali (rendi (sola, in, 256), uscite[static_cast<std::size_t> (i)]) ? 0 : 1;
    }
    const double quota = 100.0 * secondi * 4.0 / 4.0;          // 4 s di audio, 4 fili
    prova (interferite == 0, "20 istanze insieme su 4 fili: %d diverse da quando suonano da sole", interferite);
    prova (quota / 4.0 < 80.0 && memoria < 4.0, "20 istanze: %.2f s per 4 s di audio su 4 fili (%.0f %% di un core in tutto, limite 80), %.2f MB ciascuna (limite 4)", secondi, 100.0 * secondi, memoria);
}

/** Un'ora di audio di fila. */
void unOra()
{
    Host h (48000.0, true);
    tuttoAcceso (h);
    h.p.prepareToPlay (48000.0, 512);
    const auto loop = musicaStereo (48000.0, 16.0 * 60.0 / bpmPreset);
    const Segnale k = casse (138.0, 0.12, 48000.0, 16.0 * 60.0 / bpmPreset, 0.7);
    juce::AudioBuffer<float> b (4, 512);
    juce::MidiBuffer m;
    const long long totale = 3600LL * 48000 / 512;
    double memoriaDopo = 0.0, somma = 0.0, picchi = 0.0, continua = 0.0, minimo = 1.0e9, massimo = -1.0e9;
    long sporche = 0;
    bool finito = true;
    long long contati = 0;
    std::size_t q = 0;
    for (long long n = 0; n < totale; ++n)
    {
        for (int i = 0; i < 512; ++i, q = (q + 1) % loop.l.size())
        {
            b.setSample (0, i, loop.l[q]); b.setSample (1, i, loop.r[q]);
            b.setSample (2, i, k[q]); b.setSample (3, i, k[q]);
        }
        const long prima = allocazioni;
        h.p.processBlock (b, m);
        sporche += allocazioni - prima;
        for (int i = 0; i < 512; ++i)
        {
            const float v = b.getSample (0, i);
            finito = finito && base::finito (v);
            somma += static_cast<double> (v) * static_cast<double> (v);
            continua += static_cast<double> (v);
            picchi = std::max (picchi, static_cast<double> (std::abs (v)));
        }
        contati += 512;
        if (contati >= 48000 * 60)                                 // livello minuto per minuto
        {
            const double liv = 10.0 * std::log10 (somma / static_cast<double> (contati) + 1.0e-30);
            minimo = std::min (minimo, liv); massimo = std::max (massimo, liv);
            somma = 0.0;
            continua = std::abs (continua / static_cast<double> (contati));
            contati = 0;
        }
        if (n == 1000) memoriaDopo = memoriaPrivataMB();
    }
    const double cresciuta = memoriaPrivataMB() - memoriaDopo;
    prova (finito && sporche == 0 && cresciuta < 1.0 && massimo - minimo < 1.5 && dB (picchi) < 6.0,
           "un'ora di audio: tutto finito, 0 allocazioni (%ld), memoria %+.2f MB (limite 1), livello al minuto fra %.2f e %.2f dB (limite 1,5 di differenza), picco %+.1f dBFS",
           sporche, cresciuta, minimo, massimo, dB (picchi));
}

/** Tutti i preset a -18, -6 e 0 dBFS. */
void livelliDeiPreset()
{
    const auto m = materiali (48000.0);
    for (const double livello : { -18.0, -6.0, 0.0 })
    {
        const auto g = static_cast<float> (std::pow (10.0, (livello + 6.0) / 20.0));
        double peggioVolume = 0.0, peggioMateriale = 0.0, picchi = -400.0;
        int oltre = 0;
        juce::String chiPicco, chiVolume;
        for (int i = 0; i < 48; ++i)
        {
            std::array<double, 3> dv {};
            double pp = 0.0;
            for (std::size_t k = 0; k < 3; ++k)
            {
                Stereo in { m[k].l, m[k].r };
                for (auto& v : in.l) v *= g;
                for (auto& v : in.r) v *= g;
                Host h;
                h.t.bpm = bpmPreset;
                h.p.presets.loadPreset (i);
                h.p.reset();
                const auto s = rendi (h, in, 256);
                dv[k] = volume (s.l, s.r) - volume (in.l, in.r);
                pp = std::max ({ pp, picco (s.l), picco (s.r) });
            }
            const double media = (dv[0] + dv[1] + dv[2]) / 3.0, largo = std::max ({ std::abs (dv[0]), std::abs (dv[1]), std::abs (dv[2]) });
            if (std::abs (media) > peggioVolume) { peggioVolume = std::abs (media); chiVolume = PresetManager::getFactoryInfo (i).nome; }
            peggioMateriale = std::max (peggioMateriale, largo);
            if (dB (pp) > picchi) { picchi = dB (pp); chiPicco = PresetManager::getFactoryInfo (i).nome; }
            oltre += dB (pp) > 0.0 ? 1 : 0;
        }
        prova (peggioVolume <= limiti::volumePreset && peggioMateriale <= limiti::volumeMateriale && picchi - livello <= 6.0,
               "48 preset con ingresso a %3.0f dBFS: volume al massimo %.2f dB (%s, limite 1,5), materiale %.2f (limite 3); picco %+.1f dBFS (%s, limite ingresso +6); %d sopra 0 dBFS",
               livello, peggioVolume, chiVolume.toRawUTF8(), peggioMateriale, picchi, chiPicco.toRawUTF8(), oltre);
    }
}

/** "--livelli [parametro=valore ...]": tabella del volume di ogni preset a -18, -6 e 0 dBFS, non e' una prova.
    I parametri indicati sostituiscono quelli del preset: spegnendo uno stadio si vede quanto pesa. */
void tabellaLivelli (int quanti, char** argomenti)
{
    const auto m = materiali (48000.0);
    std::printf ("preset;output");
    for (const int liv : { -18, -6, 0 }) std::printf (";media%d;cassa%d;basso%d;loop%d;picco%d", liv, liv, liv, liv, liv);
    std::printf ("\n");
    for (int i = 0; i < 48; ++i)
    {
        std::printf ("%s;%.1f", PresetManager::getFactoryInfo (i).nome.toRawUTF8(), static_cast<double> (PresetManager::getFactoryValues (i)[par::outputGain]));
        for (const double livello : { -18.0, -6.0, 0.0 })
        {
            const auto g = static_cast<float> (std::pow (10.0, (livello + 6.0) / 20.0));
            std::array<double, 3> dv {};
            double pp = 0.0;
            for (std::size_t k = 0; k < 3; ++k)
            {
                Stereo in { m[k].l, m[k].r };
                for (auto& v : in.l) v *= g;
                for (auto& v : in.r) v *= g;
                Host h;
                h.t.bpm = bpmPreset;
                h.p.presets.loadPreset (i);
                for (int a = 2; a < quanti; ++a)
                {
                    const juce::String t (argomenti[a]);
                    for (std::size_t q = 0; q < par::voci.size(); ++q)
                        if (t.upToFirstOccurrenceOf ("=", false, false) == par::voci[q].id)
                            h.metti (q, t.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
                }
                h.p.reset();
                const auto s = rendi (h, in, 256);
                dv[k] = volume (s.l, s.r) - volume (in.l, in.r);
                pp = std::max ({ pp, picco (s.l), picco (s.r) });
            }
            std::printf (";%.2f;%.2f;%.2f;%.2f;%.2f", (dv[0] + dv[1] + dv[2]) / 3.0, dv[0], dv[1], dv[2], dB (pp));
        }
        std::printf ("\n");
    }
}

/** Energia sotto 110 Hz. */
double sotto110 (const Segnale& x, std::size_t da, std::size_t passo, std::size_t lunga)
{
    std::array<base::Svf, 2> s;
    base::SvfCoef c;
    c.imposta (std::tan (pi * 110.0 / 48000.0), std::sqrt (2.0));
    double e = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        s[0].passo (static_cast<double> (x[i]), c);
        s[1].passo (s[0].basso, c);
        if (i >= da && (i - da) % passo < lunga) e += s[1].basso * s[1].basso;
    }
    return e;
}

/** Il rumble toglie energia alla cassa? Sotto la cassa (primi 120 ms di ogni quarto) e sull'intera battuta. */
void cassaERumble()
{
    const double fs = 48000.0, sec = 16.0 * 60.0 / bpmPreset, quarto = fs * 60.0 / bpmPreset;
    auto m = materiali (fs);
    std::vector<Materiale> mm (m.begin(), m.end());
    for (const auto& [hz, nome] : { std::pair<double, const char*> { 43.0, "cassa 43 Hz" }, { 55.0, "cassa 55 Hz" }, { 65.0, "cassa 65 Hz" } })
    {
        Segnale x (static_cast<std::size_t> (fs * sec));
        double f = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n)
        {
            const double t = std::fmod (static_cast<double> (n) / fs, 60.0 / bpmPreset);
            f = t < 0.5 / fs ? 0.0 : f + 2.0 * pi * (hz + 180.0 * std::exp (-t / 0.02)) / fs;
            x[n] = static_cast<float> (0.5 * std::sin (f) * std::exp (-t / 0.18) * std::min (1.0, t / 0.0005));
        }
        mm.push_back ({ nome, x, x });
    }
    double peggioSotto = 100.0, peggioTutto = 100.0, bunkerSotto = 100.0, bunkerTutto = 100.0;
    int netti = 0, coppie = 0;
    juce::String chi, elenco;
    for (int i = 0; i < 48; ++i)
    {
        const auto v = PresetManager::getFactoryValues (i);
        if (v[par::rumbleMix] <= 0.0f) continue;
        const auto nome = PresetManager::getFactoryInfo (i).nome;
        for (const auto& q : mm)
        {
            Host h (fs);
            h.t.bpm = bpmPreset;
            h.p.presets.loadPreset (i);
            h.metti (par::outputGain, 0.0f);         // conta il rumble, non il volume del preset
            h.p.reset();
            const auto s = rendi (h, { q.l, q.r }, 256);
            Segnale mi (q.l.size()), mo = mi;
            for (std::size_t n = 0; n < mi.size(); ++n) { mi[n] = 0.5f * (q.l[n] + q.r[n]); mo[n] = 0.5f * (s.l[n] + s.r[n]); }
            const auto da = mi.size() / 4;
            const auto p = static_cast<std::size_t> (quarto), lunga = static_cast<std::size_t> (0.120 * fs);
            const double a = 10.0 * std::log10 (sotto110 (mo, da, p, lunga) / sotto110 (mi, da, p, lunga));
            const double b = 10.0 * std::log10 (sotto110 (mo, da, p, p) / sotto110 (mi, da, p, p));
            ++coppie;
            if (a < -1.0 || b < -0.5) { ++netti; if (! elenco.contains (nome)) elenco << nome << "; "; }
            if (a < peggioSotto) { peggioSotto = a; chi = nome + " / " + q.nome; }
            peggioTutto = std::min (peggioTutto, b);
            if (nome == "DEEP BUNKER RUMBLE")
            {
                bunkerSotto = std::min (bunkerSotto, a); bunkerTutto = std::min (bunkerTutto, b);
                std::printf ("         DEEP BUNKER, %-12s: sotto 110 Hz durante la cassa %+.2f dB, sull'intera battuta %+.2f dB, correlazione %+.2f\n", q.nome, a, b, static_cast<double> (h.p.getSubCorrelation()));
            }
        }
    }
    prova (netti == 0, "rumble contro cassa, %d coppie preset-materiale: %d tolgono energia in modo netto (limiti -1 dB sotto la cassa, -0,5 sulla battuta); peggiore %+.2f dB (%s), battuta %+.2f; DEEP BUNKER %+.2f e %+.2f %s",
           coppie, netti, peggioSotto, chi.toRawUTF8(), peggioTutto, bunkerSotto, bunkerTutto, elenco.toRawUTF8());
}

//--- corpo del rumble (E035) ------------------------------------------------------------
/** Cassa accordata: parte 180 Hz piu' in alto e scende; "calo" = quanto e' lunga. */
Segnale cassaAccordata (double hz, double bpm, double calo, int colpi)
{
    const double fs = 48000.0;
    Segnale x (static_cast<std::size_t> (fs * colpi * 60.0 / bpm));
    double f = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        const double t = std::fmod (static_cast<double> (n) / fs, 60.0 / bpm);
        f = t < 0.5 / fs ? 0.0 : f + 2.0 * pi * (hz + 180.0 * std::exp (-t / 0.02)) / fs;
        x[n] = static_cast<float> (0.5 * std::sin (f) * std::exp (-t / calo) * std::min (1.0, t / 0.0005));
    }
    return x;
}
/** Energia 30-120 Hz nei primi 100 ms di ogni colpo e nel resto del quarto, saltando i primi 4 colpi. */
std::array<double, 2> corpo (const Segnale& x, double bpm)
{
    const double fs = 48000.0, quarto = 60.0 / bpm;
    std::array<base::Svf, 4> s;
    base::SvfCoef su, giu;
    su.imposta (std::tan (pi * 30.0 / fs), std::sqrt (2.0));
    giu.imposta (std::tan (pi * 120.0 / fs), std::sqrt (2.0));
    std::array<double, 2> e {};
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        s[0].passo (static_cast<double> (x[i]), giu);
        s[1].passo (s[0].basso, giu);
        s[2].passo (s[1].basso, su);
        const double a = s[2].alto (s[1].basso, su);
        s[3].passo (a, su);
        const double y = s[3].alto (a, su), t = static_cast<double> (i) / fs;
        if (t >= 4.0 * quarto) e[std::fmod (t, quarto) < 0.100 ? 0 : 1] += y * y;
    }
    return e;
}
/** E035: i preset che per nome promettono peso non devono togliere corpo fra un colpo e l'altro, con nessuna
    accordatura della cassa da 43 a 65 Hz. Limiti scritti prima della misura: 0 dB, DEEP BUNKER RUMBLE almeno +2. */
void corpoDeiPreset()
{
    int sotto = 0, casi = 0;
    double peggio = 100.0, bunker = 100.0;
    juce::String chi, elenco;
    for (const char* nome : { "QUIET PRESSURE", "DEEP BUNKER RUMBLE", "BLACK CISTERN", "VAULT NINE", "BURIED ENGINE", "NO DAYLIGHT", "PRESSURE DOOR", "SUB HAZE", "COUNTERWEIGHT" })
    {
        int i = 0;
        while (i < 48 && PresetManager::getFactoryInfo (i).nome != nome) ++i;
        for (int hz = 43; hz <= 65; ++hz, ++casi)
        {
            const auto in = cassaAccordata (hz, 128.0, 0.18, 12);
            Host h;
            h.t.bpm = 128.0;
            const bool caricato = h.p.presets.loadPreset (i).ok();
            h.metti (par::outputGain, 0.0f);             // conta il rumble, non il volume del preset
            h.p.reset();
            const auto s = rendi (h, { in, in }, 256);
            Segnale u (in.size());
            for (std::size_t n = 0; n < in.size(); ++n) u[n] = 0.5f * (s.l[n] + s.r[n]);
            const double d = caricato ? 10.0 * std::log10 (corpo (u, 128.0)[1] / corpo (in, 128.0)[1]) : -100.0;
            const bool eBunker = std::strcmp (nome, "DEEP BUNKER RUMBLE") == 0;
            if (eBunker) bunker = std::min (bunker, d);
            if (d < (eBunker ? 2.0 : 0.0)) { ++sotto; elenco << nome << " " << hz << " Hz " << juce::String (d, 1) << "; "; }
            if (d < peggio) { peggio = d; chi = juce::String (nome) + " a " + juce::String (hz) + " Hz"; }
        }
    }
    prova (sotto == 0, "E035 - corpo 30-120 Hz fra un colpo e l'altro, 9 preset di peso x 23 accordature: %d su %d sotto il limite; minimo %+.2f dB (%s, limite 0), DEEP BUNKER RUMBLE %+.2f (limite +2) %s",
           sotto, casi, peggio, chi.toRawUTF8(), bunker, elenco.toRawUTF8());
}

/** "--rumble [da=N] [a=N] [fitta=1] [parametro=valore ...]": corpo aggiunto da ogni preset, non e' una prova. */
void tabellaRumble (int quanti, char** argomenti)
{
    const auto valore = [&] (const char* chi, int riserva)
    {
        for (int a = 2; a < quanti; ++a)
            if (juce::String (argomenti[a]).upToFirstOccurrenceOf ("=", false, false) == chi)
                return juce::String (argomenti[a]).fromFirstOccurrenceOf ("=", false, false).getIntValue();
        return riserva;
    };
    const auto db10 = [] (double a, double b) { return 10.0 * std::log10 (std::max (a, 1.0e-20) / std::max (b, 1.0e-20)); };
    std::vector<double> note { 45.0, 49.0, 52.0, 55.0, 58.0, 62.0 };
    if (valore ("fitta", 0) == 1)
    {
        note.clear();
        for (int hz = 43; hz <= 65; ++hz) note.push_back (hz);
    }
    std::printf ("preset;caso;hz;bpm;pausa;attacco;picco;soloRumble;correlazione\n");
    for (int i = valore ("da", 0); i < valore ("a", 48); ++i)
        for (const int caso : { 0, 1, 2 })                  // cassa lunga, cassa corta, basso continuo con la cassa sulla chiave
            for (const double bpm : { 128.0, 140.0 })
                for (const double hz : note)
                {
                    const auto cassa = cassaAccordata (hz, bpm, caso == 1 ? 0.09 : 0.18, 12);
                    Segnale in = cassa;
                    if (caso == 2)
                        for (std::size_t n = 0; n < in.size(); ++n)
                        {
                            const double w = 2.0 * pi * hz * static_cast<double> (n) / 48000.0;
                            in[n] = static_cast<float> (0.18 * std::sin (w) + 0.06 * std::sin (2.0 * w + 0.6) + 0.03 * std::sin (3.0 * w));
                        }
                    std::array<Segnale, 2> u;
                    double corr = 0.0;
                    for (std::size_t k = 0; k < 2; ++k)     // 0 = preset, 1 = lo stesso senza rumble
                    {
                        Host h (48000.0, caso == 2);
                        h.t.bpm = bpm;
                        h.p.presets.loadPreset (i);
                        for (int a = 2; a < quanti; ++a)
                            for (std::size_t q = 0; q < par::voci.size(); ++q)
                                if (juce::String (argomenti[a]).upToFirstOccurrenceOf ("=", false, false) == par::voci[q].id)
                                    h.metti (q, juce::String (argomenti[a]).fromFirstOccurrenceOf ("=", false, false).getFloatValue());
                        h.metti (par::outputGain, 0.0f);
                        if (k == 1) h.metti (par::rumbleMix, 0.0f);
                        h.p.reset();
                        const auto s = rendi (h, { in, in }, 256, caso == 2 ? &cassa : nullptr);
                        u[k].resize (in.size());
                        for (std::size_t n = 0; n < in.size(); ++n) u[k][n] = 0.5f * (s.l[n] + s.r[n]);
                        if (k == 0) corr = static_cast<double> (h.p.getSubCorrelation());
                    }
                    Segnale solo (in.size()), somma = u[0], prima = in;
                    for (std::size_t n = 0; n < in.size(); ++n) solo[n] = u[0][n] - u[1][n];
                    const auto eIn = corpo (in, bpm), eOut = corpo (u[0], bpm), eSolo = corpo (solo, bpm);
                    if (caso == 2)
                        for (std::size_t n = 0; n < in.size(); ++n) { somma[n] += cassa[n]; prima[n] += cassa[n]; }
                    const auto a0 = corpo (prima, bpm), a1 = corpo (somma, bpm);
                    std::printf ("%s;%d;%.0f;%.0f;%.2f;%.2f;%.2f;%.2f;%.2f\n", PresetManager::getFactoryInfo (i).nome.toRawUTF8(), caso, hz, bpm,
                                 db10 (eOut[1], eIn[1]), db10 (a1[0], a0[0]), dB (picco (somma)) - dB (picco (prima)), db10 (eSolo[1], eIn[1]), corr);
                }
}

/** Cartelle mancanti, impossibili, con accenti; file di sola lettura. */
void cartelle()
{
    const auto base = cartellaProva().getChildFile (juce::String::fromUTF8 ("Cartella con spazi \xc3\xa8 \xc3\xb1 \xe6\x97\xa5"));
    const auto dentro = base.getChildFile ("non ancora creata");
    bool creato = false, riletto = false, soloLettura = false, impossibile = false;
    const juce::String nome = juce::String::fromUTF8 ("Citt\xc3\xa0 sotterranea");
    {
        HypnosisCoreProcessor p (dentro);
        const bool vuota = p.presets.getNumPresets() == 48 && ! dentro.exists();
        creato = vuota && p.presets.saveUserPreset (nome, false).ok() && dentro.getChildFile (nome + PresetManager::estensione).existsAsFile();
        HypnosisCoreProcessor q (dentro);
        riletto = q.presets.getNumPresets() == 49 && q.presets.loadPreset (48).ok();
        const auto f = dentro.getChildFile (nome + PresetManager::estensione);
        const auto prima = f.loadFileAsString();
        f.setReadOnly (true);
        p.apvts.getParameter ("tension")->setValueNotifyingHost (0.9f);
        const auto r = p.presets.saveUserPreset (nome, true);
        soloLettura = ! r.ok() && r.messaggio.isNotEmpty() && f.loadFileAsString() == prima && dentro.getNumberOfChildFiles (juce::File::findFiles) == 1;
        f.setReadOnly (false);
        f.deleteFile();
    }
    {
        const auto file = base.getChildFile ("sono un file");
        file.replaceWithText ("x");
        HypnosisCoreProcessor p (file);                 // la "cartella" dei preset non si puo' creare
        const auto r = p.presets.saveUserPreset ("prova", false);
        impossibile = p.presets.getNumPresets() == 48 && ! r.ok() && r.messaggio.isNotEmpty() && p.presets.loadNext().ok();
        file.deleteFile();
    }
    dentro.deleteFile();
    base.deleteFile();
    cartellaProva().deleteFile();
    prova (creato && riletto && soloLettura && impossibile, "cartella inesistente con accenti e ideogrammi (%d, riletta %d), preset di sola lettura rifiutato senza toccarlo (%d), cartella impossibile: messaggio e il resto funziona (%d)",
           creato ? 1 : 0, riletto ? 1 : 0, soloLettura ? 1 : 0, impossibile ? 1 : 0);
}

/** La stessa istanza ripreparata a frequenze e blocchi sempre piu' piccoli (buffer che si restringono). */
void frequenzeDecrescenti()
{
    Host h (192000.0, true);
    tuttoAcceso (h);
    bool finito = true;
    int quante = 0;
    for (const double fs : { 192000.0, 96000.0, 88200.0, 48000.0, 44100.0, 22050.0 })
        for (const int blocco : { 4096, 1024, 16 })
        {
            h.fs = fs;
            h.p.setRateAndBufferSizeDetails (fs, blocco);
            h.p.prepareToPlay (fs, blocco);
            const Segnale k = casse (138.0, 0.12, fs, 0.5, 1.0);
            Segnale l = k, r = k;
            h.passa (l, r, &k, blocco);
            for (std::size_t i = 0; i < l.size(); ++i) finito = finito && std::isfinite (l[i]) && std::abs (l[i]) < 8.0f;
            ++quante;
        }
    prova (finito, "stessa istanza da 192 a 22,05 kHz e blocchi da 4096 a 16: %d ripreparazioni, tutto finito", quante);
}

void scenari()
{
    titolo ("SCENARI REALI");
    esportazione();
    trasporto();
    ripristino();
    tuttiInsieme();
    ventiIstanze();
    unOra();
    livelliDeiPreset();
    cassaERumble();
    corpoDeiPreset();
    cartelle();
    frequenzeDecrescenti();
}

} // namespace

//==================================================================================
int main (int quanti, char** argomenti)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    const juce::ScopedJuceInitialiser_GUI juceAcceso;
    std::printf ("HYPNOSIS CORE - prove del plugin - %s\n", juce::SystemStats::getJUCEVersion().toRawUTF8());
    if (quanti > 1 && std::strcmp (argomenti[1], "--tara") == 0)
    {
        presetDiFabbrica (true);
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--livelli") == 0)
    {
        tabellaLivelli (quanti, argomenti);
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--corpo") == 0)
    {
        cassaERumble();
        corpoDeiPreset();
        return fallite == 0 ? 0 : 1;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--rumble") == 0)
    {
        tabellaRumble (quanti, argomenti);
        return 0;
    }
    parametri();
    collegamenti();
    tempo();
    sidechain();
    note();
    confronto();
    presetDiFabbrica (false);
    presetPersonali();
    stato();
    grafica();
    robustezza();
    prestazioni();
    scenari();
    std::printf ("\nESITO: %s (%d su %d)\n", fallite == 0 ? "TUTTE SUPERATE" : "CI SONO PROVE FALLITE", superate, superate + fallite);
    return fallite == 0 ? 0 : 1;
}
