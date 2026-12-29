#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  TensionMacro.h : un solo controllo 0..1 per i build-up.
//
//  Con TENSION che sale, insieme:
//   1. drive armonico sul medio-basso (90-450 Hz, solo Mid: il sub resta mono);
//   2. chiusura e risonanza del filtro del rumble (valori da passare a RumbleShaper);
//   3. larghezza stereo: scaffale sul Side, 0,1 dB a 200 Hz e pieno da circa 450 Hz in su;
//   4. micro-delay poliritmico 3/16 e 5/16 agganciato al BPM, filtrato 300 Hz - 4,5 kHz.
//  A TENSION = 0 l'uscita e' identica all'ingresso, bit per bit.
//==============================================================================
#include "HypnoticEngine.h"

namespace hypnosis
{
class TensionMacro
{
public:
    /** Limiti del BPM: la memoria del ritardo e' calcolata sul minimo. */
    static constexpr double bpmMin = 40.0, bpmMax = 300.0;
    /** Dissolvenza fra vecchio e nuovo tempo. Dopo un cambio di BPM i ritardi sono esatti (errore
        entro mezzo campione) in al massimo due dissolvenze: 100 ms piu' un campione. */
    static constexpr double dissolvenzaSecondi = 0.050;

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        fs = base::frequenzaValida (sampleRate);
        linea.assign (static_cast<std::size_t> (fs * 60.0 / bpmMin * 1.25) + 4, 0.0f);
        tens.prepara (fs, 0.060);
        quattroX.prepara (fs, 0.020);
        gDc = base::GUnPolo (base::frequenzaDcBlocker, fs);
        gHp = base::GUnPolo (90.0, fs);
        cLp.imposta (base::gTpt (450.0, fs), std::sqrt (2.0));
        for (std::size_t i = 0; i < 2; ++i)
            cHp[i].imposta (base::gTpt (300.0, fs), kButter4[i]);
        cLpDelay.imposta (base::gTpt (4500.0, fs), std::sqrt (2.0));
        passoDiss = 1.0 / std::max (1.0, dissolvenzaSecondi * fs);
        passoIngresso = 1.0 / std::max (1.0, 0.010 * fs);
        reset();
    }

    void reset() noexcept
    {
        tens.salta();
        quattroX.salta();
        azzeraStati();
        tempoAttuale = tempoRichiesto();
        dormiente = true;
    }

    //--- parametri -------------------------------------------------------------
    void setTension (float v01) noexcept     { if (base::finito (v01)) tens.imposta (base::limita (v01, 0.0, 1.0)); }
    void setOversampling (bool on) noexcept  { quattroX.imposta (on ? 1.0 : 0.0); }
    /** BPM della host, da passare a ogni blocco; valori assenti o assurdi fanno usare 120. */
    void setTempo (double nuovoBpm) noexcept
    {
        bpm = base::finito (nuovoBpm) && nuovoBpm > 0.0 ? base::limita (nuovoBpm, bpmMin, bpmMax) : 120.0;
    }

    /** Curve da passare a RumbleShaper::setTensionModulation. Il filtro si chiude subito e la risonanza
        arriva nella seconda meta' della corsa: cosi' il picco non riapre mai la banda (E026). */
    static float rumbleClosureOctaves (float t) noexcept
    {
        const float x = std::min (1.0f, std::max (0.0f, t));
        return x * (1.54f - 0.44f * x);
    }
    static float rumbleResonance (float t) noexcept
    {
        const float x = std::min (1.0f, std::max (0.0f, t));
        return 0.70710678f + 2.8f * x * x * x * x;
    }

    //--- informazioni ------------------------------------------------------------
    static constexpr int getLatencySamples() noexcept { return 0; }
    int getDelay3Samples() const noexcept    { return static_cast<int> (tempoAttuale.t3); }   // solo thread audio
    int getDelay5Samples() const noexcept    { return static_cast<int> (tempoAttuale.t5); }   // solo thread audio
    bool isTempoSettled() const noexcept     { return diss >= 1.0 && tempoAttuale == tempoRichiesto(); }

    //--- audio ---------------------------------------------------------------------
    void process (float* const* canali, int numCanali, int numCampioni) noexcept
    {
        const juce::ScopedNoDenormals senzaDenormali;
        const int nc = std::min (numCanali, 2);
        if (linea.empty() || nc <= 0)
            return;

        for (int i = 0; i < numCampioni; ++i)
        {
            const float l = base::sanifica (canali[0][i]);
            const float r = nc > 1 ? base::sanifica (canali[1][i]) : l;
            const double t = tens.prossimo(), os = quattroX.prossimo();
            if (tens.spento())
            {
                if (! dormiente)
                {
                    azzeraStati();
                    dormiente = true;
                }
                canali[0][i] = l;
                if (nc > 1)
                    canali[1][i] = r;
                continue;
            }
            if (dormiente)
            {
                dormiente = false;
                tempoAttuale = tempoRichiesto();
            }
            calcola (canali, nc, i, static_cast<double> (l), static_cast<double> (r), t, os);
        }

        const double s = std::abs (bandaLp.s1) + std::abs (bandaLp.s2) + std::abs (dc.s) + std::abs (scaffale[1].s1)
                       + std::abs (scaffale[1].s2) + std::abs (lpDelay.s1) + std::abs (lpDelay.s2) + std::abs (hpDelay[1].s2);
        if (! base::finito (s))
            azzeraStati();
    }

    void process (juce::AudioBuffer<float>& b) noexcept
    {
        process (b.getArrayOfWritePointers(), b.getNumChannels(), b.getNumSamples());
    }

    std::size_t getMemoryBytes() const noexcept { return sizeof (*this) + linea.capacity() * sizeof (float); }

private:
    static constexpr std::array<double, 2> kButter4 {{ 1.8477590650225735, 0.7653668647301796 }};
    static constexpr double frequenzaScaffale = 320.0;

    struct Tempo
    {
        std::size_t t3 = 1, t5 = 1;
        bool operator== (const Tempo& o) const noexcept { return t3 == o.t3 && t5 == o.t5; }
    };

    /** 3/16 = 0,75 quarti; 5/16 = 1,25 quarti. */
    Tempo tempoRichiesto() const noexcept
    {
        const double quarto = fs * 60.0 / bpm;
        const std::size_t limite = linea.empty() ? 1 : linea.size() - 1;
        return { std::min (limite, static_cast<std::size_t> (0.75 * quarto + 0.5)),
                 std::min (limite, static_cast<std::size_t> (1.25 * quarto + 0.5)) };
    }

    /** Prima che la linea si riempia si legge silenzio: cosi' non serve azzerare la memoria nel thread audio. */
    double leggi (std::size_t ritardo) const noexcept
    {
        if (ritardo > scritti)
            return 0.0;
        const std::size_t p = scrittura >= ritardo ? scrittura - ritardo : scrittura + linea.size() - ritardo;
        return static_cast<double> (linea[p]);
    }

    void calcola (float* const* canali, int nc, int i, double l, double r, double t, double os) noexcept
    {
        double mid = 0.5 * (l + r), side = 0.5 * (l - r);
        const double ingresso = mid;

        // --- 1. drive del medio-basso: si somma solo la differenza, compensata a -12 dBFS.
        // Miscela parallela al 60 % e curva piu' asimmetrica: le armoniche pari non tolgono livello alla
        // fondamentale, quindi c'e' grinta anche piano e il volume segue poco il livello d'ingresso (E024).
        bandaLp.passo (bandaHp.alto (mid, gHp), cLp);
        constexpr double rif = 0.25;
        const double k = 1.0 + 4.0 * t * t, kr = k * rif;
        // Il secondo fattore toglie la fondamentale in piu' di un'onda schiacciata .
        const double comp = std::sqrt (1.0 + kr * kr) / (k * (1.0 + 0.30 * kr * kr / (1.0 + kr * kr)));
        const double t0 = driveT0, scala = comp * driveInv;
        const auto residuo = [=] (double u) { return (base::curva (k * u + bias) - t0) * scala - u; };
        if (os > 0.0 && ! osAttivo)
            sovra.azzera();
        osAttivo = os > 0.0;
        double d = os < 1.0 ? residuo (bandaLp.basso) : 0.0;
        if (os > 0.0)
            d += os * (sovra.processa (bandaLp.basso, residuo) - d);
        mid += 0.60 * t * (2.0 - t) * dc.alto (d, gDc);

        // --- 3. larghezza: scaffale alto del 4 ordine, solo sul Side
        if (nc > 1)
        {
            if (! tens.eFermo() || daAggiornare)
            {
                rapporto = std::sqrt (std::sqrt (1.0 + 0.8 * t));      // fino a +5,1 dB di Side
                const double g = base::gTpt (frequenzaScaffale * rapporto, fs);
                for (std::size_t j = 0; j < 2; ++j)
                    cScaffale[j].imposta (g, kButter4[j]);
                daAggiornare = false;
            }
            for (std::size_t j = 0; j < 2; ++j)
            {
                scaffale[j].passo (side, cScaffale[j]);
                side = scaffale[j].basso + rapporto * cScaffale[j].k * scaffale[j].banda
                     + rapporto * rapporto * scaffale[j].alto (side, cScaffale[j]);
            }
        }

        // --- 4. ritardi 3/16 e 5/16: al cambio di BPM dissolvenza fra le due letture
        if (diss >= 1.0)
        {
            const Tempo nuovo = tempoRichiesto();
            if (! (nuovo == tempoAttuale))
            {
                tempoVecchio = tempoAttuale;
                tempoAttuale = nuovo;
                diss = 0.0;
            }
        }
        double e3 = leggi (tempoAttuale.t3), e5 = leggi (tempoAttuale.t5);
        if (diss < 1.0)
        {
            diss = std::min (1.0, diss + passoDiss);
            const double s = diss * diss * (3.0 - 2.0 * diss);
            const double v3 = leggi (tempoVecchio.t3), v5 = leggi (tempoVecchio.t5);
            e3 = v3 + s * (e3 - v3);
            e5 = v5 + s * (e5 - v5);
        }
        // Filtri con guadagno <= 1 dentro il giro e ritorno <= 0,45: il giro e' sempre stabile.
        double w = ingresso * apertura + (0.2 + 0.25 * t) * 0.5 * (e3 + e5);
        apertura = std::min (1.0, apertura + passoIngresso);
        for (std::size_t j = 0; j < 2; ++j)
        {
            hpDelay[j].passo (w, cHp[j]);
            w = hpDelay[j].alto (w, cHp[j]);
        }
        lpDelay.passo (w, cLpDelay);
        linea[scrittura] = static_cast<float> (lpDelay.basso);
        if (++scrittura == linea.size())
            scrittura = 0;
        scritti = std::min (scritti + 1, linea.size() - 1);

        const double wet = 0.38 * t * std::sqrt (t);
        if (nc > 1)
        {
            canali[0][i] = static_cast<float> (mid + side + wet * (0.80 * e3 + 0.35 * e5));
            canali[1][i] = static_cast<float> (mid - side + wet * (0.35 * e3 + 0.80 * e5));
        }
        else
        {
            canali[0][i] = static_cast<float> (mid + wet * 0.575 * (e3 + e5));
        }
    }

    void azzeraStati() noexcept
    {
        bandaHp.azzera();
        dc.azzera();
        for (auto* p : { &bandaLp, &scaffale[0], &scaffale[1], &hpDelay[0], &hpDelay[1], &lpDelay })
            p->azzera();
        sovra.azzera();
        scritti = 0;
        scrittura = 0;
        apertura = 0.0;
        diss = 1.0;
        daAggiornare = true;
    }

    static constexpr double bias = 0.5;
    const double driveT0 = base::curva (bias), driveInv = 1.0 / base::curvaDerivata (bias);

    double fs = 44100.0, bpm = 120.0, gDc = 0.0, gHp = 0.0;
    double diss = 1.0, passoDiss = 1.0, apertura = 0.0, passoIngresso = 1.0, rapporto = 1.0;
    bool dormiente = true, daAggiornare = true, osAttivo = false;
    base::Morbido tens { 0.0 }, quattroX { 0.0 };
    base::UnPolo bandaHp, dc;
    base::Svf bandaLp, lpDelay;
    std::array<base::Svf, 2> scaffale, hpDelay;
    base::SvfCoef cLp, cLpDelay;
    std::array<base::SvfCoef, 2> cScaffale, cHp;
    base::Sovracampiona4x sovra;
    std::vector<float> linea;
    std::size_t scrittura = 0, scritti = 0;
    Tempo tempoAttuale, tempoVecchio;
};
} // namespace hypnosis
