//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PluginProcessor.cpp
//==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace hypnosis
{
namespace { constexpr const char* chiaveFinestra = "window="; }

HypnosisCoreProcessor::HypnosisCoreProcessor (const juce::File& cartellaPreset)
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HYPNOSISCORE", par::creaLayout()),
      presets (apvts, cartellaPreset)
{
    for (std::size_t i = 0; i < parametri.size(); ++i)
        parametri[i] = apvts.getRawParameterValue (par::voci[i].id);
    parametroBypass = apvts.getParameter (par::voci[par::bypass].id);
    // Dimensione fissa per sempre: la grafica puo' leggere anche mentre l'host riprepara il plugin.
    tapUscita.assign (static_cast<std::size_t> (lunghezzaTap), 0.0f);
    tapRumble.assign (static_cast<std::size_t> (lunghezzaTap), 0.0f);
}

bool HypnosisCoreProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto uscita = l.getMainOutputChannelSet();
    if ((uscita != mono && uscita != stereo) || l.getMainInputChannelSet() != uscita)
        return false;
    if (l.inputBuses.size() > 1)
    {
        const auto chiave = l.getChannelSet (true, 1);
        return chiave.isDisabled() || chiave == mono || chiave == stereo;
    }
    return true;
}

void HypnosisCoreProcessor::prepareToPlay (double sampleRate, int)
{
    fs = base::frequenzaValida (sampleRate);
    hypnotic.prepare (fs, pezzo);
    rumble.prepare (fs, pezzo);
    tension.prepare (fs, pezzo);
    guadagno.prepara (fs, 0.040);
    passoFase = 1.0 / (dissolvenzaAB * fs);
    setLatencySamples (HypnoticEngine::getLatencySamples() + RumbleShaper::getLatencySamples() + TensionMacro::getLatencySamples());
    pronto = true;
    reset();
}

void HypnosisCoreProcessor::reset()
{
    azzeraModuli();
    sganciaChiave();
    fase = valore (par::bypass) < 0.5f ? 1.0 : 0.0;
    sale = fase > 0.0;
    attesa = 0;
    fermi = false;
}

void HypnosisCoreProcessor::azzeraModuli() noexcept
{
    hypnotic.reset();
    rumble.reset();
    tension.reset();
    guadagno.salta();
}

double HypnosisCoreProcessor::getTailLengthSeconds() const
{
    // Coda del rumble, piu' gli echi della Tension: a -60 dB servono fino a 8 giri da 5/16.
    const double t = static_cast<double> (valore (par::tension));
    const double b = base::limita (getHostBpm(), TensionMacro::bpmMin, TensionMacro::bpmMax);
    return 1.8 + (t > 0.0 ? 8.0 * 1.25 * 60.0 / b : 0.0);
}

//--- inizio di ogni blocco ------------------------------------------------------------
void HypnosisCoreProcessor::leggiTrasporto() noexcept
{
    bool daHost = false, suona = false;
    if (auto* testina = getPlayHead())
    {
        if (const auto p = testina->getPosition())
        {
            suona = p->getIsPlaying();
            if (const auto b = p->getBpm())
            {
                if (base::finito (*b) && *b > 0.0)
                {
                    bpm = *b;
                    daHost = true;
                }
            }
        }
    }
    if (suona != inMovimento)
    {
        inMovimento = suona;
        sganciaChiave();        // a ogni partenza o arresto AUTO ricomincia dall'interno
    }
    pubBpm.store (bpm, std::memory_order_relaxed);
    pubSync.store (daHost, std::memory_order_relaxed);
    pubPlay.store (suona, std::memory_order_relaxed);
}

void HypnosisCoreProcessor::applicaParametri() noexcept
{
    const auto acceso = [this] (std::size_t i) { return valore (i) > 0.5f; };
    const bool quattro = acceso (par::oversample4x);

    hypnotic.setTempo (bpm);
    hypnotic.setSyncEnabled (acceso (par::hypnosisSync));
    hypnotic.setRateHz (valore (par::hypnosisRate));
    hypnotic.setHypnosis (valore (par::hypnosis));
    hypnotic.setPitchMod (valore (par::pitchMod));
    hypnotic.setPhaseMod (valore (par::phaseMod));
    hypnotic.setChaosMode (acceso (par::chaosMode));
    hypnotic.setOversampling (quattro);

    const float t = valore (par::tension);
    rumble.setMix (valore (par::rumbleMix));
    rumble.setCrossoverHz (valore (par::rumbleCrossover));
    rumble.setCutoffHz (valore (par::rumbleCutoff));
    rumble.setPhaseDegrees (valore (par::rumblePhase));
    rumble.setDucking (valore (par::rumbleDuck));
    rumble.setSubPhaseLock (acceso (par::subPhaseLock));
    rumble.setCavity (acceso (par::cavityOn), static_cast<RumbleShaper::CavityModel> (juce::jlimit (0, 2, juce::roundToInt (valore (par::cavityModel)))));
    rumble.setTensionModulation (TensionMacro::rumbleClosureOctaves (t), TensionMacro::rumbleResonance (t));

    tension.setTempo (bpm);
    tension.setTension (t);
    tension.setOversampling (quattro);

    guadagno.imposta (std::pow (10.0, 0.05 * static_cast<double> (valore (par::outputGain))));

    if (! acceso (par::midiTrigger))
        notaSentita = false;
    rumble.setTriggerOnly (notaSentita);
}

//--- audio --------------------------------------------------------------------------------
void HypnosisCoreProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { elabora (b, m, false); }
void HypnosisCoreProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { elabora (b, m, true); }

/** Rumble da "da" ad "a" scegliendo chi comanda il ducking.
    AUTO: interno finche' sul bus Sidechain non passa un segnale vero, poi esterno anche nelle pause.
    L'aggancio avviene sul campione giusto, quindi non dipende dalla dimensione dei blocchi. */
void HypnosisCoreProcessor::rumbleFinoA (float* const* c, int nc, int da, int a, const Chiave& k, int posizione, float* tap) noexcept
{
    const auto lavora = [&] (int x, int y, bool esterna)
    {
        if (y <= x)
            return;
        std::array<float*, 2> q { c[0] + x, nc > 1 ? c[1] + x : nullptr };
        std::array<const float*, 2> e { silenzio.data(), silenzio.data() };
        if (k.quanti > 0)
            for (std::size_t j = 0; j < 2; ++j)
                e[j] = k.canali[j] + posizione + x;
        rumble.process (q.data(), nc, y - x, esterna ? e.data() : nullptr, esterna ? 2 : 0, tap != nullptr ? tap + x : nullptr);
    };

    const auto scelta = static_cast<par::Sorgente> (juce::roundToInt (valore (par::scSource)));
    if (scelta == par::Sorgente::interna || scelta == par::Sorgente::esterna)
    {
        lavora (da, a, scelta == par::Sorgente::esterna);
        return;
    }
    if (k.quanti == 0)
        agganciata = false;
    else if (! agganciata)
    {
        for (int i = da; i < a && ! agganciata; ++i)
        {
            const float v = std::max (std::abs (base::sanifica (k.canali[0][posizione + i])), std::abs (base::sanifica (k.canali[1][posizione + i])));
            if (v > sogliaChiave)
            {
                lavora (da, i, false);
                da = i;
                agganciata = true;
            }
        }
    }
    lavora (da, a, agganciata);
}

void HypnosisCoreProcessor::elabora (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool forzaOriginale) noexcept
{
    const juce::ScopedNoDenormals senzaDenormali;
    leggiTrasporto();

    const int n = buffer.getNumSamples();
    auto principale = getBusBuffer (buffer, false, 0);
    const int nc = std::min (2, principale.getNumChannels());
    if (! pronto || n <= 0 || nc <= 0)
    {
        midi.clear();
        return;
    }

    // La chiave si legge soltanto: non viene mai sommata all'uscita.
    Chiave chiave;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        const auto k = getBusBuffer (buffer, true, 1);
        chiave.quanti = std::min (2, k.getNumChannels());
        for (std::size_t j = 0; j < 2 && chiave.quanti > 0; ++j)
            chiave.canali[j] = k.getReadPointer (chiave.quanti > 1 ? static_cast<int> (j) : 0);
    }

    const bool attivo = ! forzaOriginale && valore (par::bypass) < 0.5f;
    const bool conVisuali = visuali.load (std::memory_order_relaxed) > 0;
    if (conVisuali != visualiPrima)
    {
        visualiPrima = conVisuali;
        azzeraLivelli();
    }
    if (attivo || fase > 0.0)
        applicaParametri();

    auto evento = midi.cbegin();
    const bool usaNote = valore (par::midiTrigger) > 0.5f;

    for (int pos = 0; pos < n; pos += pezzo)
    {
        const int m = std::min (pezzo, n - pos);
        std::array<float*, 2> c { principale.getWritePointer (0) + pos, nc > 1 ? principale.getWritePointer (1) + pos : nullptr };
        if (conVisuali)
        {
            misura (c.data(), nc, m, 0);
            float p = 0.0f;
            for (int j = 0; j < chiave.quanti; ++j)
                for (int i = 0; i < m; ++i)
                    p = std::max (p, std::abs (base::sanifica (chiave.canali[static_cast<std::size_t> (j)][pos + i])));
            pubChiave.store (p > sogliaChiave, std::memory_order_relaxed);
        }

        if (! attivo && fase <= 0.0)
        {
            // B: l'uscita E' l'ingresso, nessun campione viene toccato e i moduli non girano.
            if (! fermi)
            {
                azzeraModuli();
                fermi = true;
            }
            if (conVisuali)
            {
                misura (c.data(), nc, m, 1);
                spingiTap (c.data(), nc, m, silenzio.data());
            }
            continue;
        }

        if (fase <= 0.0 && ! sale)
        {
            // Da B ad A: i moduli partono puliti e lavorano 10 ms senza farsi sentire, poi entrano in dissolvenza.
            if (! fermi)
                azzeraModuli();
            fermi = false;
            sale = true;
            attesa = static_cast<int> (attesaA * fs);
        }
        else if (fase >= 1.0 && ! attivo)
        {
            sale = false;
        }
        const bool dissolve = ! sale || fase < 1.0;
        if (dissolve)
            for (int j = 0; j < nc; ++j)
                std::copy_n (c[static_cast<std::size_t> (j)], m, originale[static_cast<std::size_t> (j)].data());

        if (conVisuali)
            hypnoticConPercorso (c.data(), nc, m);
        else
            hypnotic.process (c.data(), nc, m);

        float* const tap = conVisuali ? copiaRumble.data() : nullptr;
        int da = 0;
        for (; evento != midi.cend(); ++evento)
        {
            const auto e = *evento;
            if (e.samplePosition >= pos + m && pos + m < n)
                break;
            const bool nota = e.numBytes >= 3 && (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0;
            if (! nota || ! usaNote)
                continue;
            const int quando = juce::jlimit (da, m, e.samplePosition - pos);
            rumbleFinoA (c.data(), nc, da, quando, chiave, pos, tap);
            da = quando;
            notaSentita = true;      // dalla prima nota comandano solo le note
            rumble.setTriggerOnly (true);
            rumble.triggerDuck();
        }
        rumbleFinoA (c.data(), nc, da, m, chiave, pos, tap);

        tension.process (c.data(), nc, m);

        if (! guadagno.eFermo() || guadagno.valore() < 1.0 || guadagno.valore() > 1.0)
        {
            for (int i = 0; i < m; ++i)
            {
                const auto g = static_cast<float> (guadagno.prossimo());
                for (int j = 0; j < nc; ++j)
                    c[static_cast<std::size_t> (j)][i] *= g;
                if (tap != nullptr)
                    tap[i] *= g;
            }
        }
        else
        {
            guadagno.prossimo();     // segna il parametro come "gia' in uso": i prossimi cambi saranno morbidi
        }

        if (dissolve)
        {
            for (int i = 0; i < m; ++i)
            {
                if (! sale)
                    fase = std::max (0.0, fase - passoFase);
                else if (attesa > 0)
                    --attesa;
                else
                    fase = std::min (1.0, fase + passoFase);

                if (fase >= 1.0)
                    continue;
                const auto w = static_cast<float> (fase * fase * (3.0 - 2.0 * fase));
                for (std::size_t j = 0; j < static_cast<std::size_t> (nc); ++j)
                {
                    const float x = originale[j][static_cast<std::size_t> (i)];
                    c[j][i] = fase <= 0.0 ? x : x + w * (c[j][i] - x);
                }
                if (tap != nullptr)
                    tap[i] *= w;
            }
        }

        if (conVisuali)
        {
            misura (c.data(), nc, m, 1);
            spingiTap (c.data(), nc, m, copiaRumble.data());
        }
    }

    const auto scelta = static_cast<par::Sorgente> (juce::roundToInt (valore (par::scSource)));
    const bool esterna = scelta == par::Sorgente::esterna || (scelta == par::Sorgente::automatica && agganciata);
    pubSorgente.store (static_cast<int> (notaSentita ? SorgenteChiave::midi : esterna ? SorgenteChiave::esterna : SorgenteChiave::interna),
                       std::memory_order_relaxed);
    midi.clear();
}

//--- dati per la grafica --------------------------------------------------------------------
void HypnosisCoreProcessor::setVisualsActive (bool attive) noexcept
{
    if (attive)
    {
        // Siamo il lettore: togliere i campioni vecchi da qui e' lecito.
        int a = 0, na = 0, b = 0, nb = 0;
        const int pronti = fifo.getNumReady();
        fifo.prepareToRead (pronti, a, na, b, nb);
        fifo.finishedRead (na + nb);
        fifoPercorso.prepareToRead (fifoPercorso.getNumReady(), a, na, b, nb);
        fifoPercorso.finishedRead (na + nb);
        visuali.fetch_add (1, std::memory_order_relaxed);
    }
    else if (visuali.fetch_sub (1, std::memory_order_relaxed) <= 0)
    {
        visuali.store (0, std::memory_order_relaxed);
    }
}

void HypnosisCoreProcessor::azzeraLivelli() noexcept
{
    livelli = {};
    for (auto& g : pubLivelli)
        for (auto& v : g)
            v.store (0.0f, std::memory_order_relaxed);
    pubChiave.store (false, std::memory_order_relaxed);
}

void HypnosisCoreProcessor::misura (const float* const* c, int nc, int n, std::size_t gruppo) noexcept
{
    const double scende = std::exp (-static_cast<double> (n) / (0.300 * fs));       // picco e RMS con 300 ms
    for (std::size_t j = 0; j < 2; ++j)
    {
        auto& l = livelli[gruppo][j];
        if (j == 1 && nc < 2)
        {
            l = livelli[gruppo][0];
        }
        else
        {
            float p = 0.0f, q = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float v = base::sanifica (c[j][i]);
                p = std::max (p, std::abs (v));
                q += v * v;
            }
            l.picco = std::max (static_cast<double> (p), l.picco * scende);
            l.quadrato = l.quadrato * scende + (1.0 - scende) * static_cast<double> (q) / n;
            if (l.picco < 1.0e-6)
                l.picco = 0.0;
        }
        pubLivelli[2 * gruppo][j].store (static_cast<float> (l.picco), std::memory_order_relaxed);
        pubLivelli[2 * gruppo + 1][j].store (static_cast<float> (std::sqrt (l.quadrato)), std::memory_order_relaxed);
    }
}

void HypnosisCoreProcessor::spingiTap (const float* const* c, int nc, int n, const float* soloRumble) noexcept
{
    int a = 0, na = 0, b = 0, nb = 0;
    fifo.prepareToWrite (n, a, na, b, nb);
    int letti = 0;
    for (const auto& tratto : { std::pair<int, int> { a, na }, std::pair<int, int> { b, nb } })
    {
        for (int i = 0; i < tratto.second; ++i, ++letti)
        {
            const auto dove = static_cast<std::size_t> (tratto.first + i);
            tapUscita[dove] = base::sanifica (nc > 1 ? 0.5f * (c[0][letti] + c[1][letti]) : c[0][letti]);
            tapRumble[dove] = soloRumble[letti];
        }
    }
    fifo.finishedWrite (na + nb);
}

/** Stesso suono di una chiamata sola (il modulo lavora campione per campione): cambia solo quanti punti si raccolgono. */
void HypnosisCoreProcessor::hypnoticConPercorso (float* const* c, int nc, int n) noexcept
{
    for (int i = 0; i < n; i += passoPercorso)
    {
        std::array<float*, 2> q { c[0] + i, nc > 1 ? c[1] + i : nullptr };
        hypnotic.process (q.data(), nc, std::min (passoPercorso, n - i));
        int a = 0, na = 0, b = 0, nb = 0;
        fifoPercorso.prepareToWrite (1, a, na, b, nb);
        if (na + nb > 0)
        {
            const auto& q3 = hypnotic.getAttractorPoint();
            percorso[static_cast<std::size_t> (na > 0 ? a : b)] = { static_cast<float> (q3.x), static_cast<float> (q3.y), static_cast<float> (q3.z) };
            fifoPercorso.finishedWrite (1);
        }
    }
}

int HypnosisCoreProcessor::readAttractorPath (PuntoAttrattore* punti, int massimo) noexcept
{
    int a = 0, na = 0, b = 0, nb = 0;
    fifoPercorso.prepareToRead (std::max (0, massimo), a, na, b, nb);
    int scritti = 0;
    for (const auto& tratto : { std::pair<int, int> { a, na }, std::pair<int, int> { b, nb } })
        for (int i = 0; i < tratto.second; ++i)
            punti[scritti++] = percorso[static_cast<std::size_t> (tratto.first + i)];
    fifoPercorso.finishedRead (na + nb);
    return scritti;
}

int HypnosisCoreProcessor::readSpectrumTap (float* uscita, float* soloRumble, int massimo) noexcept
{
    int a = 0, na = 0, b = 0, nb = 0;
    fifo.prepareToRead (std::max (0, massimo), a, na, b, nb);
    int scritti = 0;
    for (const auto& tratto : { std::pair<int, int> { a, na }, std::pair<int, int> { b, nb } })
    {
        for (int i = 0; i < tratto.second; ++i, ++scritti)
        {
            const auto dove = static_cast<std::size_t> (tratto.first + i);
            if (uscita != nullptr)
                uscita[scritti] = tapUscita[dove];
            if (soloRumble != nullptr)
                soloRumble[scritti] = tapRumble[dove];
        }
    }
    fifo.finishedRead (na + nb);
    return scritti;
}

//--- stato e finestra ---------------------------------------------------------------------------
void HypnosisCoreProcessor::getStateInformation (juce::MemoryBlock& dati)
{
    // La finestra sta DOPO la riga "end": chi legge i preset si ferma li' e non la vede.
    const juce::String t = presets.creaStato() + chiaveFinestra + juce::String (larghezzaFinestra.load()) + "\n";
    dati.replaceAll (t.toRawUTF8(), t.getNumBytesAsUTF8());
}

void HypnosisCoreProcessor::setStateInformation (const void* dati, int byte)
{
    if (dati == nullptr || byte <= 0 || ! presets.applicaStato (dati, static_cast<std::size_t> (byte)))
        return;
    const auto t = juce::String::fromUTF8 (static_cast<const char*> (dati), byte).fromLastOccurrenceOf ("\nend\n", false, false);
    if (t.startsWith (chiaveFinestra))
        larghezzaFinestra.store (juce::jlimit (0, 10000, t.fromFirstOccurrenceOf ("=", false, false).substring (0, 6).getIntValue()));
}

juce::AudioProcessorEditor* HypnosisCoreProcessor::createEditor() { return new HypnosisCoreEditor (*this); }

std::size_t HypnosisCoreProcessor::getMemoryBytes() const noexcept
{
    return sizeof (*this) + hypnotic.getMemoryBytes() + rumble.getMemoryBytes() + tension.getMemoryBytes()
         + (tapUscita.capacity() + tapRumble.capacity()) * sizeof (float);
}
} // namespace hypnosis

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new hypnosis::HypnosisCoreProcessor();
}
