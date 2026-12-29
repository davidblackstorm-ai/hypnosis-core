//==============================================================================
//  HYPNOSIS CORE - prove dei moduli DSP.
//  Un solo programma da console: niente file, niente rete, niente registro di sistema.
//  Ogni riga "ok/FALLITA" riporta il valore misurato e il limite, dichiarato qui sotto.
//==============================================================================
#include "../Source/HypnoticEngine.h"
#include "../Source/RumbleShaper.h"
#include "../Source/TensionMacro.h"

#include <chrono>
#include <complex>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>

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
using Complesso = std::complex<double>;
constexpr double pi = base::pi;

//--- LIMITI, dichiarati prima delle misure ------------------------------------------
namespace limiti
{
constexpr double centesimi = 4.0;            // deviazione di intonazione massima
constexpr double sommaLr4 = 0.01;            // dB
constexpr double faseGradi = 1.5;            // errore di Phase Align
constexpr double sideSotto110 = -35.0;       // dB Side rispetto a Mid
constexpr double correlazione110 = 0.999;
constexpr double larghezzaSotto200 = 0.15;   // dB
constexpr double clickHf = -80.0;            // dBFS di picco sopra 5 kHz
constexpr double clickBpm = -94.0;           // stesso rigore, tono 14 dB piu' basso (il drive genera meno armoniche)
constexpr double dc = -80.0;                 // dBFS
constexpr double alias1x = -60.0;            // dBc con tono da 5 kHz a -6 dBFS, 44,1 kHz
constexpr double duckMinimo = 0.15;          // guadagno sotto ogni cassa
constexpr double duckRipresa = 0.80;         // guadagno prima della cassa dopo
constexpr double cpuPeggiore48 = 3.0;        // % di un core, catena completa
constexpr double cpuPeggiore96 = 6.0;
constexpr double ram48 = 1.5;                // MB per istanza a 48 kHz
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
};

Segnale seno (double hz, double fs, double sec, double amp)
{
    Segnale x (static_cast<std::size_t> (fs * sec));
    for (std::size_t n = 0; n < x.size(); ++n)
        x[n] = static_cast<float> (amp * std::sin (2.0 * pi * hz * static_cast<double> (n) / fs));
    return x;
}
Segnale rumore (double fs, double sec, float amp, std::uint32_t seme)
{
    Caso c (seme);
    Segnale x (static_cast<std::size_t> (fs * sec));
    for (auto& v : x) v = amp * c.bip();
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

/** Ampiezza e fase di una frequenza, finestra di Hann. */
Complesso riga (const Segnale& x, double hz, double fs, std::size_t da, std::size_t a)
{
    Complesso s = 0.0;
    double tot = 0.0;
    for (std::size_t n = da; n < a; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (n - da) / static_cast<double> (a - da));
        s += w * static_cast<double> (x[n]) * std::polar (1.0, -2.0 * pi * std::fmod (hz * static_cast<double> (n) / fs, 1.0));
        tot += w;
    }
    return 2.0 * s / tot;
}
Complesso riga (const Segnale& x, double hz, double fs) { return riga (x, hz, fs, x.size() / 2, x.size()); }

void fft (std::vector<Complesso>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const Complesso w = std::polar (1.0, -2.0 * pi / static_cast<double> (len));
        for (std::size_t i = 0; i < n; i += len)
        {
            Complesso k = 1.0;
            for (std::size_t j = 0; j < len / 2; ++j, k *= w)
            {
                const Complesso u = a[i + j], v = a[i + j + len / 2] * k;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
            }
        }
    }
}

/** Componente piu' forte che NON e' armonica del tono, in dB rispetto al tono (20 Hz - 20 kHz). */
double nonArmonico (const Segnale& x, double hz, double fs, double esclusione)
{
    const std::size_t n = 1u << 17;
    std::vector<Complesso> a (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = 2.0 * pi * static_cast<double> (i) / static_cast<double> (n);
        const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
        a[i] = w * static_cast<double> (x[x.size() - n + i]);
    }
    fft (a);
    double tono = 0.0, peggio = 0.0;
    for (std::size_t i = 1; i < n / 2; ++i)
    {
        const double f = static_cast<double> (i) * fs / static_cast<double> (n), m = std::abs (a[i]);
        if (f < 20.0 || f > 20000.0) continue;
        const double k = std::max (1.0, std::round (f / hz));
        if (std::abs (f - k * hz) < esclusione) { if (k < 1.5) tono = std::max (tono, m); }
        else peggio = std::max (peggio, m);
    }
    return dB (peggio / tono);
}

/** Picco sopra 5 kHz (Butterworth 8 ordine): i click finiscono li', un tono basso no. */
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

//--- impianto di prova -----------------------------------------------------------------
struct Regola
{
    float hyp = 0, rate = 0.5f, pitch = 1, phase = 1, mix = 0, cross = 180, cut = 160, fase = 0, duck = 0, tens = 0;
    double bpm = 138;
    bool caos = false, sync = false, os = false, cav = false, lock = false;
    int modello = 0;
};

struct Catena
{
    HypnoticEngine h;
    RumbleShaper r;
    TensionMacro t;
    bool usaH = true, usaR = true, usaT = true;

    void prepara (double fs, int blocco = 512) { h.prepare (fs, blocco); r.prepare (fs, blocco); t.prepare (fs, blocco); }
    void imposta (const Regola& p)
    {
        h.setTempo (p.bpm); h.setSyncEnabled (p.sync); h.setRateHz (p.rate); h.setHypnosis (p.hyp);
        h.setPitchMod (p.pitch); h.setPhaseMod (p.phase); h.setChaosMode (p.caos); h.setOversampling (p.os);
        r.setMix (p.mix); r.setCrossoverHz (p.cross); r.setCutoffHz (p.cut); r.setPhaseDegrees (p.fase); r.setDucking (p.duck);
        r.setCavity (p.cav, static_cast<RumbleShaper::CavityModel> (p.modello)); r.setSubPhaseLock (p.lock);
        r.setTensionModulation (TensionMacro::rumbleClosureOctaves (p.tens), TensionMacro::rumbleResonance (p.tens));
        t.setTempo (p.bpm); t.setTension (p.tens); t.setOversampling (p.os);
    }
    void processa (float* const* c, int nc, int n, const float* const* k = nullptr, int nk = 0)
    {
        if (usaH) h.process (c, nc, n);
        if (usaR) r.process (c, nc, n, k, nk);
        if (usaT) t.process (c, nc, n);
    }
};
enum Quali { H = 1, R = 2, T = 4, TUTTI = 7 };

/** Elabora un segnale stereo; "ogni" viene chiamata prima di ogni blocco (posizione in campioni). */
template <typename F>
void elabora (Catena& c, Segnale& l, Segnale& r, int blocco, const Segnale* chiave, F&& ogni)
{
    if (r.size() != l.size() || (chiave != nullptr && chiave->size() < l.size()))
    {
        prova (false, "errore della prova: lunghezze diverse");
        return;
    }
    for (std::size_t p = 0; p < l.size(); p += static_cast<std::size_t> (blocco))
    {
        const int n = static_cast<int> (std::min (l.size() - p, static_cast<std::size_t> (blocco)));
        ogni (p);
        float* o[2] = { l.data() + p, r.data() + p };
        const float* k[1] = { chiave != nullptr ? chiave->data() + p : nullptr };
        c.processa (o, 2, n, chiave != nullptr ? k : nullptr, chiave != nullptr ? 1 : 0);
    }
}
void niente (std::size_t) {}

std::unique_ptr<Catena> nuova (int quali, double fs, const Regola& p)
{
    auto c = std::make_unique<Catena>();
    c->usaH = (quali & H) != 0; c->usaR = (quali & R) != 0; c->usaT = (quali & T) != 0;
    c->prepara (fs);
    c->imposta (p);
    return c;
}
/** Segnale mono in ingresso, uscita sinistra. */
Segnale passa (int quali, const Regola& p, Segnale x, double fs, int blocco = 256, const Segnale* chiave = nullptr)
{
    auto c = nuova (quali, fs, p);
    Segnale r = x;
    elabora (*c, x, r, blocco, chiave, niente);
    return x;
}
Segnale differenza (const Segnale& a, const Segnale& b)
{
    Segnale d (a.size());
    for (std::size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i];
    return d;
}
double picco (const Segnale& x, std::size_t da = 0)
{
    double p = 0.0;
    for (std::size_t i = da; i < x.size(); ++i) p = std::max (p, static_cast<double> (std::abs (x[i])));
    return p;
}
double rms (const Segnale& x, std::size_t da, std::size_t a)
{
    double s = 0.0;
    for (std::size_t i = da; i < a; ++i) s += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return std::sqrt (s / static_cast<double> (a - da));
}
bool identici (const Segnale& a, const Segnale& b, std::size_t da = 0)
{
    return a.size() == b.size() && std::memcmp (a.data() + da, b.data() + da, (a.size() - da) * sizeof (float)) == 0;
}

//==================================================================================
void trasparenza()
{
    titolo ("TRASPARENZA A ZERO");
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const Segnale l = rumore (fs, 1.0, 0.7f, 1), r = rumore (fs, 1.0, 0.7f, 2);
        Regola p;
        Segnale a = l, b = r;
        elabora (*nuova (H | T, fs, p), a, b, 256, nullptr, niente);
        const bool stereo = identici (a, l) && identici (b, r);
        Segnale m1 = l, m2 = l;
        elabora (*nuova (TUTTI, fs, p), m1, m2, 256, nullptr, niente);
        prova (stereo && identici (m1, l) && identici (m2, l),
               "%6.0f Hz: Hypnosis=0 e Tension=0 stereo identici; catena completa mono identica", fs);
    }
    // Rientro: da tutto al massimo a zero, dopo 1,6 s deve tornare identico.
    const double fs = 48000.0;
    const Segnale x = rumore (fs, 5.0, 0.5f, 3);
    Segnale a = x, b = x;
    Regola su; su.hyp = 1; su.mix = 1; su.tens = 1; su.caos = true; su.os = true; su.cav = true;
    auto c = nuova (TUTTI, fs, su);
    elabora (*c, a, b, 256, nullptr, [&] (std::size_t p) { if (p >= 96000) c->imposta (Regola()); });
    std::size_t ultimo = 0;
    for (std::size_t i = 0; i < x.size(); ++i) if (std::abs (a[i] - x[i]) > 0.0f) ultimo = i;
    const double sec = static_cast<double> (ultimo) / fs - 2.0;
    prova (sec < 1.6, "rientro da tutto al massimo a tutto zero: identico dopo %.2f s (limite 1,6)", sec);
}

//==================================================================================
double centesimiDaTono (double hz, float rate, bool caos, double fs)
{
    Regola p; p.hyp = 1; p.rate = rate; p.caos = caos;
    const Segnale y = passa (H, p, seno (hz, fs, 12.0, 0.1), fs);
    const std::size_t passo = static_cast<std::size_t> (fs * 0.004), fin = static_cast<std::size_t> (fs * std::max (0.012, 6.0 / hz));
    double peggio = 0.0, prima = 0.0;
    bool primo = true;
    for (std::size_t n = static_cast<std::size_t> (fs); n + fin < y.size(); n += passo)
    {
        const double f = std::arg (riga (y, hz, fs, n, n + fin));
        if (! primo)
        {
            const double dev = std::remainder (f - prima, 2.0 * pi) / (2.0 * pi * hz * static_cast<double> (passo) / fs);
            peggio = std::max (peggio, std::abs (1200.0 * std::log2 (1.0 + dev)));
        }
        primo = false;
        prima = f;
    }
    return peggio;
}

void intonazione()
{
    titolo ("MICRO-PITCH: TETTO DI 4 CENTESIMI");
    double peggio = 0.0, ritMax = 0.0;
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const float rate : { 0.1f, 0.5f, 1.0f, 2.0f, 5.0f })
            for (const bool caos : { false, true })
            {
                HypnoticEngine e;
                e.prepare (fs, 1);
                e.setRateHz (rate); e.setChaosMode (caos); e.setHypnosis (0.0f);
                double d0 = 0.0, t0 = 0.0;
                float v = 0.0f;
                float* ch[1] = { &v };
                const int n = static_cast<int> (fs * 8.0);
                for (int i = 0; i < n; ++i)
                {
                    // Automazione cattiva: Hypnosis a gradini fra 0 e 1 ogni secondo nella prima meta'.
                    if (i % static_cast<int> (fs) == 1) e.setHypnosis (i < n / 2 && (i / static_cast<int> (fs)) % 2 == 1 ? 0.0f : 1.0f);
                    v = 0.0f;
                    e.process (ch, 1, 1);
                    const double d = e.getCurrentDelaySamples(), t = e.getCurrentAllPassDelaySamples();
                    peggio = std::max (peggio, 1200.0 * std::log2 (1.0 + std::abs (d - d0) + std::abs (t - t0)));
                    ritMax = std::max (ritMax, d / fs);
                    d0 = d; t0 = t;
                }
            }
    prova (peggio <= HypnoticEngine::centRitardo + HypnoticEngine::centAllPass + 0.01,
           "pendenza ritardo + all-pass, 40 casi con automazione a gradini: max %.3f cent (tetto 3,45)", peggio);
    prova (ritMax <= 0.00140, "ritardo reale massimo a Hypnosis 100%%: %.3f ms (limite 1,40)", ritMax * 1000.0);

    double assoluto = 0.0, alDefault = 0.0;
    for (const double hz : { 100.0, 400.0, 650.0, 1000.0, 5000.0 })
        for (const float rate : { 0.1f, 0.5f, 1.0f, 2.0f, 5.0f })
            for (const bool caos : { false, true })
            {
                const double c = centesimiDaTono (hz, rate, caos, 48000.0);
                assoluto = std::max (assoluto, c);
                if (hz > 999.0 && hz < 1001.0 && rate > 0.4f && rate < 0.6f && ! caos) alDefault = c;
            }
    prova (assoluto <= limiti::centesimi, "misura sull'audio, 5 toni x 5 velocita' x 2 modi: max %.2f cent (limite 4)", assoluto);
    prova (alDefault >= 1.0, "a Rate 0,5 Hz il vibrato c'e' davvero: %.2f cent (minimo 1)", alDefault);

    // Le quantita' separate: a zero lo stadio corrispondente e' fermo.
    HypnoticEngine e;
    e.prepare (48000.0, 512);
    e.setHypnosis (1); e.setPitchMod (0); e.setPhaseMod (0);
    Segnale z (48000, 0.0f);
    float* ch[1] = { z.data() };
    e.process (ch, 1, 48000);
    const bool fermi = e.getCurrentDelaySamples() <= 0.0 && e.getCurrentAllPassDelaySamples() <= 0.0;
    Regola p; p.hyp = 1;
    const Segnale x = rumore (48000.0, 3.0, 0.2f, 9), pieno = passa (H, p, x, 48000.0);
    p.pitch = 0; const Segnale noPitch = passa (H, p, x, 48000.0);
    p.pitch = 1; p.phase = 0; const Segnale noPhase = passa (H, p, x, 48000.0);
    p.phase = 1; p.caos = true; const Segnale conCaos = passa (H, p, x, 48000.0);
    const double rif = rms (pieno, 48000, 144000);
    const auto scarto = [&] (const Segnale& s) { return dB (rms (differenza (pieno, s), 48000, 144000) / rif); };
    prova (fermi && scarto (noPitch) > -40 && scarto (noPhase) > -40 && scarto (conCaos) > -40,
           "effetto di Pitch Mod %.1f dB, Phase Mod %.1f dB, Chaos Mode %.1f dB di differenza (minimo -40)",
           scarto (noPitch), scarto (noPhase), scarto (conCaos));

    // Il nucleo di ritardo non deve smorzare gli acuti.
    p = Regola(); p.hyp = 1; p.phase = 0;
    double minimo = 100.0, massimo = -100.0;
    for (const double hz : { 5000.0, 10000.0, 15000.0 })
    {
        const Segnale y = passa (H, p, seno (hz, 44100.0, 6.0, 0.05), 44100.0);
        for (std::size_t n = 44100; n + 441 < y.size(); n += 441)
        {
            const double g = dB (std::abs (riga (y, hz, 44100.0, n, n + 441)) / 0.05);
            minimo = std::min (minimo, g); massimo = std::max (massimo, g);
        }
    }
    prova (minimo > -0.5 && massimo < 0.5, "acuti 5-15 kHz a 44,1 kHz mentre il ritardo si muove: %.2f / %+.2f dB (limite 0,5)", minimo, massimo);
}

//==================================================================================
void caos()
{
    titolo ("ATTRATTORE DI LORENZ");
    LorenzAttractor a ({ -1.4760488780790866, -2.6260793157223246, 17.382690767446068 }), b = a;
    double m = 0.0;
    bool uguali = true, finiti = true;
    long orbite = 0;
    double z1 = 0.0, z2 = 0.0;
    const double du = 0.0075;
    const int n = 13500000 * 4 / 3;            // 135000 unita' = 10 ore a 5 Hz
    for (int i = 0; i < n; ++i)
    {
        a.avanza (du);
        b.avanza (du);
        const auto p = a.leggi(), q = b.leggi();
        uguali = uguali && std::memcmp (&p, &q, sizeof (p)) == 0;
        finiti = finiti && base::finito (p.x + p.y + p.z);
        m = std::max ({ m, std::abs (p.x), std::abs (p.y), std::abs (p.z) });
        if (z1 > z2 && z1 >= p.z) ++orbite;
        z2 = z1; z1 = p.z;
    }
    prova (finiti && uguali && m < 1.0, "10 ore a 5 Hz: finito, ripetibile bit per bit, massimo %.4f (limite 1)", m);
    const double periodo = n * du / static_cast<double> (orbite);
    prova (std::abs (periodo / LorenzAttractor::unitaPerOrbita - 1.0) < 0.02, "durata di un'orbita %.4f unita' (attesa 0,7518 +/-2%%): Rate e' in Hz veri", periodo);
    a.iniettaErrore (std::nan (""));
    b.iniettaErrore (1.0e300);
    for (int i = 0; i < 10; ++i) { a.avanza (0.01); b.avanza (0.01); }
    const auto p = a.leggi(), q = b.leggi();
    prova (base::finito (p.x + p.z + q.x + q.z) && std::abs (p.x) <= 1.0, "stato rovinato con NaN e 1e300: riparte pulito");

    const auto statoDopo = [] (double fs, bool modo, int& inversioni, double& mx)
    {
        HypnoticEngine e;
        e.prepare (fs, 480);
        e.setRateHz (1.0f); e.setChaosMode (modo);
        std::array<float, 2> s {};
        Segnale v (static_cast<std::size_t> (fs / 100.0));
        float* ch[1] = { v.data() };
        float x1 = 0, x2 = 0, z = 0;
        inversioni = 0; mx = 0.0;
        for (int i = 0; i < 6000; ++i)
        {
            e.process (ch, 1, static_cast<int> (v.size()));
            e.getAttractorState (s[0], z);
            if ((s[0] - x1) * (x1 - x2) < 0.0f) ++inversioni;
            x2 = x1; x1 = s[0];
            mx = std::max ({ mx, static_cast<double> (std::abs (s[0])), static_cast<double> (std::abs (z)) });
            if (i == 999) s[1] = s[0];
        }
        return s[1];
    };
    int i1 = 0, i2 = 0, i3 = 0;
    double m1 = 0, m2 = 0, m3 = 0;
    const float v48 = statoDopo (48000.0, false, i1, m1), v96 = statoDopo (96000.0, false, i2, m2);
    statoDopo (48000.0, true, i3, m3);
    prova (std::abs (v48 - v96) < 1.0e-3f, "stessa traiettoria a 48 e 96 kHz dopo 10 s: scarto %.1e (limite 1e-3)", static_cast<double> (std::abs (v48 - v96)));
    prova (i3 > i1 * 1.3 && m3 <= 1.0, "Chaos Mode: inversioni di direzione in 60 s %d -> %d (minimo +30%%), massimo %.3f", i1, i3, m3);
}

//==================================================================================
void crossover()
{
    titolo ("CROSSOVER LINKWITZ-RILEY 4 ORDINE");
    double sommaMax = 0.0, taglioMax = 0.0, pend = 0.0;
    for (const double fs : { 44100.0, 96000.0, 192000.0 })
        for (const double fc : { 120.0, 200.0, 300.0 })
        {
            base::CrossoverLR4 x;
            x.imposta (fc, fs);
            const auto n = static_cast<std::size_t> (fs);
            Segnale b (n), s (n);
            for (std::size_t i = 0; i < n; ++i)
            {
                double lo = 0, hi = 0;
                x.dividi (i == 0 ? 1.0 : 0.0, lo, hi);
                b[i] = static_cast<float> (lo); s[i] = static_cast<float> (lo + hi);
            }
            const auto modulo = [&] (const Segnale& v, double hz)
            {
                Complesso q = 0.0;
                for (std::size_t i = 0; i < n; ++i) q += static_cast<double> (v[i]) * std::polar (1.0, -2.0 * pi * hz * static_cast<double> (i) / fs);
                return dB (std::abs (q));
            };
            for (const double hz : { 30.0, 80.0, 120.0, 200.0, 300.0, 1000.0, 8000.0 })
                sommaMax = std::max (sommaMax, std::abs (modulo (s, hz)));
            taglioMax = std::max (taglioMax, std::abs (modulo (b, fc) + 6.0206));
            pend = modulo (b, fc * 4.0) - modulo (b, fc * 2.0);
        }
    prova (sommaMax < limiti::sommaLr4, "bassi + alti: scarto massimo dalla linea piatta %.4f dB (limite 0,01)", sommaMax);
    prova (taglioMax < 0.02 && pend < -23.0, "al taglio -6,02 dB (scarto %.4f), pendenza %.1f dB/ottava", taglioMax, pend);
}

//==================================================================================
void allineamento()
{
    titolo ("PHASE ALIGN");
    const double fs = 48000.0;
    double errF = 0.0, errA = 0.0;
    for (const double hz : { 40.0, 52.0, 80.0, 120.0 })
    {
        const Segnale x = seno (hz, fs, 4.0, 0.2);
        Regola p; p.mix = 1;
        const Complesso zero = riga (differenza (passa (R, p, x, fs), x), hz, fs);
        for (const float g : { 30.0f, 90.0f, 135.0f, 180.0f, 270.0f, 359.0f, 360.0f })
        {
            p.fase = g;
            const Complesso q = riga (differenza (passa (R, p, x, fs), x), hz, fs) / zero;
            errF = std::max (errF, std::abs (std::remainder (-std::arg (q) * 180.0 / pi - static_cast<double> (g), 360.0)));
            errA = std::max (errA, std::abs (dB (std::abs (q))));
        }
    }
    prova (errF < limiti::faseGradi && errA < 0.1, "7 angoli x 4 frequenze (40-120 Hz): errore max %.2f gradi (limite 1,5), livello %.3f dB", errF, errA);
    Regola p; p.mix = 1;
    const Segnale x = seno (52.0, fs, 2.0, 0.2), a = passa (R, p, x, fs);
    p.fase = 360.0f;
    prova (picco (differenza (a, passa (R, p, x, fs))) < 1.0e-6, "0 e 360 gradi danno lo stesso suono");
}

//==================================================================================
double energiaBanda (const Segnale& x, double da, double a, double fs)
{
    double e = 0.0;
    for (double f = da; f <= a; f += 2.5) e += std::norm (riga (x, f, fs));
    return e;
}

void stereo()
{
    titolo ("MONO SOTTO 110 HZ E LARGHEZZA");
    const double fs = 48000.0;
    for (const bool pieno : { false, true })
    {
        Segnale l = rumore (fs, 8.0, 0.4f, 11), r = rumore (fs, 8.0, 0.4f, 12);
        Regola p;
        if (pieno) { p.hyp = 1; p.mix = 1; p.tens = 1; p.duck = 0.5f; p.cav = true; }
        elabora (*nuova (TUTTI, fs, p), l, r, 256, nullptr, niente);
        Segnale m (l.size()), s (l.size());
        for (std::size_t i = 0; i < l.size(); ++i) { m[i] = 0.5f * (l[i] + r[i]); s[i] = 0.5f * (l[i] - r[i]); }
        const double em = energiaBanda (m, 20, 110, fs), es = energiaBanda (s, 20, 110, fs);
        const double rap = 10.0 * std::log10 (es / em), cor = (em - es) / (em + es);
        prova (rap < limiti::sideSotto110 && cor > limiti::correlazione110,
               "rumore L/R scorrelato, %s: Side/Mid 20-110 Hz %.1f dB (limite -35), correlazione %+.5f", pieno ? "tutto al massimo" : "tutto a zero", rap, cor);
    }
    double sotto = 0.0, sopra = 0.0;
    for (const double hz : { 120.0, 160.0, 200.0, 1000.0 })
    {
        Regola p; p.tens = 1;
        const Segnale x = seno (hz, fs, 3.0, 0.2);
        Segnale l = x, r (x.size());
        for (std::size_t i = 0; i < x.size(); ++i) r[i] = -x[i];
        elabora (*nuova (T, fs, p), l, r, 256, nullptr, niente);
        const double g = dB (std::abs (riga (l, hz, fs)) / 0.2);
        if (hz < 201.0) sotto = std::max (sotto, std::abs (g)); else sopra = g;
    }
    prova (sotto < limiti::larghezzaSotto200 && sopra > 4.5, "Tension 100%%: Side fino a 200 Hz %.3f dB (limite 0,15), a 1 kHz %+.2f dB (minimo 4,5)", sotto, sopra);
}

//==================================================================================
void tempi()
{
    titolo ("RITARDI 3/16 E 5/16 E CAMBI DI BPM");
    for (const double fs : { 44100.0, 96000.0 })
        for (const double bpm : { 120.0, 138.0, 150.0 })
        {
            Regola p; p.tens = 1; p.bpm = bpm;
            Segnale l (static_cast<std::size_t> (fs * 3.0), 0.0f), r;
            const auto t0 = static_cast<std::size_t> (fs * 0.5);
            l[t0] = 1.0f;
            r = l;
            elabora (*nuova (T, fs, p), l, r, 256, nullptr, niente);
            const auto cerca = [&] (double centro)
            {
                const auto c = t0 + static_cast<std::size_t> (centro);
                std::size_t best = c - 200;
                for (std::size_t i = c - 200; i < c + 200; ++i) if (std::abs (l[i] + r[i]) > std::abs (l[best] + r[best])) best = i;
                return static_cast<double> (best - t0);
            };
            const double q = fs * 60.0 / bpm, e3 = cerca (0.75 * q), e5 = cerca (1.25 * q);
            // Il filtro 300 Hz - 4,5 kHz sposta il picco di pochi campioni, uguale per i due echi.
            prova (std::abs (e5 - e3 - 0.5 * q) <= 1.0 && e3 - 0.75 * q >= 0.0 && e3 - 0.75 * q < 0.0002 * fs,
                   "%5.0f Hz, %.0f BPM: 3/16 = %.2f ms (teorico %.2f), 5/16 = %.2f ms (teorico %.2f)", fs, bpm,
                   e3 / fs * 1000, 750 * 60 / bpm, e5 / fs * 1000, 1250 * 60 / bpm);
        }

    const double fs = 48000.0;
    // Tono a 1 kHz: passa intero nei ritardi ed e' fuori dalla banda del drive. Fondo a BPM fermo:
    Regola quieto; quieto.tens = 1; quieto.hyp = 1; quieto.sync = true; quieto.bpm = 120;
    const double fondo = piccoHf (passa (H | T, quieto, seno (1000.0, fs, 4.0, 0.05), fs), fs, 0.5);
    // Salti 120 -> 138 -> 150 -> 90 durante l'audio.
    {
        Regola p; p.tens = 1; p.hyp = 1; p.sync = true; p.bpm = 120;
        auto c = nuova (H | T, fs, p);
        Segnale l = seno (1000.0, fs, 8.0, 0.05), r = l;
        const std::array<double, 4> b {{ 120.0, 138.0, 150.0, 90.0 }};
        double errore = 0.0, assest = 0.0, errRate = 0.0;
        std::size_t salto = 0;
        bool fermo = true;
        elabora (*c, l, r, 32, nullptr, [&] (std::size_t pos)
        {
            const std::size_t k = pos / 96000;
            if (k != salto) { salto = k; fermo = false; }
            else if (! fermo && c->t.isTempoSettled()) { fermo = true; assest = std::max (assest, static_cast<double> (pos % 96000) / fs); }
            if (pos % 96000 == 95968)
            {
                const double q = fs * 60.0 / b[k];
                errore = std::max ({ errore, std::abs (c->t.getDelay3Samples() - 0.75 * q), std::abs (c->t.getDelay5Samples() - 1.25 * q) });
                errRate = std::max (errRate, std::abs (c->h.getCurrentRateHz() - b[k] / 60.0 / c->h.getSyncBeats()));
            }
            p.bpm = b[k];
            c->imposta (p);
        });
        prova (errore <= 1.0 && assest <= 0.102, "salti 120-138-150-90: errore finale %.2f campioni (limite 1), assestamento %.1f ms (limite 100 + 1 blocco)", errore, assest * 1000);
        prova (errRate < 1.0e-9, "salti: velocita' del caos in sync, errore residuo %.1e Hz", errRate);
        const double hf = piccoHf (l, fs, 0.5);
        prova (hf < limiti::clickBpm, "salti: residuo sopra 5 kHz %.1f dBFS (limite -94; a BPM fermo %.1f)", hf, fondo);
    }
    // Rampa continua 120 -> 150 in 5 secondi.
    {
        Regola p; p.tens = 1; p.hyp = 1; p.sync = true; p.bpm = 120;
        auto c = nuova (H | T, fs, p);
        Segnale l = seno (1000.0, fs, 8.0, 0.05), r = l;
        double durante = 0.0, dopo = -1.0;
        elabora (*c, l, r, 64, nullptr, [&] (std::size_t pos)
        {
            const double t = static_cast<double> (pos) / fs;
            if (t > 1.0 && t < 6.0) durante = std::max (durante, std::abs (c->t.getDelay3Samples() - 0.75 * fs * 60.0 / p.bpm) / fs * 1000.0);
            if (t > 6.0 && dopo < 0.0 && c->t.isTempoSettled()) dopo = t - 6.0;
            p.bpm = 120.0 + 30.0 * base::limita ((t - 1.0) / 5.0, 0.0, 1.0);
            c->imposta (p);
        });
        const double err = std::max (std::abs (c->t.getDelay3Samples() - 0.75 * fs * 0.4), std::abs (c->t.getDelay5Samples() - 1.25 * fs * 0.4));
        prova (err <= 1.0 && dopo >= 0.0 && dopo <= 0.102, "rampa 120-150: errore finale %.2f campioni, fermo %.1f ms dopo la fine; scarto massimo durante %.2f ms", err, dopo * 1000, durante);
        const double hf = piccoHf (l, fs, 0.5);
        prova (hf < limiti::clickBpm, "rampa: residuo sopra 5 kHz %.1f dBFS (limite -94; a BPM fermo %.1f)", hf, fondo);
    }
    TensionMacro t;
    t.prepare (fs, 64);
    for (const double b : { 0.0, -5.0, std::nan (""), 1.0e12 }) t.setTempo (b);
    t.setTempo (0.0); t.reset();
    prova (t.getDelay3Samples() == 18000, "BPM assente: valore di riserva 120");
}

//==================================================================================
void ducking()
{
    titolo ("DUCKING");
    const double fs = 48000.0;
    for (const bool esterna : { false, true })
        for (const double bpm : { 128.0, 140.0, 150.0 })
            for (const double tau : { 0.10, 0.30 })
            {
                Regola p; p.mix = 1; p.duck = 1;
                const Segnale k = casse (bpm, tau, fs, 10.0);
                Segnale l = esterna ? seno (55.0, fs, 10.0, 0.4) : k, r = l;
                auto c = nuova (R, fs, p);
                const double beat = fs * 60.0 / bpm;
                std::vector<double> minimo (64, 1.0), finale (64, 0.0);
                elabora (*c, l, r, 32, esterna ? &k : nullptr, [&] (std::size_t pos)
                {
                    const double q = static_cast<double> (pos) / beat;
                    const auto b = static_cast<std::size_t> (q);
                    const auto g = static_cast<double> (c->r.getDuckGain());
                    minimo[b] = std::min (minimo[b], g);
                    if (q - static_cast<double> (b) > 0.95) finale[b] = std::max (finale[b], g);
                });
                double pm = 0.0, pf = 1.0;
                for (std::size_t b = 2; b < static_cast<std::size_t> (10.0 * bpm / 60.0) - 1; ++b) { pm = std::max (pm, minimo[b]); pf = std::min (pf, finale[b]); }
                prova (pm < limiti::duckMinimo && pf > limiti::duckRipresa,
                       "%s, %.0f BPM, coda cassa %.0f ms: sotto OGNI cassa <= %.3f (limite 0,15), prima della successiva >= %.2f (minimo 0,80)",
                       esterna ? "chiave esterna" : "interno       ", bpm, tau * 1000, pm, pf);
            }

    // Effetto misurato sull'audio: rumble nei primi 60 ms dopo la cassa, con e senza ducking.
    const Segnale k = casse (140.0, 0.1, fs, 6.0), basso = seno (55.0, fs, 6.0, 0.4);
    Regola p; p.mix = 1;
    const Segnale senza = differenza (passa (R, p, basso, fs, 256, &k), basso);
    p.duck = 1;
    const Segnale con = differenza (passa (R, p, basso, fs, 256, &k), basso);
    const auto b8 = static_cast<std::size_t> (8.0 * fs * 60.0 / 140.0);
    const double att = dB (rms (con, b8 + 480, b8 + 2880) / rms (senza, b8 + 480, b8 + 2880));
    prova (att < -12.0, "basso sull'ingresso, cassa solo sulla chiave: rumble %.1f dB nei 50 ms dopo il colpo (limite -12)", att);

    // La chiave non si sente: a ducking 0 l'uscita non dipende dalla chiave.
    p.duck = 0;
    const Segnale muta (basso.size(), 0.0f);
    prova (identici (passa (R, p, basso, fs, 256, &k), passa (R, p, basso, fs, 256, &muta)), "ducking 0: uscita identica bit per bit con chiave piena o muta");
    p.duck = 1;
    Regola fermo = p; fermo.duck = 0;
    prova (picco (differenza (passa (R, p, basso, fs, 256, &muta), passa (R, fermo, basso, fs, 256, &muta))) < 1.0e-6, "chiave collegata ma muta: nessun ducking");
    Segnale piatti = rumore (fs, 6.0, 0.5f, 5);
    for (std::size_t i = 0; i < piatti.size(); ++i) piatti[i] *= static_cast<float> (std::exp (-static_cast<double> (i % 10286) / 1200.0));
    { // solo acuti
        base::Svf s; base::SvfCoef c; c.imposta (std::tan (pi * 7000.0 / fs), 1.414);
        for (auto& v : piatti) { const auto x = static_cast<double> (v); s.passo (x, c); v = static_cast<float> (s.alto (x, c)); }
    }
    auto c = nuova (R, fs, p);
    Segnale l = basso, r = basso;
    double g = 1.0;
    elabora (*c, l, r, 32, &piatti, [&] (std::size_t pos) { if (pos > 4800 && pos < 190000) g = std::min (g, static_cast<double> (c->r.getDuckGain())); });
    prova (g > 0.85, "charleston sulla chiave: non scatta (guadagno minimo %.3f, limite 0,85)", g);
    // Collegare e scollegare la chiave durante l'audio.
    auto c2 = nuova (R, fs, p);
    Segnale a = basso;
    r = a;
    for (std::size_t pos = 0; pos + 128 <= a.size(); pos += 128)
    {
        float* o[2] = { a.data() + pos, r.data() + pos };
        const float* q[1] = { basso.data() + pos };
        c2->r.process (o, 2, 128, (pos / 12000) % 2 == 0 ? q : nullptr, (pos / 12000) % 2 == 0 ? 1 : 0);
    }
    const double hf = piccoHf (a, fs, 0.3);
    prova (hf < limiti::clickHf, "chiave collegata/scollegata ogni 250 ms: residuo sopra 5 kHz %.1f dBFS (limite -80)", hf);
}

//==================================================================================
void coda()
{
    titolo ("CODA DEL RUMBLE, DC, TENSION");
    const double fs = 48000.0;
    Segnale x (static_cast<std::size_t> (fs * 3.0), 0.0f);
    for (std::size_t i = 0; i < 2880; ++i) x[i] = static_cast<float> (0.7 * std::sin (2.0 * pi * 55.0 * static_cast<double> (i) / fs) * std::sin (pi * static_cast<double> (i) / 2880.0));
    Regola p; p.mix = 1; p.cut = 400; p.cross = 300;
    const Segnale y = differenza (passa (R, p, x, fs), x);
    const double rif = rms (y, 960, 5760);
    double fine = 0.0;
    for (std::size_t i = 0; i + 960 < y.size(); i += 480) if (dB (rms (y, i, i + 960) / rif) > -30.0) fine = static_cast<double> (i) / fs;
    prova (fine > 0.25 && fine < 1.2, "impulso a 55 Hz di 60 ms: la coda scende di 30 dB in %.0f ms (fra 250 e 1200)", fine * 1000);

    double dcMax = 0.0;
    for (const int q : { static_cast<int> (H), static_cast<int> (R), static_cast<int> (T) })
    {
        Regola g; g.hyp = 1; g.mix = 1; g.tens = 1; g.rate = 0.1f;
        const Segnale s = passa (q, g, seno (150.0, fs, 6.0, 0.9), fs);
        double m = 0.0;
        for (std::size_t i = 96000; i < 288000; ++i) m += static_cast<double> (s[i]);
        dcMax = std::max (dcMax, std::abs (m / 192000.0));
    }
    prova (dB (dcMax) < limiti::dc, "continua residua dopo gli stadi non lineari: %.1f dBFS (limite -80)", dB (dcMax));

    double prima = -1.0;
    bool cresce = true;
    std::string righe;
    double livMin = 100, livMax = -100;
    for (const float t : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        Regola g; g.tens = t; g.bpm = 40;                    // primo eco dopo 1,125 s: si misura prima
        const Segnale s = passa (T, g, seno (200.0, fs, 1.0, 0.25), fs);
        const double f = std::abs (riga (s, 200, fs, 24000, 48000));
        double arm = 0.0;
        for (int k = 2; k < 12; ++k) arm += std::norm (riga (s, 200.0 * k, fs, 24000, 48000));
        const double thd = 100.0 * std::sqrt (arm) / f, liv = dB (rms (s, 24000, 48000) / (0.25 / std::sqrt (2.0)));
        cresce = cresce && thd > prima;
        prima = thd;
        livMin = std::min (livMin, liv); livMax = std::max (livMax, liv);
        righe += std::to_string (static_cast<int> (t * 100)) + "%=" + std::to_string (thd).substr (0, 5) + " ";
    }
    prova (cresce && prima > 8.0 && livMin > -1.5 && livMax < 1.5, "drive a 200 Hz, distorsione che cresce: %s; volume %+.2f/%+.2f dB (limite 1,5)", righe.c_str(), livMin, livMax);

    p = Regola(); p.mix = 1;
    const auto liv = [&] (float t, double hz) { Regola g = p; g.tens = t; const Segnale s = seno (hz, fs, 3.0, 0.1); return dB (std::abs (riga (differenza (passa (R, g, s, fs), s), hz, fs)) / 0.1); };
    const double a0 = liv (0, 160), a1 = liv (1, 160), r0 = liv (0, 75) - liv (0, 40), r1 = liv (1, 75) - liv (1, 40);
    prova (a1 < a0 - 6.0 && r1 > r0 + 4.0, "Tension chiude il rumble: 160 Hz %.1f -> %.1f dB; risonanza a 75 Hz %+.1f -> %+.1f dB rispetto a 40 Hz", a0, a1, r0, r1);
}

//==================================================================================
void aliasing()
{
    titolo ("ALIASING A 44,1 KHZ E OVERSAMPLE 4X");
    const double fs = 44100.0;
    const auto misura = [&] (int q, Regola p, double hz, double amp, bool os) { p.os = os; return nonArmonico (passa (q, p, seno (hz, fs, 5.0, amp), fs), hz, fs, 60.0); };
    Regola p; p.hyp = 1; p.pitch = 0; p.phase = 0; p.rate = 0.1f;
    const double h1 = misura (H, p, 5011.0, 0.5, false), h4 = misura (H, p, 5011.0, 0.5, true);
    prova (h1 < limiti::alias1x, "Hypnotic, 5 kHz a -6 dBFS: 4x spento %.1f dBc (limite -60)", h1);
    prova (h4 < h1 - 10.0, "Hypnotic: 4x acceso %.1f dBc (almeno 10 dB meglio)", h4);
    p = Regola(); p.tens = 1; p.bpm = 300;
    double t1 = -400.0, t4 = -400.0, dove = 0.0;
    for (const double hz : { 457.0, 709.0, 1013.0, 1511.0, 2203.0, 3011.0, 5011.0 })
    {
        const double v = misura (T, p, hz, 1.0, false);
        if (v > t1) { t1 = v; dove = hz; }
        t4 = std::max (t4, misura (T, p, hz, 1.0, true));
    }
    prova (t1 < limiti::alias1x, "Tension, 7 toni da 457 Hz a 5 kHz a 0 dBFS: 4x spento, il peggiore %.1f dBc a %.0f Hz (limite -60)", t1, dove);
    t1 = t4 = -400.0;
    for (const double hz : { 457.0, 709.0, 1013.0, 1511.0 })
    {
        t1 = std::max (t1, misura (T, p, hz, 4.0, false));
        t4 = std::max (t4, misura (T, p, hz, 4.0, true));
    }
    prova (t4 < t1 - 10.0, "Tension spinta a +12 dBFS: 4x spento %.1f dBc, acceso %.1f dBc (almeno 10 dB meglio)", t1, t4);
    p = Regola(); p.mix = 1; p.cross = 300; p.cut = 400;
    const double r1 = misura (R, p, 291.0, 0.9, false);
    prova (r1 < -90.0, "Rumble, 291 Hz a -1 dBFS: %.1f dBc senza 4x (limite -90): qui il 4x non serve", r1);
}

//==================================================================================
void click()
{
    titolo ("CLICK CON AUTOMAZIONE VELOCE (gradini min/max ogni 150 ms)");
    const double fs = 48000.0;
    struct Voce { const char* nome; void (*f) (Regola&, bool); };
    const std::array<Voce, 18> voci {{
        { "hypnosis", [] (Regola& p, bool s) { p.hyp = s ? 1.0f : 0.0f; } },
        { "hypnosisRate", [] (Regola& p, bool s) { p.rate = s ? 5.0f : 0.1f; } },
        { "pitchMod", [] (Regola& p, bool s) { p.pitch = s ? 1.0f : 0.0f; } },
        { "phaseMod", [] (Regola& p, bool s) { p.phase = s ? 1.0f : 0.0f; } },
        { "chaosMode", [] (Regola& p, bool s) { p.caos = s; } },
        { "sync", [] (Regola& p, bool s) { p.sync = s; } },
        { "rumbleMix", [] (Regola& p, bool s) { p.mix = s ? 1.0f : 0.0f; } },
        { "rumbleCrossover", [] (Regola& p, bool s) { p.cross = s ? 300.0f : 120.0f; } },
        { "rumbleCutoff", [] (Regola& p, bool s) { p.cut = s ? 400.0f : 60.0f; } },
        { "rumblePhase", [] (Regola& p, bool s) { p.fase = s ? 180.0f : 0.0f; } },
        { "rumbleDuck", [] (Regola& p, bool s) { p.duck = s ? 1.0f : 0.0f; } },
        { "tension", [] (Regola& p, bool s) { p.tens = s ? 1.0f : 0.0f; } },
        { "cavity", [] (Regola& p, bool s) { p.cav = s; p.modello = 1; } },
        { "cavityModel", [] (Regola& p, bool s) { p.cav = true; p.modello = s ? 1 : 2; } },
        { "subPhaseLock", [] (Regola& p, bool s) { p.lock = s; } },
        { "oversample4x", [] (Regola& p, bool s) { p.os = s; } },
        { "bpm", [] (Regola& p, bool s) { p.bpm = s ? 150.0 : 90.0; } },
        { "tutti insieme", [] (Regola& p, bool s) { p.hyp = s ? 1.0f : 0.0f; p.mix = p.tens = p.hyp; p.cut = s ? 60.0f : 400.0f; p.os = s; p.cav = ! s; p.lock = s; } } }};
    for (const auto& v : voci)
    {
        Regola p; p.hyp = 0.7f; p.mix = 0.8f; p.tens = 0.6f; p.duck = 0.5f;
        v.f (p, false);
        auto c = nuova (TUTTI, fs, p);
        Segnale l = seno (60.0, fs, 5.0, 0.25), r = l;
        elabora (*c, l, r, 64, nullptr, [&] (std::size_t pos) { v.f (p, (pos / 7200) % 2 == 1); c->imposta (p); });
        const double hf = piccoHf (l, fs, 0.1);
        prova (hf < limiti::clickHf, "%-16s residuo sopra 5 kHz %.1f dBFS (limite -80)", v.nome, hf);
    }
}

//==================================================================================
void cavita()
{
    titolo ("CAVITA' E SUB PHASE LOCK");
    const double fs = 48000.0;
    const std::array<double, 9> freq {{ 38, 53, 58, 76, 97, 120, 141, 163, 262 }};
    std::array<std::array<double, 9>, 4> g {};
    for (std::size_t m = 0; m < 4; ++m)
        for (std::size_t f = 0; f < freq.size(); ++f)
        {
            Regola p; p.mix = 1; p.cut = 300; p.cross = 300; p.cav = m > 0; p.modello = m > 0 ? static_cast<int> (m) - 1 : 0;
            const Segnale s = seno (freq[f], fs, 4.0, 0.1);
            g[m][f] = dB (std::abs (riga (differenza (passa (R, p, s, fs), s), freq[f], fs)));
        }
    const char* nomi[] = { "CONCRETE", "STEEL", "BUNKER" };
    for (std::size_t m = 1; m < 4; ++m)
    {
        double maxD = 0.0, vicino = 1000.0;
        std::size_t dove = 0;
        for (std::size_t f = 0; f < 9; ++f) if (std::abs (g[m][f] - g[0][f]) > maxD) { maxD = std::abs (g[m][f] - g[0][f]); dove = f; }
        for (std::size_t n = 1; n < 4; ++n)
        {
            if (n == m) continue;
            double d = 0.0;
            for (std::size_t f = 0; f < 9; ++f) d = std::max (d, std::abs (g[m][f] - g[n][f]));
            vicino = std::min (vicino, d);
        }
        prova (maxD > 2.0 && maxD < 12.0 && vicino > 2.0, "%-8s effetto massimo %.1f dB a %.0f Hz (fra 2 e 12); diverso dagli altri modelli di almeno %.1f dB (minimo 2)", nomi[m - 1], maxD, freq[dove], vicino);
    }

    // Aggancio: correlazione calcolata qui, dall'audio, non letta dal modulo.
    double sommaOff = 0.0, sommaOn = 0.0, minOn = 1.0, peggior = 1.0, errIndicatore = 0.0;
    int casi = 0;
    for (const double bpm : { 128.0, 140.0, 150.0 })
        for (const float cross : { 120.0f, 200.0f, 300.0f })
            for (const float cut : { 90.0f, 200.0f })
            {
                double cor[2] = {};
                for (int on = 0; on < 2; ++on)
                {
                    Regola p; p.mix = 1; p.duck = 0.7f; p.cross = cross; p.cut = cut; p.lock = on == 1;
                    const Segnale x = casse (bpm, 0.2, fs, 16.0 * 60.0 / bpm);
                    Segnale l = x, r = x;
                    auto c = nuova (R, fs, p);
                    elabora (*c, l, r, 256, nullptr, niente);
                    const Segnale ru = differenza (l, x);
                    base::Svf a, b;
                    base::SvfCoef k; k.imposta (std::tan (pi * 110.0 / fs), std::sqrt (2.0));
                    double ab = 0, aa = 0, bb = 0;
                    for (std::size_t i = 0; i < x.size(); ++i)
                    {
                        a.passo (static_cast<double> (x[i]), k); b.passo (static_cast<double> (ru[i]), k);
                        if (i > x.size() / 2) { ab += a.basso * b.basso; aa += a.basso * a.basso; bb += b.basso * b.basso; }
                    }
                    cor[on] = ab / std::sqrt (aa * bb);
                    errIndicatore = std::max (errIndicatore, std::abs (cor[on] - static_cast<double> (c->r.getSubCorrelation())));
                }
                sommaOff += cor[0]; sommaOn += cor[1]; ++casi;
                minOn = std::min (minOn, cor[1]);
                peggior = std::min (peggior, cor[1] - cor[0]);
            }
    prova (minOn > 0.0 && peggior > -0.02 && sommaOn / casi > sommaOff / casi + 0.2,
           "Sub Phase Lock, %d casi: correlazione media %+.2f -> %+.2f (minimo +0,20), peggior caso acceso %+.2f, mai peggiora (minimo scarto %+.3f)",
           casi, sommaOff / casi, sommaOn / casi, minOn, peggior);
    prova (errIndicatore < 0.35, "indicatore di correlazione coerente con la misura esterna: scarto massimo %.2f (limite 0,35)", errIndicatore);

    // Chiave esterna: il rumble si aggancia alla cassa della chiave.
    double cor[2] = {};
    for (int on = 0; on < 2; ++on)
    {
        Regola p; p.mix = 1; p.lock = on == 1; p.fase = 0;
        const Segnale k = seno (50.0, fs, 8.0, 0.4);
        Segnale x (k.size());
        for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.4 * std::cos (2.0 * pi * 50.0 * static_cast<double> (i) / fs));
        const Segnale ru = differenza (passa (R, p, x, fs, 256, &k), x);
        cor[on] = std::cos (std::arg (riga (ru, 50, fs) / riga (k, 50, fs)));
    }
    prova (cor[1] > 0.99, "aggancio alla cassa della chiave esterna: correlazione %+.3f -> %+.3f (minimo 0,99)", cor[0], cor[1]);
}

//==================================================================================
void robustezza()
{
    titolo ("ROBUSTEZZA");
    const double fs = 48000.0;
    Regola p; p.hyp = 1; p.mix = 1; p.tens = 1; p.duck = 1; p.cav = true; p.lock = true; p.os = true; p.caos = true;
    {
        auto c = nuova (TUTTI, fs, p);
        Segnale l = rumore (fs, 12.0, 0.5f, 21), r = rumore (fs, 12.0, 0.5f, 22), k = l;
        for (std::size_t i = 48000; i < 52000; ++i)
        {
            const std::array<float, 5> veleno {{ std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 1.0e38f, 1.0e-41f }};
            l[i] = veleno[i % 5]; r[i] = veleno[(i / 3) % 5]; k[i] = veleno[(i / 7) % 5];
        }
        std::fill (l.begin() + 60000, l.end(), 0.0f); std::fill (r.begin() + 60000, r.end(), 0.0f); std::fill (k.begin() + 60000, k.end(), 0.0f);
        elabora (*c, l, r, 200, &k, niente);
        bool ok = true;
        for (std::size_t i = 0; i < l.size(); ++i) ok = ok && base::finito (static_cast<double> (l[i])) && base::finito (static_cast<double> (r[i]));
        const double resto = dB (picco (l, l.size() - 4800));
        prova (ok && resto < -100.0, "NaN, Inf, 1e38 e denormali su ingresso e chiave: uscita sempre finita, silenzio dopo %.0f dBFS (limite -100)", resto);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        Regola q; q.hyp = q.rate = q.pitch = q.phase = q.mix = q.cross = q.cut = q.fase = q.duck = q.tens = nan; q.bpm = std::nan ("");
        c->imposta (q);
        c->r.setTensionModulation (nan, nan);
        Segnale a = rumore (fs, 1.0, 0.5f, 3), b = a;
        elabora (*c, a, b, 64, nullptr, niente);
        prova (base::finito (picco (a)) && picco (a) < 10.0, "parametri NaN ignorati: picco %.2f", picco (a));
    }
    {
        // Blocchi diversi, stesso suono.
        Segnale ref;
        bool uguali = true;
        const Segnale x = casse (138.0, 0.2, fs, 3.0);
        for (const int b : { 512, 1, 37, 4096 })
        {
            const Segnale y = passa (TUTTI, p, x, fs, b);
            if (ref.empty()) ref = y; else uguali = uguali && identici (ref, y);
        }
        prova (uguali, "blocchi da 1, 37, 512 e 4096 campioni: uscita identica bit per bit");
    }
    {
        // Fuzz: parametri, blocchi, canali e frequenze a caso, con sorveglianza dei bordi dei buffer.
        Caso g (12345);
        auto c = std::make_unique<Catena>();
        const std::array<double, 7> fsv {{ 192000, 44100, 96000, 48000, 88200, 176400, 44100 }};
        bool bordi = true, finiti = true;
        double massimo = 0.0;
        long blocchi = 0;
        for (int giro = 0; giro < 42; ++giro)
        {
            c->prepara (fsv[static_cast<std::size_t> (giro) % 7], 256);
            for (int b = 0; b < 250; ++b, ++blocchi)
            {
                Regola q;
                q.hyp = g.uno() * 1.4f - 0.2f; q.rate = g.uno() * 8 - 1; q.pitch = g.uno(); q.phase = g.uno(); q.mix = g.uno() * 1.4f - 0.2f;
                q.cross = g.uno() * 500; q.cut = g.uno() * 600; q.fase = g.uno() * 400 - 20; q.duck = g.uno(); q.tens = g.uno() * 1.4f - 0.2f;
                q.bpm = static_cast<double> (g.uno()) * 500.0 - 20.0; q.caos = g.uno() > 0.5f; q.sync = g.uno() > 0.5f; q.os = g.uno() > 0.5f;
                q.cav = g.uno() > 0.5f; q.lock = g.uno() > 0.5f; q.modello = static_cast<int> (g.intero() % 3);
                c->imposta (q);
                const int n = static_cast<int> (g.intero() % 1500), nc = 1 + static_cast<int> (g.intero() % 2);
                std::array<Segnale, 3> v;
                for (auto& s : v)
                {
                    s.assign (static_cast<std::size_t> (n) + 32, 7.5f);
                    for (std::size_t i = 16; i < static_cast<std::size_t> (n) + 16; ++i) s[i] = g.bip();
                }
                float* o[2] = { v[0].data() + 16, v[1].data() + 16 };
                const float* k[1] = { v[2].data() + 16 };
                const bool conChiave = g.uno() > 0.5f;
                c->processa (o, nc, n, conChiave ? k : nullptr, conChiave ? 1 : 0);
                for (auto& s : v)
                    for (std::size_t i = 0; i < 16; ++i)
                        bordi = bordi && std::abs (s[i] - 7.5f) <= 0.0f && std::abs (s[static_cast<std::size_t> (n) + 16 + i] - 7.5f) <= 0.0f;
                for (int ch = 0; ch < nc; ++ch)
                    for (int i = 0; i < n; ++i)
                    {
                        finiti = finiti && base::finito (static_cast<double> (o[ch][i]));
                        massimo = std::max (massimo, static_cast<double> (std::abs (o[ch][i])));
                    }
            }
        }
        prova (bordi && finiti && massimo < 20.0, "fuzz %ld blocchi, 42 cambi di frequenza: bordi intatti, tutto finito, picco %.2f (limite 20)", blocchi, massimo);
    }
    {
        auto c = nuova (TUTTI, fs, p);
        Segnale l = rumore (fs, 2.0, 0.5f, 31), r = l;
        const long prima = allocazioni;
        elabora (*c, l, r, 64, &l, [&] (std::size_t pos)
        {
            Regola q = p;
            const bool s = (pos / 9600) % 2 == 0;
            q.hyp = q.mix = q.tens = s ? 1.0f : 0.0f; q.os = s; q.lock = s; q.modello = s ? 1 : 2; q.bpm = s ? 120 : 150;
            c->imposta (q);
        });
        const long dopo = allocazioni;
        prova (dopo == prima, "allocazioni di memoria durante l'audio e i setter: %ld (limite 0)", dopo - prima);
    }
}

//==================================================================================
void prestazioni()
{
    titolo ("PROCESSORE E MEMORIA (mediana di 9 misure, blocchi da 128)");
    Regola riposo, normale, peggio;
    normale.hyp = 0.5f; normale.mix = 0.5f; normale.duck = 0.7f; normale.tens = 0.3f;
    peggio.hyp = 1; peggio.mix = 1; peggio.duck = 1; peggio.tens = 1; peggio.caos = true; peggio.cav = true; peggio.lock = true; peggio.os = true; peggio.rate = 5;
    for (const double fs : { 48000.0, 96000.0 })
    {
        std::array<double, 3> cpu {};
        std::size_t j = 0;
        for (const auto& base0 : { riposo, normale, peggio })
        {
            auto c = nuova (TUTTI, fs, base0);
            const Segnale kick = casse (138.0, 0.2, fs, 2.0), ru = rumore (fs, 2.0, 0.1f, 41);
            std::vector<double> t;
            for (int giro = 0; giro < 9; ++giro)
            {
                Segnale l (kick.size()), r (kick.size());
                for (std::size_t i = 0; i < l.size(); ++i) { l[i] = kick[i] + ru[i]; r[i] = kick[i] - ru[i]; }
                const auto t0 = std::chrono::steady_clock::now();
                elabora (*c, l, r, 128, nullptr, [&] (std::size_t pos)
                {
                    Regola q = base0;
                    if (j == 2) { q.cut = (pos / 128) % 2 == 0 ? 100.0f : 300.0f; q.cross = q.cut; q.fase = q.cut; q.tens = q.cut > 200 ? 1.0f : 0.9f; }   // tutto automatizzato
                    c->imposta (q);
                });
                t.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2.0 * 100.0);
            }
            std::sort (t.begin(), t.end());
            cpu[j++] = t[4];
        }
        const double lim = fs < 50000 ? limiti::cpuPeggiore48 : limiti::cpuPeggiore96;
        prova (cpu[2] < lim, "%.0f Hz: a riposo %.3f %%, normale %.2f %%, peggiore %.2f %% di un core (limite %.0f)", fs, cpu[0], cpu[1], cpu[2], lim);
    }
    for (const double fs : { 48000.0, 96000.0, 192000.0 })
    {
        auto c = nuova (TUTTI, fs, normale);
        const double mb = static_cast<double> (c->h.getMemoryBytes() + c->r.getMemoryBytes() + c->t.getMemoryBytes()) / 1048576.0;
        prova (mb < limiti::ram48 * fs / 48000.0, "%.0f Hz: memoria per istanza %.2f MB (limite %.1f)", fs, mb, limiti::ram48 * fs / 48000.0);
    }
}

//==================================================================================
void livelli()
{
    titolo ("CATENA COMPLETA E LATENZA");
    const double fs = 48000.0;
    // Latenza zero: con tutto acceso tranne Hypnosis l'impulso esce sullo stesso campione.
    Regola p; p.mix = 1; p.tens = 1; p.os = true;
    Segnale x (4096, 0.0f);
    x[1000] = 0.5f;
    const Segnale y = passa (R | T, p, x, fs);
    std::size_t m = 0;
    for (std::size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[m])) m = i;
    prova (m == 1000 && HypnoticEngine::getLatencySamples() + RumbleShaper::getLatencySamples() + TensionMacro::getLatencySamples() == 0,
           "latenza dichiarata 0, misurata %d campioni (Rumble + Tension, 4x acceso)", static_cast<int> (m) - 1000);
    p.hyp = 1; p.duck = 0.8f; p.hyp = 1;
    const Segnale k = casse (138.0, 0.2, fs, 8.0);
    const double pk = picco (passa (TUTTI, p, k, fs));
    const Segnale soloR = differenza (passa (R, p, k, fs), k);
    prova (pk < 4.0, "casse a -2 dBFS, tutto al massimo: picco d'uscita %+.1f dBFS (limite +12: Output Gain compensa)", dB (pk));
    prova (dB (rms (soloR, 96000, 384000) / rms (k, 96000, 384000)) > -15.0, "rumble presente: %.1f dB rispetto alla cassa (minimo -15)", dB (rms (soloR, 96000, 384000) / rms (k, 96000, 384000)));
}
} // namespace

/** E024, E025, E026: leggi dei controlli su tutta la corsa. Soglie scritte prima di misurare. */
static void leggi()
{
    titolo ("LEGGI REGOLARI SU TUTTA LA CORSA");
    const double fs = 48000.0;
    constexpr std::array<float, 5> corsa {{ 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }};

    // --- E025: Phase Mod da solo (Pitch Mod a zero)
    std::array<double, 5> mossa {};
    double cent = 0.0;
    const auto livelli = [&] (const Segnale& y, double hz, double& lo, double& hi)
    {
        lo = 100.0; hi = -100.0;
        for (std::size_t n = 72000; n + 4800 < y.size(); n += 2400)
        {
            const double g = dB (std::abs (riga (y, hz, fs, n, n + 4800)) / 0.1);
            lo = std::min (lo, g); hi = std::max (hi, g);
        }
    };
    for (std::size_t j = 0; j < corsa.size(); ++j)
    {
        Regola p; p.hyp = 1; p.pitch = 0; p.phase = corsa[j]; p.rate = 0.7f;
        const Segnale y = passa (H, p, seno (1000.0, fs, 20.0, 0.1), fs);
        std::vector<double> f;
        double prima = 0.0, giro = 0.0;
        for (std::size_t n = 72000; n + 480 < y.size(); n += 480)
        {
            const double a = std::arg (riga (y, 1000.0, fs, n, n + 480));
            giro += f.empty() ? 0.0 : std::remainder (a - prima, 2.0 * pi);
            if (! f.empty() && j == 4) cent = std::max (cent, std::abs (1200.0 * std::log2 (1.0 + std::remainder (a - prima, 2.0 * pi) / (2.0 * pi * 10.0))));
            prima = a;
            f.push_back (giro);
        }
        double m = 0.0, q = 0.0;
        for (const double v : f) m += v / static_cast<double> (f.size());
        for (const double v : f) q += (v - m) * (v - m) / static_cast<double> (f.size());
        mossa[j] = std::sqrt (q);
    }
    double passoMin = 1.0, passoMax = 0.0;
    for (std::size_t j = 1; j < 5; ++j)
    {
        const double quota = (mossa[j] - mossa[j - 1]) / (mossa[4] - mossa[0]);
        passoMin = std::min (passoMin, quota); passoMax = std::max (passoMax, quota);
    }
    prova (mossa[4] > 0.12 && passoMin > 0.15 && passoMax < 0.35,
           "E025 - Phase Mod 0/25/50/75/100, fase mossa a 1 kHz: %.3f %.3f %.3f %.3f %.3f rad (minimo 0,12); ogni quarto di corsa vale fra %.0f e %.0f %% (limiti 15-35)",
           mossa[0], mossa[1], mossa[2], mossa[3], mossa[4], 100.0 * passoMin, 100.0 * passoMax);
    double lo = 0.0, hi = 0.0, bassi = 0.0;
    Regola p; p.hyp = 1; p.pitch = 0; p.rate = 0.7f;
    for (const double hz : { 40.0, 60.0, 110.0 })
    {
        livelli (passa (H, p, seno (hz, fs, 12.0, 0.1), fs), hz, lo, hi);
        bassi = std::max (bassi, hi - lo);
    }
    p.phase = 0.0f;
    livelli (passa (H, p, seno (8000.0, fs, 20.0, 0.1), fs), 8000.0, lo, hi);
    const double fermo = hi - lo;
    p.phase = 1.0f;
    livelli (passa (H, p, seno (8000.0, fs, 20.0, 0.1), fs), 8000.0, lo, hi);
    prova (hi - lo > fermo + 1.0 && hi - lo < 4.0 && bassi < 0.3 && cent < 1.2,
           "E025 - brillantezza a 8 kHz: si muove di %.2f dB (fra 1 e 4; a Phase Mod zero %.2f); bassi 40-110 Hz fermi entro %.2f dB (limite 0,3); stonatura %.2f cent (limite 1,2)", hi - lo, fermo, bassi, cent);

    // --- E026: la Tension chiude il rumble senza mai riaprirlo
    const Segnale n = rumore (fs, 4.0, 0.2f, 5);
    double risalita = -100.0, meta = 100.0, tutto = 100.0, pesoMin = 100.0, pesoMax = -100.0;
    for (const float taglio : { 60.0f, 130.0f, 250.0f, 400.0f })
    {
        double prima = 0.0, inizio = 0.0, peso = 0.0;
        for (int j = 0; j <= 10; ++j)
        {
            Regola g; g.mix = 1; g.cross = 300; g.cut = taglio; g.tens = static_cast<float> (j) / 10.0f;
            const Segnale s = differenza (passa (R, g, n, fs), n);
            const double e = 10.0 * std::log10 (energiaBanda (s, 250, 450, fs)), w = 10.0 * std::log10 (energiaBanda (s, 25, 450, fs));
            if (j == 0) { inizio = e; peso = w; }
            else risalita = std::max (risalita, e - prima);
            if (j == 5) meta = std::min (meta, inizio - e);
            if (j == 10) tutto = std::min (tutto, inizio - e);
            pesoMin = std::min (pesoMin, w - peso); pesoMax = std::max (pesoMax, w - peso);
            prima = e;
        }
    }
    prova (risalita < 0.0 && meta > 2.0 && tutto > 5.0 && pesoMin > -5.0 && pesoMax < 0.5,
           "E026 - Tension 0-100 a passi di 10, 4 tagli: 250-450 Hz non risale mai (passo peggiore %+.2f dB), a meta' almeno -%.1f dB (minimo 2), in fondo -%.1f (minimo 5); peso del rumble fra %+.1f e %+.1f dB (limiti -5 e +0,5)",
           risalita, meta, tutto, pesoMin, pesoMax);

    // --- E024: il drive segue poco il livello e resta presente anche piano
    double largo = 0.0, sporco = 100.0;
    for (const float t : { 0.25f, 0.5f, 0.75f, 1.0f })
    {
        double a = 100.0, b = -100.0;
        for (const double amp : { 0.0625, 0.25, 0.5 })
        {
            Regola g; g.tens = t; g.bpm = 40;
            const Segnale s = passa (T, g, seno (200.0, fs, 1.0, amp), fs);
            const double v = dB (rms (s, 24000, 48000) / (amp / std::sqrt (2.0)));
            a = std::min (a, v); b = std::max (b, v);
            if (t >= 1.0f && amp < 0.1)
            {
                double arm = 0.0;
                for (int k = 2; k < 12; ++k) arm += std::norm (riga (s, 200.0 * k, fs, 24000, 48000));
                sporco = 100.0 * std::sqrt (arm) / std::abs (riga (s, 200, fs, 24000, 48000));
            }
        }
        largo = std::max (largo, b - a);
    }
    prova (largo < 3.0 && sporco > 4.0, "E024 - drive, tono da -24 a -6 dBFS: il volume cambia al massimo di %.2f dB (limite 3); a -24 dBFS distorsione ancora %.1f %% (minimo 4)", largo, sporco);
}

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    std::printf ("HYPNOSIS CORE - prove DSP - %s\n", juce::SystemStats::getJUCEVersion().toRawUTF8());
    trasparenza();
    intonazione();
    caos();
    crossover();
    allineamento();
    stereo();
    tempi();
    ducking();
    coda();
    aliasing();
    click();
    cavita();
    robustezza();
    livelli();
    leggi();
    prestazioni();
    std::printf ("\nESITO: %s (%d su %d)\n", fallite == 0 ? "TUTTE SUPERATE" : "CI SONO PROVE FALLITE", superate, superate + fallite);
    return fallite == 0 ? 0 : 1;
}
