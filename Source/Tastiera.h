#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Tastiera.h : prestito della tastiera. Un menu di JUCE non chiede mai il fuoco: dentro una DAW i tasti restano alla DAW (E034).
//  Il plugin lo prende solo finche' serve (menu, riquadro, campo) e poi lo rende alla finestra che l'aveva.
//==============================================================================
#include "Tema.h"

namespace hypnosis
{
/** Pezzo invisibile, figlio della finestra, che tiene il fuoco mentre e' aperto un menu. */
class Tastiera : public juce::Component
{
public:
    explicit Tastiera (juce::Component& finestra);
    ~Tastiera() override;

    /** Non fa niente se il fuoco e' gia' dentro la finestra: chi lavora con la tastiera nel plugin ci resta. */
    void prendi();
    /** Rende il fuoco, ma solo se l'abbiamo preso noi e nessuno se l'e' ripreso nel frattempo. */
    void rendi();
    /** L'utente si e' spostato con Tab su un controllo: la tastiera resta al plugin. */
    void tieni();

private:
    void dimentica();

    juce::Component& ed;
    void* precedente = nullptr;                      // finestra nativa che aveva il fuoco
    bool prestata = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Tastiera)
};
} // namespace hypnosis
