#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  RumbleShaper.h : generatore di rumble sotto la cassa.
//
//  uscita = segnale diretto (Side sotto 110 Hz tolto) + rumble * mix
//
//  rumble (sempre MONO, quindi correlazione +1 per costruzione):
//    Mid -> passa-basso Linkwitz-Riley 4 ordine -> 4 all-pass dispersivi -> soft-clip asimmetrico
//    -> DC blocker 18 Hz -> passa-basso dinamico SVF -> [cavita'] -> auto-ducker -> rotazione di fase
//
//  Perche' il segnale diretto NON passa dal crossover: alti + bassi di un LR4 danno il segnale
//  originale con la fase ruotata. Qui i bassi diretti non vengono lavorati, quindi quella somma
//  servirebbe solo a rovinare la fase della cassa. Usando l'originale, con Mix = 0 un segnale mono
//  esce identico bit per bit e non serve nessuna dissolvenza.
//==============================================================================
#include "HypnoticEngine.h"

namespace hypnosis
{
namespace base
{
/** Crossover Linkwitz-Riley del 4 ordine (24 dB/ottava). */
class CrossoverLR4
{
public:
    void azzera() noexcept { for (auto* s : { &a, &b, &c }) s->azzera(); }
    void imposta (double hz, double fs) noexcept { k.imposta (gTpt (hz, fs), 1.4142135623730951); }

    double soloBassi (double x) noexcept
    {
        a.passo (x, k);
        b.passo (a.basso, k);
        return b.basso;
    }
    void dividi (double x, double& bassi, double& alti) noexcept
    {
        a.passo (x, k);
        const double h = a.alto (x, k);
        b.passo (a.basso, k);
        c.passo (h, k);
        bassi = b.basso;
        alti = c.alto (h, k);
    }

private:
    SvfCoef k;
    Svf a, b, c;
};

/** Mono-maker: passa-alto ELLITTICO del 4 ordine sul Side. Sotto 110 Hz toglie almeno 39,7 dB,
    sopra 189 Hz passa intero (ondulazione 0,3 dB). */
class MonoMaker
{
public:
    void prepara (double fs) noexcept
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            c[i].imposta (gTpt (bordo * polo[i], fs), 1.0 / q[i]);
            z2[i] = (zero[i] / polo[i]) * (zero[i] / polo[i]);
        }
        azzera();
    }
    void azzera() noexcept { for (auto& x : s) x.azzera(); }
    double alto (double x) noexcept
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            s[i].passo (x, c[i]);
            x = s[i].alto (x, c[i]) + z2[i] * s[i].basso;
        }
        return x;
    }
    static constexpr double bordo = 110.0;

private:
    static constexpr std::array<double, 2> polo {{ 1.622209308, 2.366281183 }}, q {{ 3.320852321, 0.696409863 }},
                                           zero {{ 0.937015968, 0.416798596 }};
    std::array<SvfCoef, 2> c;
    std::array<double, 2> z2 {};
    std::array<Svf, 2> s;
};

/** All-pass di Schroeder con un all-pass del 1 ordine dentro il giro: resta all-pass (nessuna
    colorazione statica) ma crea una coda vera, con i sub che arrivano piu' tardi ("gommosa"). */
class AllPassDispersivo
{
public:
    void prepara (int campioni, double GInterno)
    {
        buf.assign (static_cast<std::size_t> (std::max (1, campioni)), 0.0f);
        G = GInterno;
        azzera();
    }
    void azzera() noexcept
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        pos = 0;
        ap.azzera();
    }
    double passo (double x) noexcept
    {
        const double w = ap.allPass (static_cast<double> (buf[pos]), G);
        const double y = w - g * x;
        buf[pos] = static_cast<float> (x + g * y);
        if (++pos == buf.size())
            pos = 0;
        return y;
    }
    std::size_t byte() const noexcept { return buf.capacity() * sizeof (float); }

private:
    static constexpr double g = 0.7;
    std::vector<float> buf;
    std::size_t pos = 0;
    UnPolo ap;
    double G = 0.0;
};
} // namespace base

//==============================================================================
class RumbleShaper
{
public:
    enum class CavityModel { concrete, steel, bunker };

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        fs = base::frequenzaValida (sampleRate);
        const auto primo = [] (int n)
        {
            for (n = std::max (3, n | 1);; n += 2)
            {
                bool ok = true;
                for (int d = 3; d * d <= n && ok; d += 2)
                    ok = (n % d) != 0;
                if (ok)
                    return n;
            }
        };
        constexpr std::array<double, 4> tempi {{ 0.0113, 0.0179, 0.0293, 0.0417 }};
        for (std::size_t i = 0; i < 4; ++i)
            coda[i].prepara (primo (static_cast<int> (fs * tempi[i])), base::GUnPolo (90.0, fs));

        for (auto* p : { &mix, &duck, &chiusura, &kSvf, &gSvf })
            p->prepara (fs, 0.040);
        for (auto* p : { &cross, &cut })
            p->prepara (fs, 0.050);
        fase.prepara (fs, 0.120);
        chiaveEsterna.prepara (fs, 0.020);
        cavita.prepara (fs, 0.030);

        sideMono.prepara (fs);
        gDc = base::GUnPolo (base::frequenzaDcBlocker, fs);
        gRil = base::GUnPolo (350.0, fs);
        c110.imposta (base::gTpt (110.0, fs), std::sqrt (2.0));
        for (std::size_t i = 0; i < 3; ++i)
        {
            gHa[i] = base::GUnPolo (hilbertA[i], fs);
            gHb[i] = base::GUnPolo (hilbertB[i], fs);
        }
        rPicco = std::exp (-1.0 / (0.040 * fs));
        aVeloce = base::coefUnPolo (0.001, fs);
        aLento = base::coefUnPolo (0.150, fs);
        rLento = base::coefUnPolo (0.040, fs);
        aDuck = base::coefUnPolo (0.003, fs);
        rDuck = base::coefUnPolo (0.130, fs);
        aDuck2 = base::coefUnPolo (0.0015, fs);
        aDin = base::coefUnPolo (0.015, fs);
        rDin = base::coefUnPolo (0.200, fs);
        aCorr = base::coefUnPolo (0.400, fs);
        kAggancio = base::coefUnPolo (0.100, fs / passiControllo);
        maxAggancio = 2.0 * base::pi * 1.5 * passiControllo / fs;
        campioniNota = std::max (1, static_cast<int> (tenutaNotaSecondi * fs));
        reset();
    }

    void reset() noexcept
    {
        for (auto* p : { &mix, &duck, &chiusura, &kSvf, &gSvf, &cross, &cut, &fase, &chiaveEsterna, &cavita })
            p->salta();
        sideMono.azzera();
        azzeraRumble();
        dormiente = true;
        contatore = 0;
        tenutaNota = 0;
        modelloAttivo = modelloRichiesto;
        preparaCavita();
        cavita.imposta (cavitaAccesa ? 1.0 : 0.0);
        pubCorrelazione.store (0.0f, std::memory_order_relaxed);
        pubDuck.store (1.0f, std::memory_order_relaxed);
    }

    //--- parametri -------------------------------------------------------------
    void setMix (float v01) noexcept         { imposta (mix, v01, 0.0, 1.0); }
    void setCrossoverHz (float hz) noexcept  { imposta (cross, hz, 120.0, 300.0); }
    void setCutoffHz (float hz) noexcept     { imposta (cut, hz, 60.0, 400.0); }
    void setDucking (float v01) noexcept     { imposta (duck, v01, 0.0, 1.0); }

    /** 0..360 gradi di ritardo di fase del rumble, uguale su tutta la banda 25-500 Hz.
        0 e 360 sono lo stesso punto e il passaggio prende sempre la via piu' corta. */
    void setPhaseDegrees (float gradi) noexcept
    {
        if (! base::finito (gradi))
            return;
        const double meta = base::limita (gradi, 0.0, 360.0) * (base::pi / 180.0);
        const double delta = std::remainder (meta - fase.obiettivo(), 2.0 * base::pi);
        if (std::abs (delta) > 1.0e-9)
            fase.imposta (fase.obiettivo() + delta);
    }

    /** Modulazione dalla Tension: chiusura del passa-basso in ottave (>= 0) e risonanza Q (0,7..5). */
    void setTensionModulation (float chiusuraOttave, float q) noexcept
    {
        if (! base::finito (chiusuraOttave) || ! base::finito (q))
            return;
        const double Q = base::limita (q, 0.7071067811865476, 5.0);
        chiusura.imposta (std::exp2 (-base::limita (chiusuraOttave, 0.0, 3.0)));
        kSvf.imposta (1.0 / Q);
        gSvf.imposta (base::livelloFiltroRumble (Q, base::limita (chiusuraOttave, 0.0, 3.0)));
    }

    void setCavity (bool on, CavityModel m) noexcept
    {
        cavitaAccesa = on;
        modelloRichiesto = m;
        aggiornaCavita();
    }

    /** Acceso: la fase del rumble segue da sola quella della cassa; Phase Align diventa lo scarto voluto. */
    void setSubPhaseLock (bool on) noexcept  { aggancio = on; }

    /** Colpo comandato da una nota MIDI: il ducking parte dal prossimo campione elaborato. */
    void triggerDuck() noexcept              { tenutaNota = campioniNota; }
    /** Acceso: comandano solo i colpi di triggerDuck, l'audio (ingresso o chiave) non fa piu' scattare. */
    void setTriggerOnly (bool on) noexcept   { soloNote = on; }

    //--- informazioni ------------------------------------------------------------
    static constexpr int getLatencySamples() noexcept { return 0; }
    /** Lock-free: correlazione -1..+1 fra bassi diretti (o chiave) e rumble, sotto 110 Hz. */
    float getSubCorrelation() const noexcept { return pubCorrelazione.load (std::memory_order_relaxed); }
    /** Lock-free: guadagno del ducker 0..1. */
    float getDuckGain() const noexcept       { return pubDuck.load (std::memory_order_relaxed); }

    //--- audio ---------------------------------------------------------------------
    /** chiave = sidechain esterno (1 o 2 canali); nullptr = usa l'ingresso principale.
        Chiave presente ma muta = nessun ducking. La chiave comanda soltanto, non si sente mai.
        E' letta prima di scrivere l'uscita: puo' stare anche nello stesso buffer dell'uscita.
        soloRumble: se non e' nullptr riceve una copia del rumble aggiunto (per lo spettro). */
    void process (float* const* canali, int numCanali, int numCampioni,
                  const float* const* chiave = nullptr, int numCanaliChiave = 0, float* soloRumble = nullptr) noexcept
    {
        const juce::ScopedNoDenormals senzaDenormali;
        const int nc = std::min (numCanali, 2);
        if (nc <= 0 || ! base::finito (gDc) || gDc <= 0.0)
            return;
        const bool haChiave = chiave != nullptr && numCanaliChiave > 0 && chiave[0] != nullptr;
        const float* k0 = haChiave ? chiave[0] : nullptr;
        const float* k1 = haChiave && numCanaliChiave > 1 && chiave[1] != nullptr ? chiave[1] : k0;
        chiaveEsterna.imposta (haChiave ? 1.0 : 0.0);

        for (int i = 0; i < numCampioni; ++i)
        {
            const double kEst = haChiave ? 0.5 * (static_cast<double> (base::sanifica (k0[i]))
                                                + static_cast<double> (base::sanifica (k1[i]))) : 0.0;
            const auto l = static_cast<double> (base::sanifica (canali[0][i]));
            const auto r = nc > 1 ? static_cast<double> (base::sanifica (canali[1][i])) : l;
            const double side = 0.5 * (l - r);
            const double sideBasso = nc > 1 ? side - sideMono.alto (side) : 0.0;

            const double m = mix.prossimo();
            double rumble = 0.0;
            if (mix.spento())
            {
                if (! dormiente)
                {
                    azzeraRumble();
                    dormiente = true;
                }
            }
            else
            {
                if (dormiente)
                    risveglia();
                rumble = m * calcolaRumble (0.5 * (l + r), kEst);
            }
            if (tenutaNota > 0)
                --tenutaNota;
            if (soloRumble != nullptr)
                soloRumble[i] = static_cast<float> (rumble);

            canali[0][i] = static_cast<float> (l - sideBasso + rumble);
            if (nc > 1)
                canali[1][i] = static_cast<float> (r + sideBasso + rumble);
        }

        if (! base::finito (controlloStati()))
        {
            sideMono.azzera();
            azzeraRumble();
        }
        const double den = std::sqrt (eDir * eRum);
        pubCorrelazione.store (den > 1.0e-9 ? static_cast<float> (base::limita ((cosB.fine * cA + sinB.fine * cB) / den, -1.0, 1.0)) : 0.0f,
                               std::memory_order_relaxed);
        pubDuck.store (dormiente ? 1.0f : static_cast<float> (1.0 - duck.valore() * envDuck2), std::memory_order_relaxed);
    }

    void process (juce::AudioBuffer<float>& b, const juce::AudioBuffer<float>* chiave = nullptr) noexcept
    {
        const bool ok = chiave != nullptr && chiave->getNumSamples() >= b.getNumSamples() && chiave->getNumChannels() > 0;
        process (b.getArrayOfWritePointers(), b.getNumChannels(), b.getNumSamples(),
                 ok ? chiave->getArrayOfReadPointers() : nullptr, ok ? chiave->getNumChannels() : 0);
    }

    std::size_t getMemoryBytes() const noexcept
    {
        std::size_t n = sizeof (*this);
        for (const auto& c : coda)
            n += c.byte();
        return n;
    }

private:
    static constexpr int passiControllo = 16;
    // Coppia di reti all-pass sfasate di 90 gradi (errore massimo 0,34 gradi fra 25 e 500 Hz).
    static constexpr std::array<double, 3> hilbertA {{ 34.39402286760651, 163.50274254310486, 1304.05347586944 }};
    static constexpr std::array<double, 3> hilbertB {{ 9.630348081786886, 77.82871465963012, 367.0827239761928 }};

    static void imposta (base::Morbido& p, float v, double lo, double hi) noexcept
    {
        if (base::finito (v))
            p.imposta (base::limita (v, lo, hi));
    }

    double calcolaRumble (double mid, double kEst) noexcept
    {
        // --- crossover
        const double fc = cross.prossimo();
        if (! cross.eFermo() || daAggiornare)
            lr4.imposta (fc, fs);
        const double low = lr4.soloBassi (mid);

        // --- rilevatore: ingresso oppure chiave esterna, con dissolvenza di 20 ms fra i due
        const double kb = chiaveEsterna.prossimo();
        const double rif = mid + kb * (kEst - mid);
        const double ril = std::abs (ril2.basso (ril1.basso (rif, gRil), gRil));
        picco = std::max (ril, picco * rPicco);
        veloce += aVeloce * (picco - veloce);
        lento += (picco > lento ? aLento : rLento) * (picco - lento);
        // Rapporto veloce/lento: non dipende dal livello, quindi riparte anche sopra una coda lunga.
        const double daAudio = soloNote ? 0.0 : base::limita (3.0 * (1.0 - 1.5 * lento / (veloce + 1.0e-9)), 0.0, 1.0) * veloce / (veloce + 0.008);
        const double forza = tenutaNota > 0 ? 1.0 : daAudio;
        envDuck += (forza > envDuck ? aDuck * (forza - envDuck) : -rDuck * envDuck);
        envDuck2 += aDuck2 * (envDuck - envDuck2);

        // --- coda dispersiva
        double x = low;
        for (auto& c : coda)
            x = c.passo (x);

        // --- soft-clip asimmetrico + DC blocker
        constexpr double kClip = 1.5, bClip = 0.25;
        x = (base::curva (kClip * x + bClip) - clipT0) * clipInv;
        x = dc.alto (x, gDc);

        // --- passa-basso dinamico: con molta energia apre fino a +35 %, poi si richiude con la coda
        const double liv = std::min (1.0, 1.5 * std::abs (low));
        din += (liv > din ? aDin : rDin) * (liv - din);
        const double fEff = base::limita (cut.prossimo() * chiusura.prossimo() * (1.0 + 0.35 * din), 20.0, 800.0);
        cSvf.imposta (base::gTpt (fEff, fs), kSvf.prossimo());
        svf.passo (x, cSvf);
        x = svf.basso * gSvf.prossimo();

        // --- cavita' (costo zero da spenta)
        const double cv = cavita.prossimo();
        if (cv > 0.0)
        {
            double som = 0.0;
            for (std::size_t j = 0; j < 3; ++j)
            {
                modi[j].passo (x, cModi[j]);
                som += gModi[j] * cModi[j].k * modi[j].banda;
            }
            x += cv * som;
        }
        else if (modelloAttivo != modelloRichiesto)
        {
            modelloAttivo = modelloRichiesto;
            preparaCavita();
            aggiornaCavita();
        }

        // --- ducker
        x *= 1.0 - duck.prossimo() * envDuck2;

        // --- due copie a 90 gradi: miscelandole la fase ruota di un angolo qualsiasi, senza salti
        double a = x, b = x;
        for (std::size_t j = 0; j < 3; ++j)
        {
            a = apA[j].allPass (a, gHa[j]);
            b = apB[j].allPass (b, gHb[j]);
        }

        // --- correlazione sotto 110 Hz (stesso filtro sui tre segnali)
        lpD.passo (rif, c110);
        lpA.passo (a, c110);
        lpB.passo (b, c110);
        cA += aCorr * (lpD.basso * lpA.basso - cA);
        cB += aCorr * (lpD.basso * lpB.basso - cB);
        eDir += aCorr * (lpD.basso * lpD.basso - eDir);
        eRum += aCorr * (lpA.basso * lpA.basso - eRum);

        const double f = fase.prossimo();
        if (contatore == 0)
            ruota (f);
        contatore = (contatore + 1) % passiControllo;
        daAggiornare = false;
        return guadagnoRumble * (cosB.prossimo() * a + sinB.prossimo() * b);
    }

    /** Aggiorna l'angolo. Con l'aggancio acceso l'angolo che massimizza la correlazione e'
        atan2 (cB, cA): misura diretta, senza anello di ritorno, quindi non puo' oscillare. */
    void ruota (double f) noexcept
    {
        const double q = cA * cA + cB * cB, e = eDir * eRum;
        double errore = 0.0;
        if (! aggancio)
            errore = std::remainder (-correzione, 2.0 * base::pi);
        else if (e > 1.0e-14 && q > 0.0004 * e)
            errore = std::remainder (std::atan2 (cB, cA) - correzione, 2.0 * base::pi);
        correzione += base::limita (kAggancio * errore, -maxAggancio, maxAggancio);
        if (! aggancio && std::abs (correzione) < 1.0e-9)
            correzione = 0.0;
        const double ang = f + correzione, c = std::cos (ang), s = std::sin (ang);
        if (daAggiornare)
        {
            cosB.salta (c);
            sinB.salta (s);
        }
        else
        {
            cosB.verso (c, 1.0 / passiControllo);
            sinB.verso (s, 1.0 / passiControllo);
        }
    }

    void risveglia() noexcept
    {
        dormiente = false;
        daAggiornare = true;
        contatore = 0;
        for (auto* p : { &duck, &chiusura, &kSvf, &gSvf, &cross, &cut, &fase, &chiaveEsterna })
            if (! p->eFermo())
                p->salta();
    }

    void azzeraRumble() noexcept
    {
        lr4.azzera();
        for (auto& c : coda)
            c.azzera();
        for (auto* p : { &svf, &lpD, &lpA, &lpB, &modi[0], &modi[1], &modi[2] })
            p->azzera();
        for (auto* p : { &ril1, &ril2, &dc, &apA[0], &apA[1], &apA[2], &apB[0], &apB[1], &apB[2] })
            p->azzera();
        picco = veloce = lento = envDuck = envDuck2 = din = cA = cB = eDir = eRum = correzione = 0.0;
        daAggiornare = true;
    }

    double controlloStati() const noexcept
    {
        return std::abs (svf.s1) + std::abs (svf.s2) + std::abs (dc.s) + std::abs (apA[2].s) + std::abs (apB[2].s) + std::abs (eDir)
             + std::abs (eRum) + std::abs (cA) + std::abs (lento) + std::abs (modi[0].s1) + std::abs (modi[1].s1) + std::abs (modi[2].s1);
    }

    void aggiornaCavita() noexcept
    {
        cavita.imposta (cavitaAccesa && modelloAttivo == modelloRichiesto ? 1.0 : 0.0);
    }

    void preparaCavita() noexcept
    {
        struct Modo { double hz, q, g; };
        // CONCRETE: stanza corta e smorzata. STEEL: risonanze alte e lunghe. BUNKER: profondo e lento.
        constexpr std::array<std::array<Modo, 3>, 3> tabella {{
            {{ { 58.0, 5.0, 0.55 }, { 92.0, 4.0, 0.50 }, { 141.0, 3.5, 0.45 } }},
            {{ { 97.0, 22.0, 1.00 }, { 163.0, 26.0, 1.40 }, { 262.0, 20.0, 1.80 } }},
            {{ { 38.0, 10.0, 1.00 }, { 53.0, 9.0, 0.80 }, { 76.0, 8.0, 0.50 } }} }};
        const auto& t = tabella[static_cast<std::size_t> (modelloAttivo)];
        for (std::size_t j = 0; j < 3; ++j)
        {
            cModi[j].imposta (base::gTpt (t[j].hz, fs), 1.0 / t[j].q);
            gModi[j] = t[j].g;
            modi[j].azzera();
        }
    }

    static constexpr double guadagnoRumble = 1.4;
    static constexpr double tenutaNotaSecondi = 0.060;     // quanto dura il fondo del ducking con una nota
    const double clipT0 = base::curva (0.25), clipInv = 1.0 / (1.5 * base::curvaDerivata (0.25));

    double fs = 44100.0, gDc = 0.0, gRil = 0.0;
    double rPicco = 0.0, aVeloce = 0.0, aLento = 0.0, rLento = 0.0, aDuck = 0.0, rDuck = 0.0, aDuck2 = 0.0, aDin = 0.0, rDin = 0.0, aCorr = 0.0;
    double kAggancio = 0.0, maxAggancio = 0.0;
    double picco = 0.0, veloce = 0.0, lento = 0.0, envDuck = 0.0, envDuck2 = 0.0, din = 0.0;
    double cA = 0.0, cB = 0.0, eDir = 0.0, eRum = 0.0, correzione = 0.0;
    bool dormiente = true, daAggiornare = true, aggancio = false, cavitaAccesa = false;
    bool soloNote = false;
    int contatore = 0, tenutaNota = 0, campioniNota = 1;
    CavityModel modelloAttivo = CavityModel::concrete, modelloRichiesto = CavityModel::concrete;

    base::Morbido mix { 0.0 }, duck { 0.7 }, cross { 180.0 }, cut { 160.0 }, fase { 0.0 }, chiaveEsterna { 0.0 }, cavita { 0.0 };
    base::Morbido chiusura { 1.0 }, kSvf { 1.4142135623730951 }, gSvf { 1.0 };
    base::Rampa cosB, sinB;
    base::MonoMaker sideMono;
    base::CrossoverLR4 lr4;
    std::array<base::AllPassDispersivo, 4> coda;
    base::SvfCoef cSvf, c110;
    base::Svf svf, lpD, lpA, lpB;
    std::array<base::Svf, 3> modi;
    std::array<base::SvfCoef, 3> cModi;
    std::array<double, 3> gModi {}, gHa {}, gHb {};
    base::UnPolo ril1, ril2, dc;
    std::array<base::UnPolo, 3> apA, apB;
    std::atomic<float> pubCorrelazione { 0.0f }, pubDuck { 1.0f };
};
} // namespace hypnosis
