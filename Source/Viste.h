#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Viste.h : attrattore, spettro, livelli e correlazione. Solo dati veri del motore.
//
//  Le due viste grandi calcolano da sole i propri pixel (niente tracciati e niente memoria nuova a
//  ogni quadro): costano poco anche senza scheda grafica.
//==============================================================================
#include "Controlli.h"

#include <cstdint>
#include <juce_dsp/juce_dsp.h>

namespace hypnosis
{
//==============================================================================
/** Luce depositata lungo una curva: un velo fine piu' un alone largo a bassa risoluzione. */
class Tela
{
public:
    void prepara (int w, int h, float pixelPerPunto);
    void pulisci();
    /** Tratto da b a c di una curva morbida (Catmull-Rom) che passa per a, b, c, d. Punti di progetto. */
    float tratto (tema::Punto a, tema::Punto b, tema::Punto c, tema::Punto d, float forza);
    int w = 0, h = 0, wa = 0, ha = 0;
    float s = 1.0f;
    static constexpr float cella = 3.0f;             // punti di progetto per cella dell'alone
    std::vector<float> fine, alone;
private:
    void goccia (float x, float y, float quanta);
};

/** Traiettoria di Lorenz del motore (x, y, z veri, vista di tre quarti) con scia che sfuma. */
class VistaAttrattore : public Pezzo
{
public:
    explicit VistaAttrattore (Finestra&);
    /** Chiamata a ogni quadro. datiVivi = l'audio sta scorrendo. */
    void avanza (float secondi, bool datiVivi);
    static tema::Punto proietta (HypnosisCoreProcessor::PuntoAttrattore);  // valori normalizzati -> punti di progetto

    int getPuntiRicevuti() const noexcept            { return ricevuti; }
    HypnosisCoreProcessor::PuntoAttrattore getTesta() const noexcept { return testa; }
    float getVita() const noexcept                   { return vita; }
protected:
    void disegna (juce::Graphics&, float) override;
private:
    void aggiungi (HypnosisCoreProcessor::PuntoAttrattore);
    void ricostruisci (int w, int h, float s);
    void sommaFantasma();
    void preparaFantasma();

    static constexpr int storiaMassima = 4096;
    std::vector<HypnosisCoreProcessor::PuntoAttrattore> storia, coda;     // storia = anello
    int inizioStoria = 0, quantiStoria = 0;
    HypnosisCoreProcessor::PuntoAttrattore testa;
    int ricevuti = 0;
    Tela scia, fantasma;                             // fantasma = forma intera dell'attrattore, tenue e ferma
    float guadagno = 1.0f, vita = 0.0f;
    bool fantasmaCaos = false;
    juce::Image uscita;
    juce::Point<int> origine;
    std::vector<float> forma, alone, riga;           // fantasma gia' unito al suo alone; righe di lavoro
    struct Velo { std::uint32_t resto, estremi, mezzo; };      // quanto resta del fondo, quanto si aggiunge ai canali
    std::vector<Velo> tabella;
};

//==============================================================================
/** Trasformata veloce complessa, lunghezza potenza di due (E027). Stesso risultato di juce::dsp::FFT, che senza librerie
    esterne pesava da sola piu' di ogni altra voce: la prova della grafica confronta le due. */
class Trasformata
{
public:
    void prepara (int quanti);
    float* reale() noexcept                          { return re.data(); }
    float* immaginaria() noexcept                    { return im.data(); }
    void esegui();
private:
    struct Giro { std::array<float, 3> c, s; };
    int n = 0;
    std::vector<float> re, im, re2, im2;
    std::vector<Giro> giri;
};

/** Spettro calibrato: un seno a 0 dBFS vale 0 dB. Finestra di Hann, circa 3 Hz di risoluzione. */
class Analisi
{
public:
    void prepara (double sampleRate);
    void aggiungi (const float* uscita, const float* rumble, int n);
    /** Rifa' i conti se sono arrivati abbastanza campioni. Vero se ci sono valori nuovi. */
    bool calcola (bool subito = false);
    /** Livello in dB fra le frequenze f0 e f1. quale: 0 = uscita, 1 = solo rumble. */
    float livello (int quale, double f0, double f1) const;
    double getSampleRate() const noexcept            { return fs; }
    int getLunghezza() const noexcept                { return n; }
    static constexpr float fondo = -120.0f;
private:
    double fs = 0.0;
    int n = 0, scrittura = 0, nuovi = 0;
    struct Cima { float potenza = 0.0f; double dove = 0.0; bool vera = false; };
    struct Riga { float db = fondo, cimaDb = fondo; Cima cima; };
    static float inDb (float potenza);
    Cima cima (int quale, int k) const;
    Trasformata fft;
    std::array<std::vector<Riga>, 2> bassi;
    std::array<std::vector<float>, 2> anello, potenza;
    std::vector<float> finestra;
};

class VistaSpettro : public Pezzo
{
public:
    explicit VistaSpettro (Finestra&);
    void avanza (float secondi, bool datiVivi);
    /** Per le prove e i suggerimenti: valore mostrato alla frequenza data. */
    float getMostrato (int quale, double hz) const;
    /** Risposta del filtro del rumble (crossover + passa-basso con la chiusura della Tension), in dB. */
    static float filtroDb (double hz, double crossover, double cutoff, float tension);
    int leggiDati();                                 // campioni arrivati dal motore
protected:
    void disegna (juce::Graphics&, float) override;
private:
    static constexpr int colonne = 636;              // due per punto di progetto
    void aggiornaFiltro();
    /** Conti pronti per una regolazione: restano pochi passaggi per ogni frequenza. */
    struct CurvaFiltro
    {
        CurvaFiltro (double crossover, double cutoff, float tension);
        float inDb (double hz) const;
        double ix = 0.0, ic = 0.0, iq = 0.0, g2 = 0.0;
    };
    std::vector<double> hzBordo, hzColonna;
    Analisi analisi;
    std::array<std::vector<float>, 2> bersaglio, mostrato;
    std::vector<float> filtro, letti[2];
    std::array<float, 3> ultimiFiltro { -1.0f, -1.0f, -1.0f };
    float daUltimoCalcolo = 0.0f;
    juce::Image uscita;
};

//==============================================================================
/** Livello d'uscita: sopra il picco a tacche, sotto l'RMS. */
class Livelli : public Pezzo
{
public:
    explicit Livelli (Finestra&);
    void avanza (float secondi, bool datiVivi);
    float getPiccoDb() const noexcept                { return piccoDb; }
    float getRmsDb() const noexcept                  { return rmsDb; }
    static float posizione (float db)                { return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 60.0f); }   // -54 .. +6 dB
    juce::String getTooltip() override;
protected:
    void disegna (juce::Graphics&, float) override;
private:
    float piccoDb = -100.0f, rmsDb = -100.0f, tenuta = 0.0f;
    int tacchePrima = 0, larghezzaPrima = 0;
    bool rossoPrima = false;
};

/** Correlazione fra cassa e rumble sotto 110 Hz: -1 = si annullano, +1 = si sommano. */
class Correlazione : public Pezzo
{
public:
    explicit Correlazione (Finestra&);
    void avanza (float secondi, bool datiVivi);
    float getValore() const noexcept                 { return valore; }
    static float xDi (float v)                       { return 674.3f + 107.4f * v; }
protected:
    void disegna (juce::Graphics&, float) override;
private:
    float valore = 0.0f, disegnato = 0.0f;
};
} // namespace hypnosis
