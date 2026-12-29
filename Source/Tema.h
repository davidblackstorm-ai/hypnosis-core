#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Tema.h : colori, caratteri, misure e materiali della finestra.
//
//  Tutto si disegna in "punti di progetto": finestra 1232 x 634, le stesse misure di
//  disegno approvato. Le parti ferme stanno in una sola immagine
//  (Sfondo), ricalcolata solo quando cambia la grandezza; il resto si ridisegna a zone.
//==============================================================================
#include "Parametri.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <vector>

namespace hypnosis
{
namespace tema
{
using Punto = juce::Point<float>;
using Rett = juce::Rectangle<float>;

constexpr float larghezza = 1232.0f, altezza = 634.0f;
constexpr float carattereMinimo = 16.0f;            // pixel veri, alla grandezza predefinita

const juce::Colour bianco     { 0xffeff1f4 };       // etichette principali
const juce::Colour chiaro     { 0xffcdcfd2 };       // valori
const juce::Colour tenue      { 0xffc0c3c7 };       // scale e comandi secondari
const juce::Colour luce       { 0xffe6edf3 };       // archi, lancette, curve
const juce::Colour rosso      { 0xffff4b44 };
const juce::Colour fondoMenu  { 0xff1b1c20 };

//--- caratteri ----------------------------------------------------------------------
struct Caratteri
{
    Caratteri();
    juce::Typeface::Ptr normale, forte;
};
/** Grandezza in punti tipografici. Roboto Condensed a larghezza naturale: le lettere non si schiacciano mai. */
juce::Font carattere (float punti, bool forte = false);

float larghezzaTesto (const juce::Font&, const juce::String&);
/** Accorcia con i puntini se non entra. */
juce::String accorcia (const juce::Font&, const juce::String&, float spazio);
/** Una riga, centrata in altezza sulle maiuscole. */
void scrivi (juce::Graphics&, const juce::String&, Rett area, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::centred);
/** Lettere squadrate dei titoli, disegnate da noi (non sono un font). */
juce::Path titolo (const juce::String&, Rett area, float spessore);
juce::Path simboloVolt (Rett area);

#if HYPNOSIS_PROVE_GRAFICA
struct TestoScritto { juce::String testo; Rett dove; float punti = 0.0f; juce::Colour colore; bool entra = true; };
extern std::vector<TestoScritto>* registroTesti;    // solo per le prove: raccoglie cio' che viene scritto
extern bool nascondiTesti;                          // solo per le prove: la finestra senza lettere
#endif

//--- manopole -----------------------------------------------------------------------
/** Misure di una manopola, dal centro. Gradi: 0 = in alto, corsa da -135 a +135. */
struct Forma
{
    float ghiera, solco, zigrinatura, cappello;     // raggi dei materiali
    float arco, spessoreArco, alone;
    float lancettaDa, lancettaA, lancettaLarga;
    float spiaDa, spiaA, spiaLarga;
    float taccaDa, taccaA, taccaMaggioreA;
};
extern const Forma grande, media, piccola;
constexpr float corsa = 135.0f;
inline float gradi (float v01) { return -corsa + 2.0f * corsa * v01; }

/** Arco luminoso completo (bianco, oppure da bianco a rosso) su fondo trasparente, allineato ai pixel. */
struct Arco
{
    juce::Image immagine;
    juce::Point<int> origine;                       // in pixel veri
    float scala = 0.0f;
    void prepara (const Forma&, Punto centro, float scalaNuova, bool versoRosso);
    void disegna (juce::Graphics&, Punto centro, float raggio, float daGradi, float aGradi, float opacita) const;
};
/** Immagine gia' in pixel veri, messa esattamente sulla griglia dello schermo. "scala" = pixel per punto di progetto. */
void posa (juce::Graphics&, const juce::Image&, juce::Point<int> origine, float scala);

//--- riquadri delle viste ------------------------------------------------------------
const Rett cornAttr   { 42.0f, 352.0f, 330.0f, 190.0f },  grigliaAttr { 48.8f, 359.2f, 316.5f, 176.0f };
const Rett cornSpettro{ 860.0f, 444.0f, 330.0f, 123.0f }, grigliaSp   { 865.6f, 449.9f, 318.0f, 113.1f };

/** Area delle sole curve dello spettro (E020): a sinistra resta la fascia dei decibel, in basso quella delle
    frequenze, in alto la legenda. Le curve non escono mai di qui, quindi nessun segnale copre le scritte. */
const Rett graficoSp  { 895.6f, 468.9f, 288.0f, 77.0f };
/** Scale dello spettro: 20 Hz - 20 kHz logaritmica; 20 dB fra una riga e l'altra. Misure dall'angolo di grigliaSp. */
namespace spettro
{
constexpr float zero = 28.0f, puntiPerDb = 1.05f;               // zero = riga dei 0 dB dall'alto della griglia
constexpr float hzDecade = 96.0f, x100 = 97.1f;                 // punti per decade e posizione dei 100 Hz (20 Hz = 30)
inline float xDi (double hz)  { return x100 + hzDecade * static_cast<float> (std::log10 (hz / 100.0)); }
inline double hzDi (float x)  { return 100.0 * std::pow (10.0, static_cast<double> (x - x100) / static_cast<double> (hzDecade)); }
inline float yDi (double db)  { return zero - puntiPerDb * static_cast<float> (db); }
constexpr float dbFondo = -(96.0f - zero) / puntiPerDb;      // bordo basso di graficoSp
}

//--- sfondo ---------------------------------------------------------------------------
/** Tutto cio' che non si muove. */
class Sfondo
{
public:
    /** Ricalcola solo se serve; vero = ricalcolato adesso. larghi e alti in pixel veri. */
    bool prepara (int larghi, int alti, float scala);
    /** Pixel da LEGGERE: sempre RGB a 3 byte, su ogni sistema. */
    const juce::Image& immagine() const noexcept { return img; }
    /** La stessa immagine da DISEGNARE. Su Mac e' una copia nel formato del sistema (4 byte per pixel). */
    const juce::Image& daDisegnare() const noexcept
    {
       #if JUCE_MAC
        return nativa;
       #else
        return img;
       #endif
    }
    float scala() const noexcept                 { return k; }
private:
    juce::Image img;
   #if JUCE_MAC
    juce::Image nativa;
   #endif
    float k = 0.0f;
};

//--- aspetto di menu, suggerimenti e campi di testo -------------------------------------
class Aspetto : public juce::LookAndFeel_V4
{
public:
    Aspetto();
    float scala = 1.0f;                             // finestra attuale / predefinita

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int, int, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>&, bool, const juce::PopupMenu::Item&, const juce::PopupMenu::Options&) override;
    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&, const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String&, bool, int, int&, int&, const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return juce::roundToInt (6.0f * scala); }
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    void drawCornerResizer (juce::Graphics&, int, int, bool, bool) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
private:
    juce::TextLayout impagina (const juce::String&) const;
    juce::SharedResourcePointer<Caratteri> caratteri;
};
} // namespace tema
} // namespace hypnosis
