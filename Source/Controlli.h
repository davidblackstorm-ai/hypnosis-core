#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Controlli.h : manopole, cursori, levette e pulsanti. Ognuno comanda UN parametro vero.
//==============================================================================
#include "PluginProcessor.h"
#include "Tema.h"

namespace hypnosis
{
/** Cio' che i controlli chiedono alla finestra. */
struct Finestra
{
    virtual ~Finestra() = default;
    virtual HypnosisCoreProcessor& motore() = 0;
    virtual float scala() const = 0;                              // finestra attuale / predefinita
    virtual const tema::Sfondo& sfondo() const = 0;               // gia' pronto quando i pezzi si disegnano
    virtual bool attivo() const = 0;                              // falso = B, si sente l'originale
    virtual void menuParametro (juce::RangedAudioParameter&, juce::Component&, juce::Point<int>) = 0;
    /** Apre un campo di testo sopra "area" (punti di progetto); "fatto" riceve cio' che e' stato confermato. */
    virtual void scriviValore (juce::Component&, tema::Rett area, const juce::String& testo, std::function<void (const juce::String&)> fatto) = 0;
    /** Da chiamare aprendo e chiudendo un menu o un riquadro: vedi Tastiera.h. */
    virtual void prendiTastiera() = 0;
    virtual void rendiTastiera() = 0;
};

/** Pezzo della finestra che si disegna in punti di progetto, sempre alle stesse coordinate dello sfondo. */
class Pezzo : public juce::Component, public juce::SettableTooltipClient
{
public:
    Pezzo (Finestra&, tema::Rett area);
    void posiziona();
    void paint (juce::Graphics&) override;
    void rinfresca (tema::Rett zona);
    tema::Rett getArea() const noexcept { return area; }
protected:
    virtual void disegna (juce::Graphics&, float pixelPerPunto) = 0;
    tema::Punto inProgetto (juce::Point<float> locale) const;
    Finestra& finestra;
    const tema::Rett area;
};

/** Base dei controlli collegati a un parametro: gesti d'automazione, tastiera, menu dell'host, lettori di schermo. */
class Controllo : public Pezzo
{
public:
    Controllo (Finestra&, std::size_t indice, tema::Rett area);

    std::size_t getIndice() const noexcept              { return indice; }
    juce::RangedAudioParameter& getParametro() noexcept { return parametro; }
    float valore01() const                              { return parametro.getValue(); }
    juce::String testoValore() const;
    void imposta01 (float v);                            // gesto completo
    void impostaTesto (const juce::String&);
    void tornaIniziale()                                 { imposta01 (parametro.getDefaultValue()); }

    void mouseDown (const juce::MouseEvent&) override;
    void focusGained (FocusChangeType) override          { repaint(); }
    void focusLost (FocusChangeType) override            { repaint(); }
protected:
    void iniziaGesto();
    void durante01 (float v);
    void finisciGesto();
    /** Disegno del contorno quando si arriva qui con la tastiera. */
    void segnaFuoco (juce::Graphics&, tema::Rett, float raggio);
    /** Il parametro e' cambiato: di norma si ridisegna tutto il controllo. */
    virtual void cambiato()                              { repaint(); }
    const std::size_t indice;
    juce::RangedAudioParameter& parametro;
private:
    juce::ParameterAttachment legame;
    bool gesto = false;
};

/** Comportamento comune a manopole e cursori. */
class Continuo : public Controllo
{
public:
    using Controllo::Controllo;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void apriTesto();
protected:
    virtual tema::Rett zonaTesto() const = 0;            // dove si legge e si scrive il valore
    virtual float spostamento (juce::Point<float> d) const = 0;      // trascinamento in punti -> 0..1
private:
    bool trascina = false;
    juce::Point<float> ultimo;
};

class Manopola : public Continuo
{
public:
    Manopola (Finestra&, std::size_t indice, tema::Punto centro, const tema::Forma&, float yValore, float puntiValore, bool conArco);
    bool hitTest (int, int) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    /** Solo Ducking: quanto il rumble e' abbassato adesso, 0..1. */
    void setRiduzione (float);
protected:
    void disegna (juce::Graphics&, float) override;
    tema::Rett zonaTesto() const override                { return testo; }
    float spostamento (juce::Point<float> d) const override { return -d.y / 220.0f; }
    void cambiato() override;
private:
    const tema::Punto centro;
    const tema::Forma& forma;
    const tema::Rett testo;
    const float punti;
    const bool conArco, eGrande;
    bool sopraTesto = false;
    void rinfrescaArco (float daGradi, float aGradi, float largo);
    float riduzione = 0.0f, gradiVisti = 0.0f;
    juce::String testoVisto;
    tema::Arco arco;
    juce::Image telaLancetta;
};

class Cursore : public Continuo
{
public:
    Cursore (Finestra&, std::size_t indice, tema::Rett binario, float yNome, const char* nome);
    void mouseEnter (const juce::MouseEvent&) override   { sopra = true;  repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { sopra = false; repaint(); }
protected:
    void disegna (juce::Graphics&, float) override;
    tema::Rett zonaTesto() const override                { return { binario.getX() - 8.0f, yNome - 10.0f, binario.getWidth() + 16.0f, 20.0f }; }
    float spostamento (juce::Point<float> d) const override { return d.x / (binario.getWidth() - 16.0f) - d.y / 220.0f; }
private:
    const tema::Rett binario;
    const float yNome;
    const juce::String nome;
    bool sopra = false;
};

/** Interruttore; lo stile cambia solo il disegno. */
class Tasto : public Controllo
{
public:
    enum class Stile { levetta, pulsante, lucchetto, sincronia, ab };
    Tasto (Finestra&, std::size_t indice, tema::Rett area, Stile, const char* scritta = "");
    bool acceso() const                                  { return valore01() > 0.5f; }
    void cambia()                                        { imposta01 (acceso() ? 0.0f : 1.0f); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override   { sopra = true;  repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { sopra = false; repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
protected:
    void disegna (juce::Graphics&, float) override;
private:
    const Stile stile;
    const juce::String scritta;
    bool sopra = false;
};

/** CONCRETE / STEEL / BUNKER: tre parole, una scelta. Ogni parola e' un pulsante. */
class VoceScelta : public Controllo
{
public:
    VoceScelta (Finestra&, std::size_t indice, int quale, tema::Rett area, const char* scritta);
    bool scelta() const                                  { return juce::roundToInt (parametro.convertFrom0to1 (valore01())) == quale; }
    void scegli()                                        { imposta01 (parametro.convertTo0to1 (static_cast<float> (quale))); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override   { sopra = true;  repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { sopra = false; repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
protected:
    void disegna (juce::Graphics&, float) override;
private:
    const int quale;
    const juce::String scritta;
    bool sopra = false;
};

/** Sorgente della chiave: spia di segnale e menu AUTO / INTERNAL / EXTERNAL. */
class SceltaChiave : public Controllo
{
public:
    SceltaChiave (Finestra&, tema::Rett area);
    int scelta() const                                   { return juce::roundToInt (parametro.convertFrom0to1 (valore01())); }
    void scegli (int i)                                  { imposta01 (parametro.convertTo0to1 (static_cast<float> (i))); }
    juce::PopupMenu creaMenu() const;                     // voci 1..3
    void apriMenu();
    void setSegnale (bool presente);
    bool getSegnale() const noexcept                     { return segnale; }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override   { sopra = true;  repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { sopra = false; repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
protected:
    void disegna (juce::Graphics&, float) override;
private:
    bool segnale = false, sopra = false;
};
} // namespace hypnosis
