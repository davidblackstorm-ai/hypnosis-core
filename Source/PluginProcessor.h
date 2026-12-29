#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PluginProcessor.h : catena audio, tempo dell'host, chiave, MIDI, A/B e dati per la grafica.
//
//  ingresso -> HypnoticEngine -> RumbleShaper (chiave) -> TensionMacro -> Output -> A/B -> uscita
//
//  A/B: A = plugin attivo, B = suono originale. E' il parametro "bypass" dell'host, uno solo.
//==============================================================================
#include "HypnoticEngine.h"
#include "Parametri.h"
#include "PresetManager.h"
#include "RumbleShaper.h"
#include "TensionMacro.h"

namespace hypnosis
{
class HypnosisCoreProcessor : public juce::AudioProcessor
{
public:
    /** cartellaPreset: solo per le prove; di norma si usa la cartella standard del sistema. */
    explicit HypnosisCoreProcessor (const juce::File& cartellaPreset = PresetManager::cartellaStandard());

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets;

    //--- dati per la grafica: senza lucchetti, leggibili da qualsiasi thread -----------------
    enum class SorgenteChiave { interna, esterna, midi };

    /** BPM in uso: quello del progetto, oppure 120 (o l'ultimo ricevuto) se l'host non lo da'. */
    double getHostBpm() const noexcept             { return pubBpm.load (std::memory_order_relaxed); }
    /** Falso = nessun tempo dall'host (per esempio programma a se' stante): mostrare "NO SYNC". */
    bool isTempoFromHost() const noexcept          { return pubSync.load (std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept            { return pubPlay.load (std::memory_order_relaxed); }
    /** Falso = si sente l'originale (B). */
    bool isActive() const noexcept                 { return parametri[par::bypass]->load (std::memory_order_relaxed) < 0.5f; }

    void getAttractorState (float& x, float& z) const noexcept { hypnotic.getAttractorState (x, z); }
    float getSubCorrelation() const noexcept       { return rumble.getSubCorrelation(); }
    /** 1 = nessuna riduzione, 0 = rumble chiuso. */
    float getDuckGain() const noexcept             { return rumble.getDuckGain(); }
    SorgenteChiave getKeySource() const noexcept   { return static_cast<SorgenteChiave> (pubSorgente.load (std::memory_order_relaxed)); }

    /** La grafica chiama true quando si apre e false quando si chiude: da chiusa, livelli e spettro non costano niente. */
    void setVisualsActive (bool attive) noexcept;

    // Valori lineari (1 = 0 dBFS) con discesa gia' morbida. Canale 0 o 1; in mono sono uguali. Solo con grafica attiva.
    float getInputPeak (int canale) const noexcept   { return pubLivelli[0][indiceCanale (canale)].load (std::memory_order_relaxed); }
    float getInputRms (int canale) const noexcept    { return pubLivelli[1][indiceCanale (canale)].load (std::memory_order_relaxed); }
    float getOutputPeak (int canale) const noexcept  { return pubLivelli[2][indiceCanale (canale)].load (std::memory_order_relaxed); }
    float getOutputRms (int canale) const noexcept   { return pubLivelli[3][indiceCanale (canale)].load (std::memory_order_relaxed); }
    /** Vero se sul bus Sidechain sta passando suono. Solo con grafica attiva. */
    bool isKeySignalPresent() const noexcept         { return pubChiave.load (std::memory_order_relaxed); }

    /** Campioni per lo spettro, somma mono: uscita e solo rumble, allineati. Un solo lettore (il thread grafico).
        Restituisce quanti campioni ha scritto; se la grafica resta indietro i nuovi vengono scartati. */
    int readSpectrumTap (float* uscita, float* soloRumble, int massimo) noexcept;

    struct PuntoAttrattore { float x = 0.0f, y = 0.0f, z = 0.0f; };
    /** Percorso vero dell'attrattore, un punto ogni 256 campioni al massimo. Solo con grafica attiva, un solo lettore. */
    int readAttractorPath (PuntoAttrattore* punti, int massimo) noexcept;

    /** Larghezza della finestra in punti, ricordata nel progetto. 0 = mai aperta. */
    std::atomic<int> larghezzaFinestra { 0 };

    //--- juce::AudioProcessor ---------------------------------------------------------------
    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorParameter* getBypassParameter() const override { return parametroBypass; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                        { return true; }
    const juce::String getName() const override            { return "HYPNOSIS CORE"; }
    bool acceptsMidi() const override                      { return true; }
    bool producesMidi() const override                     { return false; }
    bool isMidiEffect() const override                     { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override                          { return 1; }      // i preset li gestisce PresetManager
    int getCurrentProgram() override                       { return 0; }
    void setCurrentProgram (int) override                  {}
    const juce::String getProgramName (int) override       { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    std::size_t getMemoryBytes() const noexcept;

    static constexpr float sogliaChiave = 0.001f;           // -60 dBFS

private:
    static constexpr int pezzo = 512;                       // i blocchi dell'host si lavorano a fette
    static constexpr int lunghezzaTap = 32768;
    static constexpr int passoPercorso = 256, lunghezzaPercorso = 1024;
    static constexpr double dissolvenzaAB = 0.020, attesaA = 0.010;     // secondi

    static std::size_t indiceCanale (int c) noexcept        { return c > 0 ? 1 : 0; }
    float valore (std::size_t i) const noexcept             { return parametri[i]->load (std::memory_order_relaxed); }

    struct Chiave { std::array<const float*, 2> canali {}; int quanti = 0; };

    void elabora (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool forzaOriginale) noexcept;
    void leggiTrasporto() noexcept;
    void applicaParametri() noexcept;
    void azzeraModuli() noexcept;
    void sganciaChiave() noexcept                           { agganciata = notaSentita = false; }
    void rumbleFinoA (float* const* c, int nc, int da, int a, const Chiave& k, int posizione, float* tap) noexcept;
    void misura (const float* const* c, int nc, int n, std::size_t gruppo) noexcept;
    void azzeraLivelli() noexcept;
    void hypnoticConPercorso (float* const* c, int nc, int n) noexcept;
    void spingiTap (const float* const* c, int nc, int n, const float* soloRumble) noexcept;

    std::array<std::atomic<float>*, par::quanti> parametri {};
    juce::AudioProcessorParameter* parametroBypass = nullptr;

    HypnoticEngine hypnotic;
    RumbleShaper rumble;
    TensionMacro tension;
    base::Morbido guadagno { 1.0 };

    double fs = 44100.0, bpm = 120.0;
    bool pronto = false, inMovimento = false;
    // A/B: fase 0 = originale, 1 = plugin. "fermi" = moduli azzerati e non eseguiti.
    // Una dissolvenza iniziata arriva sempre in fondo: invertirla a meta' farebbe uno spigolo udibile.
    double fase = 1.0, passoFase = 1.0;
    int attesa = 0;
    bool fermi = false, sale = true;
    // chiave
    bool agganciata = false, notaSentita = false;

    std::array<std::array<float, pezzo>, 2> originale {};
    std::array<float, pezzo> silenzio {}, copiaRumble {};
    struct Livello { double picco = 0.0, quadrato = 0.0; };
    std::array<std::array<Livello, 2>, 2> livelli {};
    bool visualiPrima = false;

    std::atomic<double> pubBpm { 120.0 };
    std::atomic<bool> pubSync { false }, pubPlay { false }, pubChiave { false };
    std::atomic<int> pubSorgente { 0 }, visuali { 0 };
    std::array<std::array<std::atomic<float>, 2>, 4> pubLivelli {};

    juce::AbstractFifo fifo { lunghezzaTap };
    std::vector<float> tapUscita, tapRumble;
    juce::AbstractFifo fifoPercorso { lunghezzaPercorso };
    std::array<PuntoAttrattore, lunghezzaPercorso> percorso {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HypnosisCoreProcessor)
};
} // namespace hypnosis
