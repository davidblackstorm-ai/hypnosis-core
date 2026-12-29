#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  HypnoticEngine.h : micro-variazioni organiche guidate da un attrattore di Lorenz.
//
//  Il file contiene anche i mattoni comuni (namespace hypnosis::base) usati da
//  RumbleShaper.h e TensionMacro.h: parametri ammorbiditi, filtri TPT, soft-clip,
//  sovracampionamento 4x. Tutto e' header-only, solo C++17 e juce_audio_basics.
//
//  Regole valide per tutti i moduli:
//   - prepare() alloca; process() non alloca, non blocca, non scrive su disco;
//   - i setter e process() si chiamano dal thread audio (setter una volta per blocco);
//   - i metodi "lock-free" si possono leggere dal thread grafico.
//==============================================================================
#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace hypnosis
{
namespace base
{
constexpr double pi = 3.14159265358979323846;

/** Controllo sui bit: resta valido anche se qualcuno compila con matematica "veloce". */
inline bool finito (double v) noexcept
{
    std::uint64_t b = 0;
    std::memcpy (&b, &v, sizeof (b));
    return (b & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}

/** Ingresso audio: NaN/Inf diventano silenzio, valori assurdi limitati a +36 dBFS. */
inline float sanifica (float v) noexcept
{
    std::uint32_t b = 0;
    std::memcpy (&b, &v, sizeof (b));
    if ((b & 0x7f800000u) == 0x7f800000u)
        return 0.0f;
    return std::min (64.0f, std::max (-64.0f, v));
}

inline double limita (double v, double lo, double hi) noexcept { return std::min (hi, std::max (lo, v)); }

inline double frequenzaValida (double fs) noexcept
{
    return finito (fs) && fs > 0.0 ? limita (fs, 8000.0, 768000.0) : 44100.0;
}

/** tan(x) in serie: errore relativo < 2e-6 fino a x = 0,45 (tutte le frequenze usate qui).
    Costa poche moltiplicazioni, quindi i filtri si aggiornano a ogni campione, senza gradini. */
inline double tanVeloce (double x) noexcept
{
    const double q = x * x;
    return x * (1.0 + q * (1.0 / 3.0 + q * (2.0 / 15.0 + q * (17.0 / 315.0
             + q * (62.0 / 2835.0 + q * (1382.0 / 155925.0))))));
}

inline double gTpt (double hz, double fs) noexcept { return tanVeloce (std::min (0.6, pi * hz / fs)); }

inline double coefUnPolo (double tauSecondi, double fs) noexcept { return 1.0 - std::exp (-1.0 / (tauSecondi * fs)); }

//==============================================================================
/** juce::SmoothedValue seguito da un polo: la rampa lineare da sola ha spigoli udibili.
    Appena preparato salta subito al valore richiesto, poi si muove sempre in modo morbido.
    Arriva esattamente al valore finale dopo circa 5 volte la rampa. */
class Morbido
{
public:
    explicit Morbido (double iniziale = 0.0) : y (iniziale) { sv.setCurrentAndTargetValue (iniziale); }

    void prepara (double fs, double rampaSecondi)
    {
        sv.reset (fs, rampaSecondi);
        c = coefUnPolo (rampaSecondi * 0.25, fs);
        salta();
    }

    /** Va al valore finale e accetta il prossimo valore senza rampa. */
    void salta() noexcept
    {
        y = sv.getTargetValue();
        sv.setCurrentAndTargetValue (y);
        fermo = true;
        fresco = true;
    }

    void imposta (double v) noexcept
    {
        if (! finito (v))
            return;
        if (fresco)
        {
            sv.setCurrentAndTargetValue (v);
            y = v;
        }
        else if (v < sv.getTargetValue() || v > sv.getTargetValue())
        {
            sv.setTargetValue (v);
            fermo = false;
        }
    }

    double prossimo() noexcept
    {
        fresco = false;
        if (fermo)
            return y;
        const double x = sv.getNextValue();
        y += c * (x - y);
        if (! sv.isSmoothing() && std::abs (x - y) < 1.0e-7)
        {
            y = x;
            fermo = true;
        }
        return y;
    }

    double valore() const noexcept    { return y; }
    double obiettivo() const noexcept { return sv.getTargetValue(); }
    bool eFermo() const noexcept      { return fermo; }
    bool spento() const noexcept      { return fermo && y <= 0.0; }

private:
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> sv;
    double y = 0.0, c = 1.0;
    bool fermo = true, fresco = true;
};

/** Rampa lineare fra due istanti di controllo. */
struct Rampa
{
    double v = 0.0, passo = 0.0, fine = 0.0;
    void salta (double x) noexcept { v = fine = x; passo = 0.0; }
    void verso (double x, double inversoPassi) noexcept { v = fine; fine = x; passo = (x - v) * inversoPassi; }
    double prossimo() noexcept { v += passo; return v; }
};

//==============================================================================
/** Filtro a stato variabile (TPT): stabile anche se la frequenza cambia a ogni campione. */
struct SvfCoef
{
    double g = 0.0, k = 1.0, a1 = 1.0, a2 = 0.0, a3 = 0.0;
    void imposta (double nuovoG, double nuovoK) noexcept
    {
        g = nuovoG;
        k = nuovoK;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
};

struct Svf
{
    double s1 = 0.0, s2 = 0.0, banda = 0.0, basso = 0.0;
    void azzera() noexcept { s1 = s2 = banda = basso = 0.0; }
    void passo (double x, const SvfCoef& c) noexcept
    {
        const double v3 = x - s2;
        banda = c.a1 * s1 + c.a2 * v3;
        basso = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0 * banda - s1;
        s2 = 2.0 * basso - s2;
    }
    double alto (double x, const SvfCoef& c) const noexcept { return x - c.k * banda - basso; }
};

/** Passa-basso TPT del 1 ordine; da qui si ricavano passa-alto e all-pass. */
struct UnPolo
{
    double s = 0.0;
    void azzera() noexcept { s = 0.0; }
    double basso (double x, double G) noexcept      // G = g / (1 + g)
    {
        const double v = G * (x - s);
        const double y = v + s;
        s = y + v;
        return y;
    }
    double alto (double x, double G) noexcept     { return x - basso (x, G); }
    double allPass (double x, double G) noexcept  { return 2.0 * basso (x, G) - x; }
};

inline double GUnPolo (double hz, double fs) noexcept { const double g = gTpt (hz, fs); return g / (1.0 + g); }

/** Livello del filtro del rumble: il picco non sfonda il livello; 0,3 dB per ottava ridanno il peso che la
    chiusura toglie (E026). La usano il DSP e la curva disegnata nello spettro. */
inline double livelloFiltroRumble (double Q, double chiusuraOttave) noexcept
{
    return std::sqrt (0.7071067811865476 / Q) * std::exp2 (0.05 * chiusuraOttave);
}

/** Frequenza dei DC blocker messi dopo ogni stadio non lineare. */
constexpr double frequenzaDcBlocker = 18.0;

//==============================================================================
/** Curva morbida x / sqrt(1 + x^2): armoniche alte molto deboli, niente spigoli. */
inline double curva (double x) noexcept { return x / std::sqrt (1.0 + x * x); }
inline double curvaDerivata (double x) noexcept { const double q = 1.0 / (1.0 + x * x); return q * std::sqrt (q); }

//==============================================================================
/** Sovracampionamento 4x con filtri a mezza banda all-pass (IIR, fase minima).
    Lavora solo sulla DIFFERENZA creata dallo stadio non lineare: il suono diretto non ci
    passa, quindi la latenza del plugin resta zero anche con il 4x acceso. */
class Sovracampiona4x
{
public:
    void azzera() noexcept { *this = Sovracampiona4x(); }

    template <typename Funzione>
    double processa (double x, const Funzione& f) noexcept
    {
        const double a0 = su1a.passo (x, c1a), a1 = su1b.passo (x, c1b);
        const double r0 = coppia (a0, f), r1 = coppia (a1, f);
        return 0.5 * (giu1a.passo (r1, c1a) + giu1b.passo (r0, c1b));
    }

private:
    template <std::size_t N>
    struct Catena
    {
        std::array<double, N> x1 {}, y1 {};
        double passo (double x, const std::array<double, N>& c) noexcept
        {
            for (std::size_t i = 0; i < N; ++i)
            {
                const double y = c[i] * (x - y1[i]) + x1[i];
                x1[i] = x;
                y1[i] = y;
                x = y;
            }
            return x;
        }
    };

    template <typename Funzione>
    double coppia (double x, const Funzione& f) noexcept
    {
        const double u0 = f (su2a.passo (x, c2a)), u1 = f (su2b.passo (x, c2b));
        return 0.5 * (giu2a.passo (u1, c2a) + giu2b.passo (u0, c2b));
    }

    // Primo stadio: reiezione 67 dB; secondo stadio (banda larga): 65 dB.
    static constexpr std::array<double, 3> c1a { 0.08294735697248476, 0.519643573857523, 0.9103306686554784 };
    static constexpr std::array<double, 2> c1b { 0.2856411181813769, 0.7291347621550092 };
    static constexpr std::array<double, 2> c2a { 0.0988618856841854, 0.7437546430357701 };
    static constexpr std::array<double, 1> c2b { 0.36036368288378734 };

    Catena<3> su1a, giu1a;
    Catena<2> su1b, giu1b, su2a, giu2a;
    Catena<1> su2b, giu2b;
};

//==============================================================================
/** Insegue un valore senza mai superare una velocita' massima. La velocita' effettiva e' la
    media pesata di velocita' gia' limitate: il tetto vale per costruzione, non per taratura. */
class Inseguitore
{
public:
    explicit Inseguitore (bool soloValoriPositivi = true) : soloPositivo (soloValoriPositivi) {}

    void prepara (double fs) noexcept
    {
        kp = 1.0 / (0.020 * fs);
        kv = coefUnPolo (0.002, fs);
    }
    void salta (double v) noexcept { pos = meta = v; vel = 0.0; }
    void imposta (double nuovaMeta, double velocitaMax) noexcept { meta = nuovaMeta; vmax = velocitaMax; }

    double passo() noexcept
    {
        vel += kv * (limita (kp * (meta - pos), -vmax, vmax) - vel);
        pos += vel;
        if (soloPositivo && (pos < 0.0 || (meta <= 0.0 && pos < 1.0e-6)))
        {
            pos = 0.0;
            vel = 0.0;
        }
        return pos;
    }
    double posizione() const noexcept { return pos; }

private:
    double pos = 0.0, vel = 0.0, meta = 0.0, vmax = 0.0, kp = 0.0, kv = 1.0;
    bool soloPositivo;
};
} // namespace base

//==============================================================================
/** Attrattore di Lorenz a passo FISSO (Runge-Kutta 4, h = 0,01) letto con interpolazione
    cubica: la traiettoria e' la stessa a ogni frequenza di campionamento e a ogni velocita',
    cambia solo quanto in fretta viene percorsa. Un passo fisso cosi' piccolo non diverge. */
class LorenzAttractor
{
public:
    struct Punto { double x = 0.0, y = 0.0, z = 0.0; };

    /** Durata media di un'orbita, misurata su 3000 unita' di tempo. */
    static constexpr double unitaPerOrbita = 0.75176;

    explicit LorenzAttractor (Punto inizio) noexcept : partenza (inizio) { azzera(); }

    void azzera() noexcept
    {
        fase = 0.0;
        a = partenza;
        da = derivata (a);
        b = passoRk4 (a);
        db = derivata (b);
    }

    void avanza (double unita) noexcept
    {
        if (! base::finito (unita))
            return;
        fase += base::limita (unita, 0.0, 1.0) * (1.0 / h);
        while (fase >= 1.0)
        {
            fase -= 1.0;
            a = b;
            da = db;
            b = passoRk4 (a);
            db = derivata (b);
            if (! sano (b))
                azzera();
        }
    }

    /** Stato normalizzato: ogni asse resta fra -1 e +1. */
    Punto leggi() const noexcept
    {
        const double t = fase, t2 = t * t, t3 = t2 * t;
        const double h00 = 2.0 * t3 - 3.0 * t2 + 1.0, h01 = 1.0 - h00;
        const double h10 = (t3 - 2.0 * t2 + t) * h, h11 = (t3 - t2) * h;
        const auto m = [=] (double p, double dp, double q, double dq) { return h00 * p + h10 * dp + h01 * q + h11 * dq; };
        return { base::limita (m (a.x, da.x, b.x, db.x) / 20.5, -1.0, 1.0),
                 base::limita (m (a.y, da.y, b.y, db.y) / 28.0, -1.0, 1.0),
                 base::limita ((m (a.z, da.z, b.z, db.z) - 24.3) / 24.6, -1.0, 1.0) };
    }

    /** Solo per le prove: rovina lo stato e permette di verificare il recupero. */
    void iniettaErrore (double v) noexcept { b.x = v; }

private:
    static constexpr double h = 0.01;

    static bool sano (const Punto& p) noexcept
    {
        const double s = std::abs (p.x) + std::abs (p.y) + std::abs (p.z);
        return base::finito (s) && s < 500.0;
    }

    static Punto derivata (const Punto& p) noexcept
    {
       #if defined (__clang__)
        #pragma STDC FP_CONTRACT OFF   // stessa traiettoria su Intel, AMD e Apple Silicon
       #endif
        const double xz = p.x * p.z, xy = p.x * p.y, r = 28.0 * p.x, bz = (8.0 / 3.0) * p.z;
        const double d = p.y - p.x;
        return { 10.0 * d, (r - xz) - p.y, xy - bz };
    }

    static Punto somma (const Punto& p, const Punto& d, double k) noexcept
    {
       #if defined (__clang__)
        #pragma STDC FP_CONTRACT OFF
       #endif
        const double dx = d.x * k, dy = d.y * k, dz = d.z * k;
        return { p.x + dx, p.y + dy, p.z + dz };
    }

    static Punto passoRk4 (const Punto& p) noexcept
    {
       #if defined (__clang__)
        #pragma STDC FP_CONTRACT OFF
       #endif
        const Punto k1 = derivata (p);
        const Punto k2 = derivata (somma (p, k1, 0.5 * h));
        const Punto k3 = derivata (somma (p, k2, 0.5 * h));
        const Punto k4 = derivata (somma (p, k3, h));
        const Punto s { (k1.x + k4.x) + 2.0 * (k2.x + k3.x),
                        (k1.y + k4.y) + 2.0 * (k2.y + k3.y),
                        (k1.z + k4.z) + 2.0 * (k2.z + k3.z) };
        return somma (p, s, h / 6.0);
    }

    Punto partenza, a, b, da, db;
    double fase = 0.0;
};

//==============================================================================
/** Catena in SERIE (niente dry in parallelo, quindi niente effetto pettine):
    ritardo frazionario -> all-pass 1 ordine -> banda formantica -> saturazione + DC blocker.

    - Hypnosis = 0: dopo il rientro del ritardo (circa 1 s da 100 %) l'uscita e' identica
      all'ingresso, bit per bit.
    - Tetto di +/-4 centesimi per costruzione: e' diviso fra i tre stadi che muovono la fase
      (ritardo 2,75 + stadio Phase 0,70 + formante 0,50 = 3,95).
    - Stadio Phase (E025): all-pass con punto di lavoro FISSO, cosi' la fase mossa cresce in
      proporzione alla manopola, piu' una lieve brillantezza che si muove con lui (al massimo
      circa 1,7 dB sopra 4 kHz, media zero). Sotto 110 Hz resta trasparente.
    - L e R ricevono la stessa modulazione: il sub resta mono.
    - Ritardo reale del percorso a Hypnosis 100 %: 8 campioni + 0..1,2 ms (vedi getMaxPathDelaySeconds). */
class HypnoticEngine
{
public:
    static constexpr double centRitardo = 2.75, centAllPass = 0.70, centFormante = 0.50;
    static constexpr double centBrillantezza = 0.14;      // compresi in centAllPass

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        fs = base::frequenzaValida (sampleRate);

        std::size_t n = 64;
        while (n < static_cast<std::size_t> (fs * (escursioneMax * 2.0 + 0.0001)) + 8 + 2 * prese)
            n *= 2;
        lunghezza = n;
        for (auto& l : linea)
            l.assign (n + prese, 0.0f);
        if (nucleo.empty())
            costruisciNucleo();

        for (auto* m : { &hyp, &pitch, &phase })
            m->prepara (fs, 0.040);
        rate.prepara (fs, 0.050);
        irregolare.prepara (fs, 0.200);
        quattroX.prepara (fs, 0.020);
        ritardo.prepara (fs);
        fase1.prepara (fs);
        formante.prepara (fs / passiControllo);
        brillantezza.prepara (fs / passiControllo);

        cLp.imposta (base::gTpt (6000.0, fs), std::sqrt (2.0));
        gDc = base::GUnPolo (base::frequenzaDcBlocker, fs);
        reset();
    }

    void reset() noexcept
    {
        for (auto& l : linea)
            std::fill (l.begin(), l.end(), 0.0f);
        scrittura = 0;
        contatore = 0;
        azzeraFiltri();
        for (auto* m : { &hyp, &pitch, &phase, &rate, &irregolare, &quattroX })
            m->salta();
        lorenzA.azzera();
        lorenzB.azzera();
        ritardo.salta (0.0);
        fase1.salta (0.0);
        daAllineare = true;
        caos = lorenzA.leggi();
        pubblica (caos);
    }

    //--- parametri -------------------------------------------------------------
    void setHypnosis (float v01) noexcept     { imposta01 (hyp, v01); }
    void setPitchMod (float v01) noexcept     { imposta01 (pitch, v01); }
    void setPhaseMod (float v01) noexcept     { imposta01 (phase, v01); }
    void setChaosMode (bool on) noexcept      { irregolare.imposta (on ? 1.0 : 0.0); }
    void setOversampling (bool on) noexcept   { quattroX.imposta (on ? 1.0 : 0.0); }
    void setRateHz (float hz) noexcept        { if (base::finito (hz)) { rateHz = base::limita (hz, 0.1, 5.0); aggiornaRate(); } }

    /** Sync acceso: un'orbita dura una divisione musicale. La divisione dipende solo dalla manopola
        (la piu' vicina a 120 BPM), quindi un cambio di BPM scala la velocita' senza saltare divisione. */
    void setSyncEnabled (bool on) noexcept    { sync = on; aggiornaRate(); }

    /** BPM della host; valori assenti o assurdi (<=0, NaN) fanno usare 120. */
    void setTempo (double nuovoBpm) noexcept
    {
        bpm = base::finito (nuovoBpm) && nuovoBpm > 0.0 ? base::limita (nuovoBpm, 20.0, 400.0) : 120.0;
        aggiornaRate();
    }

    //--- informazioni ------------------------------------------------------------
    static constexpr int getLatencySamples() noexcept { return 0; }
    double getTargetRateHz() const noexcept           { return rate.obiettivo(); }
    double getCurrentRateHz() const noexcept          { return rate.valore(); }          // solo thread audio
    /** Durata di un'orbita in quarti (0 = sync spento). */
    double getSyncBeats() const noexcept              { return sync ? battiti : 0.0; }
    double getMaxPathDelaySeconds() const noexcept    { return ritardoBase / fs + 2.0 * escursioneMax; }
    double getCurrentDelaySamples() const noexcept    { return ritardo.posizione(); }    // solo thread audio
    double getCurrentAllPassDelaySamples() const noexcept { return fase1.posizione(); }  // solo thread audio

    /** Lock-free, per il disegno dell'attrattore: x e z sempre della stessa istantanea. */
    void getAttractorState (float& x, float& z) const noexcept
    {
        const std::uint64_t v = stato.load (std::memory_order_relaxed);
        const auto hi = static_cast<std::uint32_t> (v >> 32), lo = static_cast<std::uint32_t> (v & 0xffffffffu);
        std::memcpy (&x, &hi, sizeof (x));
        std::memcpy (&z, &lo, sizeof (z));
    }

    /** Punto completo (x, y, z), fra -1 e +1. Solo thread audio. */
    const LorenzAttractor::Punto& getAttractorPoint() const noexcept { return caos; }

    //--- audio ---------------------------------------------------------------------
    void process (float* const* canali, int numCanali, int numCampioni) noexcept
    {
        const juce::ScopedNoDenormals senzaDenormali;
        const int nc = std::min (numCanali, 2);
        if (lunghezza == 0 || nc <= 0)
            return;

        for (int i = 0; i < numCampioni; ++i)
        {
            if (contatore == 0)
                controllo();
            contatore = (contatore + 1) % passiControllo;

            const double h = hyp.prossimo();
            pitch.prossimo();
            phase.prossimo();
            rate.prossimo();
            irregolare.prossimo();
            const double os = quattroX.prossimo();
            const double d = ritardo.passo(), tau = fase1.passo();

            for (int ch = 0; ch < nc; ++ch)
                scrivi (ch, base::sanifica (canali[ch][i]));

            if (hyp.spento() && d <= 0.0 && tau <= 0.0)
            {
                if (! dormiente)
                {
                    azzeraFiltri();
                    dormiente = true;
                }
                for (int ch = 0; ch < nc; ++ch)
                    canali[ch][i] = linea[static_cast<std::size_t> (ch)][scrittura];
            }
            else
            {
                dormiente = false;
                calcola (canali, nc, i, h, os, d, tau);
            }
            scrittura = (scrittura + 1) & (lunghezza - 1);
        }

        double s = 0.0;
        for (const auto& c : stati)
            s += std::abs (c.fase) + std::abs (c.formante.s1) + std::abs (c.formante.s2) + std::abs (c.lp.s1) + std::abs (c.dc.s);
        if (! base::finito (s))
            azzeraFiltri();
        pubblica (caos);
    }

    void process (juce::AudioBuffer<float>& b) noexcept
    {
        process (b.getArrayOfWritePointers(), b.getNumChannels(), b.getNumSamples());
    }

    std::size_t getMemoryBytes() const noexcept
    {
        return sizeof (*this) + (linea[0].capacity() + linea[1].capacity() + nucleo.capacity()) * sizeof (float);
    }

private:
    static constexpr int passiControllo = 16;
    static constexpr std::size_t prese = 16, fasi = 256;
    static constexpr double ritardoBase = 8.0;            // campioni: il nucleo a 16 prese resta centrato
    static constexpr double escursioneMax = 0.0006;       // secondi, meta' dell'escursione totale
    static constexpr double tauAllPass = 1.0 / (base::pi * 2000.0);
    static constexpr double brillantezzaMax = 0.09;
    static constexpr double guadagnoFormante = 0.35, kFormante = 0.5;
    static constexpr double centInPendenza = 0.00057762265046662; // ln(2) / 1200

    struct Canale
    {
        double fase = 0.0;
        base::Svf formante, lp;
        base::UnPolo dc;
        base::Sovracampiona4x os;
    };

    static void imposta01 (base::Morbido& m, float v) noexcept
    {
        if (base::finito (v))
            m.imposta (base::limita (v, 0.0, 1.0));
    }

    /** Sinc finestrato (Kaiser): il ritardo frazionario non smorza gli acuti a intermittenza. */
    void costruisciNucleo()
    {
        const auto bessel = [] (double x)
        {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                t *= (x / (2.0 * k)) * (x / (2.0 * k));
                s += t;
            }
            return s;
        };
        nucleo.assign ((fasi + 1) * prese, 0.0f);
        for (std::size_t f = 0; f <= fasi; ++f)
        {
            const double fr = static_cast<double> (f) / static_cast<double> (fasi);
            std::array<double, prese> c {};
            double tot = 0.0;
            for (std::size_t m = 0; m < prese; ++m)
            {
                const double x = 8.0 - static_cast<double> (m) - fr, w = x / 8.0;
                const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (base::pi * x) / (base::pi * x);
                c[m] = std::abs (w) >= 1.0 ? 0.0 : sinc * bessel (6.0 * std::sqrt (1.0 - w * w)) / bessel (6.0);
                tot += c[m];
            }
            for (std::size_t m = 0; m < prese; ++m)
                nucleo[f * prese + m] = static_cast<float> (c[m] / tot);
        }
    }

    void scrivi (int ch, float x) noexcept
    {
        auto& l = linea[static_cast<std::size_t> (ch)];
        l[scrittura] = x;
        if (scrittura < prese)
            l[scrittura + lunghezza] = x;       // copia in coda: la lettura e' sempre contigua
    }

    /** Coefficienti di lettura comuni ai due canali. Sotto 7 campioni (solo mentre Hypnosis parte o
        si spegne) usa 4 punti causali; a 7 esatti le due formule coincidono, quindi nessun salto. */
    std::size_t preparaLettura (double d, std::array<float, prese>& c, std::size_t& quante) const noexcept
    {
        const auto i = static_cast<std::size_t> (d);
        if (i >= 7)
        {
            const double pos = (d - static_cast<double> (i)) * static_cast<double> (fasi);
            const auto f = std::min (static_cast<std::size_t> (pos), fasi - 1);
            const auto t = static_cast<float> (pos - static_cast<double> (f));
            const float* p = nucleo.data() + f * prese;
            for (std::size_t m = 0; m < prese; ++m)
                c[m] = p[m] + t * (p[m + prese] - p[m]);
            quante = prese;
            return (scrittura + lunghezza - (i + 8)) & (lunghezza - 1);
        }
        const std::size_t primo = i > 0 ? i - 1 : 0;
        const double t = d - static_cast<double> (primo);
        c[3] = static_cast<float> ((1.0 - t) * (2.0 - t) * (3.0 - t) / 6.0);
        c[2] = static_cast<float> (t * (2.0 - t) * (3.0 - t) * 0.5);
        c[1] = static_cast<float> (-t * (1.0 - t) * (3.0 - t) * 0.5);
        c[0] = static_cast<float> (t * (1.0 - t) * (2.0 - t) / 6.0);
        quante = 4;
        return (scrittura + lunghezza - (primo + 3)) & (lunghezza - 1);
    }

    void calcola (float* const* canali, int nc, int i, double h, double os, double d, double tau) noexcept
    {
        std::array<float, prese> c {};
        std::size_t quante = 0;
        const std::size_t inizio = preparaLettura (d, c, quante);
        const double ap = (1.0 - tau) / (1.0 + tau);     // ritardo 0 -> ap = 1 -> all-pass trasparente
        base::SvfCoef cf;
        cf.imposta (gFormante.prossimo(), kFormante);
        const double br = gBrillantezza.prossimo();
        const double k = satK.prossimo(), b = satB.prossimo(), inv = satInv.prossimo();
        const double t0 = base::curva (b);                  // dallo stesso b: sul silenzio il residuo e' zero esatto (E023)
        const auto residuo = [=] (double u) { return (base::curva (k * u + b) - t0) * inv - u; };

        if (os > 0.0 && ! osAttivo)
            for (auto& s : stati)
                s.os.azzera();
        osAttivo = os > 0.0;

        for (int ch = 0; ch < nc; ++ch)
        {
            auto& s = stati[static_cast<std::size_t> (ch)];
            const float* p = linea[static_cast<std::size_t> (ch)].data() + inizio;
            float r0 = 0.0f, r1 = 0.0f, r2 = 0.0f, r3 = 0.0f;
            for (std::size_t m = 0; m < quante; m += 4)
            {
                r0 += c[m] * p[m];
                r1 += c[m + 1] * p[m + 1];
                r2 += c[m + 2] * p[m + 2];
                r3 += c[m + 3] * p[m + 3];
            }
            const double x = static_cast<double> ((r0 + r1) + (r2 + r3));

            double y = ap * x + s.fase;
            s.fase = x - ap * y;
            y += br * (x - y);                              // x - y = solo la parte sopra il punto di lavoro

            s.formante.passo (y, cf);
            y += h * guadagnoFormante * kFormante * s.formante.banda;

            // Si satura una copia limitata a 6 kHz e si somma solo la differenza: acuti intatti, poco aliasing.
            s.lp.passo (y, cLp);
            double r = os < 1.0 ? residuo (s.lp.basso) : 0.0;
            if (os > 0.0)
                r += os * (s.os.processa (s.lp.basso, residuo) - r);
            y += h * s.dc.alto (r, gDc);
            canali[ch][i] = static_cast<float> (y);
        }
    }

    /** Ogni 16 campioni: avanza il caos e calcola i nuovi obiettivi. */
    void controllo() noexcept
    {
        const double r = rate.valore(), m = irregolare.valore(), h = hyp.valore();
        const double unita = r * LorenzAttractor::unitaPerOrbita * passiControllo / fs;
        lorenzA.avanza (unita);
        caos = lorenzA.leggi();
        if (m > 0.0)
        {
            // Chaos Mode: secondo attrattore piu' veloce mescolato al primo. Media pesata di due
            // valori limitati: resta sempre fra -1 e +1 ma il percorso e' molto piu' irregolare.
            lorenzB.avanza (unita * 2.3);
            const auto q = lorenzB.leggi();
            const double w = 0.45 * m;
            caos.x += w * (q.x - caos.x);
            caos.y += w * (q.y - caos.y);
            caos.z += w * (q.z - caos.z);
        }

        // Pendenze tipiche massime (99,9 %) degli assi normalizzati: 6,3 / 9,8 / 12,7 per unita' di tempo.
        const double velocita = r * LorenzAttractor::unitaPerOrbita * (1.0 + 0.585 * m);
        const double vD = centRitardo * centInPendenza, vT = (centAllPass - centBrillantezza) * centInPendenza;
        const double hp = h * pitch.valore(), hf = h * phase.valore();

        const double esc = std::min (escursioneMax, vD / (6.3 * velocita));
        const double metaD = ritardoBase * std::min (1.0, 50.0 * hp) + fs * esc * hp * (1.0 + caos.x);
        // Punto di lavoro fisso (entra nei primi punti della corsa) ed escursione proporzionale a Phase Mod.
        // 5 = pendenza abituale: i rari tratti piu' ripidi li smussa l'inseguitore, che garantisce il tetto.
        const double escT = std::min (0.8, vT / (tauAllPass * 5.0 * velocita));
        const double metaT = fs * tauAllPass * (std::min (1.0, 20.0 * hf) + escT * hf * caos.y);
        const double vB = centBrillantezza * centInPendenza / tauAllPass;                 // per secondo
        const double metaB = std::min (brillantezzaMax, vB / (5.0 * velocita)) * hf * caos.y;
        // La formante vale al massimo 254 us di spostamento di fase per e-fold di frequenza.
        const double vF = centFormante * centInPendenza / 254.0e-6 / 0.6931471805599453;  // ottave al secondo
        const double metaF = std::min (0.35, vF / (12.7 * velocita)) * caos.z;

        ritardo.imposta (metaD, vD);
        fase1.imposta (metaT, vT);
        formante.imposta (metaF, vF * passiControllo / fs);
        brillantezza.imposta (metaB, vB * passiControllo / fs);
        if (daAllineare)
        {
            ritardo.salta (metaD);
            fase1.salta (metaT);
            formante.salta (metaF);
            brillantezza.salta (metaB);
        }
        const double g = base::gTpt (650.0 * std::exp2 (formante.passo()), fs);
        const double k = 0.05 + 0.85 * h * (1.0 + 0.25 * caos.x), b = 0.25 + 0.15 * caos.y;
        const double inv = 1.0 / (k * base::curvaDerivata (b));
        const std::array<std::pair<base::Rampa*, double>, 5> rampe {{ { &gFormante, g }, { &satK, k }, { &satB, b },
                                                                      { &satInv, inv }, { &gBrillantezza, brillantezza.passo() } }};
        for (const auto& q : rampe)
        {
            if (daAllineare)
                q.first->salta (q.second);
            else
                q.first->verso (q.second, 1.0 / passiControllo);
        }
        daAllineare = false;
    }

    void aggiornaRate() noexcept
    {
        double hz = rateHz;
        if (sync)
        {
            constexpr std::array<double, 14> divisioni {{ 16.0, 12.0, 8.0, 6.0, 4.0, 3.0, 2.0, 1.5, 1.0, 0.75,
                                                          2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25 }};
            double migliore = 1.0e9;
            for (const double q : divisioni)
            {
                const double distanza = std::abs (std::log (2.0 / (q * rateHz)));   // 120 BPM = 2 quarti al secondo
                if (distanza < migliore)
                {
                    migliore = distanza;
                    battiti = q;
                }
            }
            hz = bpm / (60.0 * battiti);
        }
        rate.imposta (hz);
    }

    void azzeraFiltri() noexcept
    {
        for (auto& c : stati)
            c = Canale();
    }

    void pubblica (const LorenzAttractor::Punto& p) noexcept
    {
        const auto x = static_cast<float> (p.x), z = static_cast<float> (p.z);
        std::uint32_t hi = 0, lo = 0;
        std::memcpy (&hi, &x, sizeof (hi));
        std::memcpy (&lo, &z, sizeof (lo));
        stato.store ((static_cast<std::uint64_t> (hi) << 32) | lo, std::memory_order_relaxed);
    }

    double fs = 44100.0, bpm = 120.0, rateHz = 0.5, battiti = 4.0, gDc = 0.0;
    bool sync = false, dormiente = false, daAllineare = true, osAttivo = false;
    int contatore = 0;
    std::size_t scrittura = 0, lunghezza = 0;
    std::array<std::vector<float>, 2> linea;
    std::vector<float> nucleo;

    base::Morbido hyp { 0.0 }, pitch { 1.0 }, phase { 1.0 }, rate { 0.5 }, irregolare { 0.0 }, quattroX { 0.0 };
    base::Inseguitore ritardo { true }, fase1 { true }, formante { false }, brillantezza { false };
    base::Rampa gFormante, satK, satB, satInv, gBrillantezza;
    base::SvfCoef cLp;
    std::array<Canale, 2> stati;

    LorenzAttractor lorenzA { { -1.4760488780790866, -2.6260793157223246, 17.382690767446068 } };
    LorenzAttractor lorenzB { { -0.17818200304260387, -0.3486558391531517, 6.5804726646860905 } };
    LorenzAttractor::Punto caos;
    std::atomic<std::uint64_t> stato { 0 };
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free, "serve un atomico a 64 bit senza lucchetti");
};
} // namespace hypnosis
