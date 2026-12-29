#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  MenuPreset.h : campo dei preset nella barra, menu completo e riquadri di domanda.
//  Tutto resta DENTRO la finestra del plugin (tranne la scelta dei file, che e' del sistema).
//==============================================================================
#include "Controlli.h"

namespace hypnosis
{
/** Domanda o messaggio sopra la finestra, con o senza campo di testo. Invio = si, Esc = no. */
class Riquadro : public Pezzo
{
public:
    struct Contenuto
    {
        juce::String titolo, messaggio, testo, si { "OK" }, no { "Cancel" };
        bool conTesto = false, soloAvviso = false;
    };
    Riquadro (Finestra&, juce::LookAndFeel&, Contenuto, std::function<void (bool, const juce::String&)> fatto);
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void chiudi (bool si);
    const Contenuto& getContenuto() const noexcept { return contenuto; }
    juce::TextEditor* getCampo()                   { return contenuto.conTesto ? &campo : nullptr; }
protected:
    void disegna (juce::Graphics&, float) override;
private:
    struct Bottone : Pezzo
    {
        Bottone (Riquadro&, Finestra&, tema::Rett, bool si);
        void disegna (juce::Graphics&, float) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { sopra = true;  repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { sopra = false; repaint(); }
        void focusGained (FocusChangeType) override        { repaint(); }
        void focusLost (FocusChangeType) override          { repaint(); }
        bool keyPressed (const juce::KeyPress&) override;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        void paint (juce::Graphics&) override;
        Riquadro& padre;
        const bool si;
        bool sopra = false;
    };
    const Contenuto contenuto;
    std::function<void (bool, const juce::String&)> fatto;
    juce::TextEditor campo;
    Bottone bSi, bNo;
    tema::Rett pannello;
};

/** Frecce, nome e menu dei preset. */
class BarraPreset : public Pezzo, private juce::AsyncUpdater
{
public:
    BarraPreset (Finestra&, juce::LookAndFeel&);
    ~BarraPreset() override;

    enum Voce { salva = 1, salvaCome, rinomina, elimina, importa, esporta, primoPreset = 100 };
    juce::PopupMenu creaMenu();
    void apriMenu();
    void esegui (int voce);                          // cio' che succede scegliendo una voce
    void passo (int verso);
    /** Chiamata a ogni quadro: aggiorna nome e segno di modifica solo se cambiano. */
    void controlla();
    juce::String getScritta() const                  { return nome + (modificato ? " *" : ""); }

    Riquadro* getRiquadro() noexcept                 { return riquadro.get(); }
    void posizionaRiquadro();
    /** Usate dalla scelta dei file e dalle prove. */
    void importaFile (const juce::File&);
    void esportaFile (const juce::File&);

    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override      { repaint(); }
    void focusLost (FocusChangeType) override        { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
protected:
    void disegna (juce::Graphics&, float) override;
private:
    void handleAsyncUpdate() override;
    void seguiVoceAccesa();                          // menu piu' alto dello spazio: la voce scelta con la tastiera resta in vista
    int zona (juce::Point<float>) const;             // -1 freccia sinistra, 0 nome, 1 freccia destra
    void mostra (const PresetManager::Risultato&);
    void chiedi (Riquadro::Contenuto, std::function<void (bool, const juce::String&)>);
    void salvaConNome (const juce::String&, bool sovrascrivi);

    PresetManager& presets;
    juce::LookAndFeel& aspetto;
    std::unique_ptr<Riquadro> riquadro;
    std::unique_ptr<juce::FileChooser> scelta;
    juce::String nome;
    std::uint32_t revisione = 0;
    bool modificato = false, menuAperto = false;
    juce::Component::SafePointer<juce::Component> voceVista;
    int sopra = 9;
};
} // namespace hypnosis
