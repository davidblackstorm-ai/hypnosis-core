#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Parametri.h : unico posto con ID, nomi, limiti e valori iniziali dei parametri.
//
//  Gli ID e il loro significato NON si cambiano piu' dopo la prima versione pubblica:
//  progetti e automazioni salvati dagli utenti dipendono da questi.
//==============================================================================
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstddef>

namespace hypnosis
{
namespace par
{
enum class Tipo { percento, percentoFine, hertz, gradi, decibel, interruttore, scelta };

/** Posizione nella tabella "voci". */
enum Indice : std::size_t
{
    hypnosis, hypnosisRate, pitchMod, phaseMod, chaosMode, hypnosisSync,
    rumbleMix, rumbleCrossover, rumbleCutoff, rumblePhase, subPhaseLock, rumbleDuck, cavityOn, cavityModel,
    tension, outputGain,
    oversample4x, midiTrigger, scSource, bypass,
    quanti
};

struct Voce
{
    const char* id;
    const char* nome;
    Tipo tipo;
    float minimo, massimo, iniziale;
    float centro;        // valore a meta' corsa della manopola
    bool nelPreset;      // falso = scelta del progetto (collegamenti, qualita', A/B): un preset non la tocca
};

constexpr std::array<Voce, quanti> voci {{
    { "hypnosis",        "Hypnosis",         Tipo::percento,       0.0f,   1.0f,   0.35f, 0.5f,   true },
    { "hypnosisRate",    "Rate",             Tipo::hertz,          0.1f,   5.0f,   0.5f,  0.7f,   true },
    { "pitchMod",        "Pitch Mod",        Tipo::percento,       0.0f,   1.0f,   1.0f,  0.5f,   true },
    { "phaseMod",        "Phase Mod",        Tipo::percento,       0.0f,   1.0f,   1.0f,  0.5f,   true },
    { "chaosMode",       "Chaos Mode",       Tipo::interruttore,   0.0f,   1.0f,   0.0f,  0.5f,   true },
    { "hypnosisSync",    "Tempo Sync",       Tipo::interruttore,   0.0f,   1.0f,   1.0f,  0.5f,   true },
    { "rumbleMix",       "Rumble Mix",       Tipo::percento,       0.0f,   1.0f,   0.35f, 0.5f,   true },
    { "rumbleCrossover", "Rumble Crossover", Tipo::hertz,          120.0f, 300.0f, 180.0f, 190.0f, true },
    { "rumbleCutoff",    "Rumble Cutoff",    Tipo::hertz,          60.0f,  400.0f, 130.0f, 155.0f, true },
    { "rumblePhase",     "Phase Align",      Tipo::gradi,          0.0f,   360.0f, 0.0f,  180.0f, true },
    { "subPhaseLock",    "Sub Phase Lock",   Tipo::interruttore,   0.0f,   1.0f,   1.0f,  0.5f,   true },
    { "rumbleDuck",      "Ducking",          Tipo::percento,       0.0f,   1.0f,   0.8f,  0.5f,   true },
    { "cavityOn",        "Cavity",           Tipo::interruttore,   0.0f,   1.0f,   0.0f,  0.5f,   true },
    { "cavityModel",     "Cavity Model",     Tipo::scelta,         0.0f,   2.0f,   0.0f,  1.0f,   true },
    { "tension",         "Tension",          Tipo::percentoFine,   0.0f,   1.0f,   0.15f, 0.5f,   true },
    { "outputGain",      "Output",           Tipo::decibel,        -24.0f, 12.0f,  0.0f,  -6.0f,  true },
    { "oversample4x",    "Oversample 4x",    Tipo::interruttore,   0.0f,   1.0f,   0.0f,  0.5f,   false },
    { "midiTrigger",     "MIDI Trigger",     Tipo::interruttore,   0.0f,   1.0f,   0.0f,  0.5f,   false },
    { "scSource",        "Sidechain Source", Tipo::scelta,         0.0f,   2.0f,   0.0f,  1.0f,   false },
    { "bypass",          "Bypass",           Tipo::interruttore,   0.0f,   1.0f,   0.0f,  0.5f,   false }
}};

enum class Sorgente { automatica = 0, interna = 1, esterna = 2 };   // valori di scSource

inline juce::StringArray scelteDi (std::size_t i)
{
    return i == cavityModel ? juce::StringArray { "CONCRETE", "STEEL", "BUNKER" }
                            : juce::StringArray { "AUTO", "INTERNAL", "EXTERNAL" };
}

/** Testo completo di unita': l'etichetta dell'host resta vuota, cosi' l'unita' compare una volta sola. */
inline juce::String testo (Tipo tipo, float v)
{
    const auto numero = [] (float x, int decimali)
    {
        const juce::String t (x, decimali);
        return t.getDoubleValue() < 0.0 || ! t.startsWithChar ('-') ? t : t.substring (1);     // mai "-0.0"
    };
    switch (tipo)
    {
        case Tipo::percento:     return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        case Tipo::percentoFine: return numero (v * 100.0f, 1) + " %";
        case Tipo::hertz:        return (v < 10.0f ? numero (v, 2) : juce::String (juce::roundToInt (v))) + " Hz";
        case Tipo::gradi:        return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0");
        case Tipo::decibel:      return (v >= 0.05f ? "+" : "") + numero (v, 1) + " dB";
        case Tipo::interruttore:
        case Tipo::scelta:       break;
    }
    return juce::String (v);
}

/** Valore scritto a mano: accetta virgola o punto, con o senza unita'. Senza numeri vale "riserva". */
inline float daTesto (Tipo tipo, const juce::String& scritto, float riserva)
{
    const juce::String t = scritto.replaceCharacter (',', '.').retainCharacters ("0123456789.+-");
    if (! t.containsAnyOf ("0123456789"))
        return riserva;
    const auto v = static_cast<float> (juce::jlimit (-1.0e6, 1.0e6, t.getDoubleValue()));
    return tipo == Tipo::percento || tipo == Tipo::percentoFine ? v * 0.01f : v;
}

/** Interruttori e scelte che dichiarano sempre il valore vero: se l'host manda 0,73 a un interruttore,
    JUCE lo ricorderebbe tale e quale e dopo un salvataggio risulterebbe diverso (0,73 contro 1). */
struct ParametroInterruttore : juce::AudioParameterBool
{
    using juce::AudioParameterBool::AudioParameterBool;
private:
    float getValue() const override { return get() ? 1.0f : 0.0f; }
};
struct ParametroScelta : juce::AudioParameterChoice
{
    using juce::AudioParameterChoice::AudioParameterChoice;
private:
    float getValue() const override { return convertTo0to1 (static_cast<float> (getIndex())); }
};

inline juce::AudioProcessorValueTreeState::ParameterLayout creaLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (std::size_t i = 0; i < voci.size(); ++i)
    {
        const Voce& v = voci[i];
        const juce::ParameterID id { v.id, 1 };
        if (v.tipo == Tipo::interruttore)
        {
            layout.add (std::make_unique<ParametroInterruttore> (id, v.nome, v.iniziale > 0.5f));
        }
        else if (v.tipo == Tipo::scelta)
        {
            layout.add (std::make_unique<ParametroScelta> (id, v.nome, scelteDi (i), juce::roundToInt (v.iniziale)));
        }
        else
        {
            juce::NormalisableRange<float> campo (v.minimo, v.massimo);
            campo.setSkewForCentre (v.centro);
            const Tipo tipo = v.tipo;
            const float minimo = v.minimo, massimo = v.massimo, iniziale = v.iniziale;
            layout.add (std::make_unique<juce::AudioParameterFloat> (id, v.nome, campo, v.iniziale,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([tipo] (float x, int) { return testo (tipo, x); })
                    .withValueFromStringFunction ([=] (const juce::String& s)
                                                  { return juce::jlimit (minimo, massimo, daTesto (tipo, s, iniziale)); })));
        }
    }
    return layout;
}
} // namespace par
} // namespace hypnosis
