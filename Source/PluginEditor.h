#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PluginEditor.h : la finestra. Mette insieme sfondo, controlli e viste, e decide quando ridisegnare.
//==============================================================================
#include "MenuPreset.h"
#include "Ritmo.h"
#include "Tastiera.h"
#include "Viste.h"

namespace hypnosis
{
/** Campo per scrivere un valore. Esc si gestisce qui: JUCE toglierebbe prima il fuoco, e il fuoco perso conferma. */
struct CampoValore : juce::TextEditor
{
    CampoValore() : juce::TextEditor ("valore") {}
    bool keyPressed (const juce::KeyPress& t) override
    {
        if (! t.isKeyCode (juce::KeyPress::escapeKey))
            return juce::TextEditor::keyPressed (t);
        annulla();
        return true;
    }
    std::function<void()> annulla;
};

class HypnosisCoreEditor : public juce::AudioProcessorEditor, public Finestra
{
public:
    explicit HypnosisCoreEditor (HypnosisCoreProcessor&);
    ~HypnosisCoreEditor() override;

    static constexpr int larghezzaBase = 1232, altezzaBase = 634;
    static constexpr float scalaMinima = 0.75f, scalaMassima = 2.0f;
    static constexpr float scalaRidotta = 0.5f;       // sotto il 75 % solo se lo schermo e' troppo piccolo per contenerlo

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    /** Un quadro d'animazione. Lo chiama lo schermo; "adesso" in secondi. */
    void fotogramma (double adesso);
    int getQuadriAlSecondo() const noexcept { return ritmo.getQuadri(); }
   #if HYPNOSIS_PROVE_GRAFICA
    std::vector<double>* registroCosti = nullptr;      // solo per le prove: i costi consegnati al ritmo
   #endif

    //--- Finestra
    HypnosisCoreProcessor& motore() override        { return processore; }
    float scala() const override                    { return static_cast<float> (getWidth()) / static_cast<float> (larghezzaBase); }
    const tema::Sfondo& sfondo() const override     { return fondo; }
    bool attivo() const override                    { return processore.isActive(); }
    void menuParametro (juce::RangedAudioParameter&, juce::Component&, juce::Point<int>) override;
    void scriviValore (juce::Component&, tema::Rett, const juce::String&, std::function<void (const juce::String&)>) override;

    void prendiTastiera() override                  { tastiera.prendi(); }
    void rendiTastiera() override                   { tastiera.rendi(); }

    juce::String getScrittaBpm() const              { return bpmNumero + (conSync ? " BPM  DAW SYNC" : " BPM  NO SYNC"); }

private:
    void chiudiCampo (bool conferma);

    HypnosisCoreProcessor& processore;
    tema::Aspetto aspetto;                           // prima dei componenti: si distrugge dopo di loro
    tema::Sfondo fondo;

    /** Campo del tempo: numero e stato, letti dall'host. */
    struct Tempo : Pezzo
    {
        Tempo (HypnosisCoreEditor&);
        void disegna (juce::Graphics&, float) override;
        HypnosisCoreEditor& ed;
    } tempo;
    juce::String bpmNumero { "120.00" };
    double bpmVisto = 120.0;
    bool conSync = false, attivoPrima = true;

    BarraPreset barra;
    std::vector<std::unique_ptr<Controllo>> controlli;
    Manopola* ducking = nullptr;
    SceltaChiave* chiave = nullptr;
    std::vector<VoceScelta*> cavita;
    float cavitaPrima = -1.0f;
    VistaAttrattore attrattore;
    VistaSpettro spettro;
    Livelli livelli;
    Correlazione correlazione;
    juce::TooltipWindow suggerimenti;

    Tastiera tastiera { *this };
    std::unique_ptr<CampoValore> campo;
    std::function<void (const juce::String&)> campoFatto;
    tema::Rett campoArea;

    juce::VBlankAttachment schermo;
    juce::ComponentPeer* peerVisto = nullptr;
    double ultimoQuadro = 0.0, senzaDati = 1.0;
    juce::int64 inizioPaint = 0;
    double costoPaint = 0.0;
    bool ricostruito = false;                        // dall'ultimo quadro lo sfondo e' stato rifatto (apertura, grandezza o schermo nuovi)
    Ritmo ritmo;
    float riduzione = 0.0f;
    bool pronta = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HypnosisCoreEditor)
};
} // namespace hypnosis
