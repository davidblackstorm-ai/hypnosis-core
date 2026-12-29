#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PresetManager.h : preset di fabbrica, preset personali e stato salvato nel progetto.
//
//  Per la grafica: elenco unico (prima fabbrica, poi personali), indici da 0; -1 = nessuno.
//  Tutto si chiama dal thread dei messaggi, mai dal thread audio (qui si usa il disco).
//  Solo creaStato e applicaStato possono arrivare da qualsiasi thread dell'host.
//
//  I file sono testo semplice "chiave=valore", letto riga per riga: niente XML o JSON, che con
//  file costruiti male possono esaurire la memoria di chiamata.
//==============================================================================
#include "Parametri.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace hypnosis
{
class PresetManager
{
public:
    using Valori = std::array<float, par::quanti>;

    enum class Esito { fatto, esisteGia, errore };
    struct Risultato
    {
        Esito esito = Esito::fatto;
        juce::String messaggio;      // in inglese, pronto da mostrare; vuoto se fatto
        juce::String nome;           // nome effettivo del preset, dopo la pulizia
        bool ok() const noexcept { return esito == Esito::fatto; }
    };
    struct Info
    {
        juce::String nome, banco;
        bool diFabbrica = false;
    };

    static constexpr const char* estensione = ".hypnosis";
    static constexpr const char* bancoPersonale = "USER";
    static constexpr int nomeMassimo = 60;               // caratteri
    static constexpr int fileMassimo = 65536;            // byte
    static constexpr int personaliMassimi = 2000;

    /** cartella = dove stanno i preset personali. Non viene creata finche' non si salva qualcosa. */
    PresetManager (juce::AudioProcessorValueTreeState& parametri, const juce::File& cartella);

    static juce::File cartellaStandard();
    juce::File getUserFolder() const { return cartellaUtente; }

    //--- elenco ------------------------------------------------------------------
    static int getNumFactoryPresets() noexcept;
    static Info getFactoryInfo (int indice);
    static Valori getFactoryValues (int indice);

    /** Rilegge la cartella dei personali. La prima richiesta dell'elenco lo fa da sola. */
    void refreshUserPresets();
    int getNumPresets();
    Info getPreset (int indice);
    juce::StringArray getBanks();
    std::vector<int> getPresetsInBank (const juce::String& banco);

    //--- preset corrente -----------------------------------------------------------
    int getCurrentIndex();
    juce::String getCurrentName() const;
    bool isCurrentFactory() const;
    /** Vero se almeno un controllo e' diverso da com'era nel preset. */
    bool isModified() const;
    /** Cambia a ogni modifica di elenco o preset corrente: la grafica lo confronta nel suo timer. */
    std::uint32_t getRevision() const noexcept { return revisione.load (std::memory_order_relaxed); }

    Risultato loadPreset (int indice);
    Risultato loadNext()      { return spostati (1); }
    Risultato loadPrevious()  { return spostati (-1); }

    //--- preset personali -------------------------------------------------------------
    /** Se il nome c'e' gia' e sovrascrivi e' falso risponde esisteGia: la grafica chiede conferma e ripete con true. */
    Risultato saveUserPreset (const juce::String& nome, bool sovrascrivi);
    Risultato renameUserPreset (int indice, const juce::String& nuovoNome);
    /** Nel Cestino del sistema, mai cancellazione definitiva. */
    Risultato deleteUserPreset (int indice);
    /** Copia un file .hypnosis fra i personali (se il nome c'e' gia' aggiunge un numero) e lo carica. */
    Risultato importPreset (const juce::File& file);
    /** Scrive le regolazioni attuali in un file scelto dall'utente. */
    Risultato exportPreset (const juce::File& destinazione);

    /** Nome valido come file su Windows e Mac; vuoto se non resta niente di usabile. */
    static juce::String nomePulito (const juce::String& scritto);

    //--- stato del progetto -----------------------------------------------------------
    juce::String creaStato() const;
    /** Falso se i dati non sono di questo plugin: in quel caso non cambia niente. */
    bool applicaStato (const void* dati, std::size_t byte);

    /** Sostituibile nelle prove, per non toccare il Cestino vero. */
    std::function<bool (const juce::File&)> cestino { [] (const juce::File& f) { return f.moveToTrash(); } };

private:
    struct Personale { juce::String nome; juce::File file; };

    Risultato spostati (int passo);
    juce::File fileDi (const juce::String& nome) const;
    Valori valoriAttuali() const;
    void applica (const Valori& v, bool soloPreset, bool gesti);
    void segnaCorrente (const juce::String& nome, bool diFabbrica, const Valori& v);
    bool elencoLetto();
    juce::File filePersonale (int indice);

    juce::AudioProcessorValueTreeState& apvts;
    const juce::File cartellaUtente;
    std::array<juce::RangedAudioParameter*, par::quanti> parametro {};

    juce::CriticalSection blocco;        // mai preso dal thread audio
    std::vector<Personale> personali;
    bool letto = false;
    juce::String nomeCorrente;
    bool correnteDiFabbrica = true;
    Valori riferimento {};
    std::atomic<std::uint32_t> revisione { 1 };
};
} // namespace hypnosis
