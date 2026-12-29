//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  PluginEditor.cpp
//==============================================================================
#include "PluginEditor.h"

namespace hypnosis
{
using tema::Rett;
using tema::Punto;

HypnosisCoreEditor::Tempo::Tempo (HypnosisCoreEditor& e) : Pezzo (e, { 338.0f, 19.0f, 174.0f, 29.0f }), ed (e)
{
    setComponentID ("tempo");
    setTitle ("Tempo");
    setTooltip ("Tempo received from the host. NO SYNC: the host gives no tempo and the last known one is used.");
}
void HypnosisCoreEditor::Tempo::disegna (juce::Graphics& g, float)
{
    // Numero chiaro, resto tenue: "138.00 BPM . DAW SYNC".
    const auto f = tema::carattere (tema::carattereMinimo);
    const juce::String resto = juce::String (" BPM ") + juce::String::fromUTF8 ("\xc2\xb7") + (ed.conSync ? " DAW SYNC" : " NO SYNC");
    const float l1 = tema::larghezzaTesto (f, ed.bpmNumero), l2 = tema::larghezzaTesto (f, resto);
    const auto a = getArea();
    const float x = a.getCentreX() - 0.5f * (l1 + l2);
    tema::scrivi (g, ed.bpmNumero, { x, a.getY(), l1 + 0.5f, a.getHeight() }, f, tema::bianco, juce::Justification::centredLeft);
    tema::scrivi (g, resto, { x + l1, a.getY(), l2 + 0.5f, a.getHeight() }, f, ed.conSync ? tema::tenue : juce::Colour (0xffd98a85), juce::Justification::centredLeft);
}

HypnosisCoreEditor::HypnosisCoreEditor (HypnosisCoreProcessor& p)
    : juce::AudioProcessorEditor (p), processore (p), tempo (*this), barra (*this, aspetto),
      attrattore (*this), spettro (*this), livelli (*this), correlazione (*this), suggerimenti (this, 700),
      schermo (this, [this] (double t) { fotogramma (t); })
{
    setLookAndFeel (&aspetto);
    setOpaque (true);
    setTitle ("HYPNOSIS CORE");
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    const auto manopola = [this] (std::size_t i, Punto c, const tema::Forma& f, float yValore, float punti, bool arco, const char* aiuto)
    {
        auto m = std::make_unique<Manopola> (*this, i, c, f, yValore, punti, arco);
        m->setTooltip (aiuto);
        auto* q = m.get();
        controlli.push_back (std::move (m));
        return q;
    };
    const auto tasto = [this] (std::size_t i, Rett a, Tasto::Stile s, const char* t, const char* aiuto)
    {
        controlli.push_back (std::make_unique<Tasto> (*this, i, a, s, t));
        controlli.back()->setTooltip (aiuto);
    };
    using Stile = Tasto::Stile;
    // L'ordine e' anche quello del tasto Tab.
    tasto (par::bypass, { 764.0f, 19.4f, 62.0f, 28.2f }, Stile::ab, "", "A: the plugin. B: the original sound, untouched.");
    tasto (par::midiTrigger, { 832.0f, 19.4f, 47.0f, 28.2f }, Stile::pulsante, "MIDI", "MIDI Trigger: incoming notes drive the ducking.");
    tasto (par::oversample4x, { 885.0f, 19.4f, 130.0f, 28.2f }, Stile::pulsante, "OVERSAMPLE 4X", "Runs the saturation at four times the sample rate. Cleaner, uses more CPU.");

    manopola (par::hypnosis, { 122.0f, 241.5f }, tema::media, 307.5f, 17.0f, true, "How much the chaotic motion moves the sound.");
    manopola (par::hypnosisRate, { 292.0f, 241.5f }, tema::media, 307.5f, 17.0f, true, "Speed of the orbit. With SYNC on it locks to the closest musical division (referred to 120 BPM).");
    tasto (par::chaosMode, { 45.0f, 560.0f, 129.0f, 21.0f }, Stile::levetta, "CHAOS MODE", "Adds a second, faster attractor: less predictable motion.");
    tasto (par::hypnosisSync, { 81.0f, 584.5f, 90.0f, 21.0f }, Stile::sincronia, "SYNC", "Tempo Sync. Bar lit: the orbit follows the host tempo. Wave lit: it runs free in Hz.");
    controlli.push_back (std::make_unique<Cursore> (*this, par::pitchMod, Rett { 190.0f, 592.0f, 77.0f, 6.0f }, 570.6f, "PITCH MOD"));
    controlli.back()->setTooltip ("How much the motion bends the pitch (4 cents at most).");
    controlli.push_back (std::make_unique<Cursore> (*this, par::phaseMod, Rett { 293.0f, 592.0f, 77.0f, 6.0f }, 570.6f, "PHASE"));
    controlli.back()->setTooltip ("How much the motion rotates the phase.");

    manopola (par::tension, { 615.3f, 305.5f }, tema::grande, 445.0f, 26.5f, true, "One knob for the build-up: filter closing, resonance, drive and polyrhythmic echoes.");
    manopola (par::outputGain, { 481.2f, 545.0f }, tema::piccola, 594.8f, 16.0f, true, "Output level.");
    tasto (par::subPhaseLock, { 605.0f, 583.5f, 138.0f, 23.0f }, Stile::lucchetto, "SUB PHASE LOCK", "Keeps the rumble in phase with the kick below 110 Hz.");

    manopola (par::rumbleMix, { 957.3f, 217.0f }, tema::piccola, 266.6f, 16.0f, true, "Amount of rumble under the kick.");
    manopola (par::rumbleCrossover, { 1094.3f, 217.0f }, tema::piccola, 266.6f, 16.0f, true, "Below this frequency the signal feeds the rumble.");
    manopola (par::rumbleCutoff, { 911.3f, 355.0f }, tema::piccola, 404.6f, 16.0f, true, "Low-pass filter of the rumble.");
    manopola (par::rumblePhase, { 1024.3f, 355.0f }, tema::piccola, 404.6f, 16.0f, false, "Phase of the rumble. With SUB PHASE LOCK it is the offset from the kick.");
    ducking = manopola (par::rumbleDuck, { 1137.6f, 355.0f }, tema::piccola, 404.6f, 16.0f, true, "How much the kick lowers the rumble. The red line shows the reduction right now.");
    {
        auto c = std::make_unique<SceltaChiave> (*this, Rett { 1057.0f, 417.0f, 134.0f, 21.0f });
        c->setTooltip ("What drives the ducking: main input or sidechain. The light turns on when the sidechain has signal.");
        chiave = c.get();
        controlli.push_back (std::move (c));
    }
    tasto (par::cavityOn, { 855.0f, 584.5f, 140.0f, 21.0f }, Stile::levetta, "CAVITY MODEL:", "Resonances of a real space around the rumble.");
    const std::pair<Rett, const char*> modelli[] { { { 997.0f, 584.5f, 75.0f, 21.0f }, "CONCRETE" }, { { 1081.0f, 584.5f, 45.0f, 21.0f }, "STEEL" }, { { 1135.0f, 584.5f, 57.0f, 21.0f }, "BUNKER" } };
    const char* aiuti[] { "Short, damped room.", "High and long metallic resonances.", "Deep and slow space." };
    for (int i = 0; i < 3; ++i)
    {
        auto v = std::make_unique<VoceScelta> (*this, par::cavityModel, i, modelli[i].first, modelli[i].second);
        v->setTooltip (aiuti[i]);
        cavita.push_back (v.get());
        controlli.push_back (std::move (v));
    }

    addAndMakeVisible (tastiera);
    addAndMakeVisible (tempo);
    addAndMakeVisible (barra);
    for (auto& c : controlli)
        addAndMakeVisible (*c);
    for (auto* v : { static_cast<Pezzo*> (&attrattore), static_cast<Pezzo*> (&spettro), static_cast<Pezzo*> (&livelli), static_cast<Pezzo*> (&correlazione) })
        addAndMakeVisible (v);

    processore.setVisualsActive (true);

    // La larghezza salvata si legge PRIMA dei limiti, che ridimensionano subito la finestra.
    const int salvata = processore.larghezzaFinestra.load();
    // Intera nell'area utile dello schermo principale. Una grandezza scelta a mano vale se sta in uno degli schermi collegati (E032).
    const auto ciSta = [] (const juce::Displays::Display& d) { return juce::jmin (0.97f * d.userBounds.getWidth(), 0.90f * d.userBounds.getHeight() * tema::larghezza / tema::altezza); };
    const auto& schermi = juce::Desktop::getInstance().getDisplays();
    const auto* principale = schermi.getPrimaryDisplay();
    const float primo = principale != nullptr ? ciSta (*principale) : scalaMassima * tema::larghezza;
    float massima = primo;
    if (salvata > 0)
        for (const auto& d : schermi.displays)
            massima = juce::jmax (massima, ciSta (d));
    const float piccola = juce::jlimit (scalaRidotta, scalaMinima, primo / tema::larghezza);
    const int larga = juce::jlimit (juce::roundToInt (piccola * tema::larghezza), juce::roundToInt (scalaMassima * tema::larghezza),
                                    juce::jmin (salvata > 0 ? salvata : larghezzaBase, juce::roundToInt (massima)));
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (larghezzaBase) / altezzaBase);
    setResizeLimits (juce::roundToInt (piccola * tema::larghezza), juce::roundToInt (piccola * tema::altezza),
                     juce::roundToInt (scalaMassima * tema::larghezza), juce::roundToInt (scalaMassima * tema::altezza));
    setSize (larga, juce::roundToInt (static_cast<float> (larga) * tema::altezza / tema::larghezza));
    pronta = true;
}

HypnosisCoreEditor::~HypnosisCoreEditor()
{
    processore.setVisualsActive (false);
    tastiera.rendi();
    campo.reset();
    setLookAndFeel (nullptr);
}

//--- disegno ------------------------------------------------------------------------------------
void HypnosisCoreEditor::paint (juce::Graphics& g)
{
    inizioPaint = juce::Time::getHighResolutionTicks();
    const float fisica = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (fondo.prepara (juce::roundToInt (std::ceil (static_cast<float> (getWidth()) * fisica)), juce::roundToInt (std::ceil (static_cast<float> (getHeight()) * fisica)), fisica * scala()))
        ricostruito = true;
    // Attrattore e spettro coprono per intero la propria zona: li' sotto lo sfondo non si vedrebbe.
    const juce::Graphics::ScopedSaveState salva (g);
    for (const auto* v : { static_cast<const Pezzo*> (&attrattore), static_cast<const Pezzo*> (&spettro) })
        if (v->isVisible())
        {
            const auto pixel = (v->getArea() * (fisica * scala())).getSmallestIntegerContainer().toFloat() / fisica;
            const auto r = juce::Rectangle<int>::leftTopRightBottom (juce::roundToInt (std::ceil (pixel.getX() - 0.001f)), juce::roundToInt (std::ceil (pixel.getY() - 0.001f)),
                                                                    juce::roundToInt (std::floor (pixel.getRight() + 0.001f)), juce::roundToInt (std::floor (pixel.getBottom() + 0.001f)));
            g.excludeClipRegion (r.getIntersection (v->getBounds()));
        }
    tema::posa (g, fondo.daDisegnare(), {}, fisica);
}
void HypnosisCoreEditor::paintOverChildren (juce::Graphics&)
{
    costoPaint += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - inizioPaint);
}
void HypnosisCoreEditor::resized()
{
    aspetto.scala = scala();
    tempo.posiziona();
    barra.posiziona();
    barra.posizionaRiquadro();
    for (auto& c : controlli)
        c->posiziona();
    for (auto* v : { static_cast<Pezzo*> (&attrattore), static_cast<Pezzo*> (&spettro), static_cast<Pezzo*> (&livelli), static_cast<Pezzo*> (&correlazione) })
        v->posiziona();
    chiudiCampo (false);
    if (pronta)
        processore.larghezzaFinestra.store (getWidth());
}

//--- animazione ------------------------------------------------------------------------------------
void HypnosisCoreEditor::fotogramma (double adesso)
{
    if (! isShowing())
    {
        ultimoQuadro = adesso;
        return;                                       // finestra coperta o ridotta: nessun lavoro
    }
    if (auto* p = getPeer(); p != peerVisto)
    {
        peerVisto = p;
       #if JUCE_WINDOWS
        // Disegno sempre con il processore: nessuna scheda grafica richiesta e stesso aspetto ovunque.
        const auto motori = p->getAvailableRenderingEngines();
        const int software = motori.indexOf ("Software Renderer");
        if (software >= 0 && p->getCurrentRenderingEngine() != software)
            p->setCurrentRenderingEngine (software);
       #endif
    }
    const double passato = adesso - ultimoQuadro;
    if (passato < 0.0 || passato > 5.0)
    {
        ultimoQuadro = adesso;
        return;
    }
    if (passato < 0.92 / ritmo.getQuadri())
        return;
    ultimoQuadro = adesso;
    const auto t0 = juce::Time::getHighResolutionTicks();
    const auto dt = static_cast<float> (juce::jmin (0.25, passato));

    // Se l'host non chiama piu' il motore, livelli e viste scendono invece di restare congelati.
    senzaDati = spettro.leggiDati() > 0 ? 0.0 : senzaDati + passato;
    const bool vivi = senzaDati < 0.18;

    attrattore.avanza (dt, vivi);
    spettro.avanza (dt, vivi);
    livelli.avanza (dt, vivi);
    correlazione.avanza (dt, vivi);
    barra.controlla();

    const float r = vivi && attivo() ? 1.0f - processore.getDuckGain() : 0.0f;
    riduzione += (r - riduzione) * (1.0f - std::exp (-dt / 0.022f));
    if (riduzione < 0.002f && r <= 0.0f)
        riduzione = 0.0f;
    ducking->setRiduzione (riduzione);
    chiave->setSegnale (vivi && processore.isKeySignalPresent());

    const double bpm = processore.getHostBpm();
    if (const bool s = processore.isTempoFromHost(); std::abs (bpm - bpmVisto) > 0.001 || s != conSync)
    {
        bpmVisto = bpm;
        bpmNumero = juce::String (bpm, 2);
        conSync = s;
        tempo.repaint();
    }
    if (attivo() != attivoPrima)
    {
        attivoPrima = attivo();
        repaint();
    }
    // La scelta fra i tre materiali e l'accensione della cavita' cambiano piu' scritte insieme.
    const float cv = processore.apvts.getRawParameterValue (par::voci[par::cavityOn].id)->load() * 10.0f + processore.apvts.getRawParameterValue (par::voci[par::cavityModel].id)->load();
    if (std::abs (cv - cavitaPrima) > 0.01f)
    {
        cavitaPrima = cv;
        for (auto* v : cavita)
            v->repaint();
    }

    const double costo = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) + costoPaint;
    costoPaint = 0.0;
    if (std::exchange (ricostruito, false))
        return;                                       // rifare lo sfondo non e' il carico dell'animazione (E031)
   #if HYPNOSIS_PROVE_GRAFICA
    if (registroCosti != nullptr)
        registroCosti->push_back (1000.0 * costo);
   #endif
    ritmo.aggiungi (1000.0 * costo);
}

//--- menu dell'host e valori scritti a mano ------------------------------------------------------------
void HypnosisCoreEditor::menuParametro (juce::RangedAudioParameter& p, juce::Component& c, juce::Point<int> dove)
{
    if (auto* h = getHostContext())
        if (auto m = h->getContextMenuForParameter (&p))
        {
            m->showNativeMenu (getLocalPoint (&c, dove));
            return;
        }
    // Host senza menu proprio: almeno il ritorno al valore iniziale.
    juce::PopupMenu m;
    m.addItem (1, "Reset to default");
    juce::Component::SafePointer<Controllo> io (dynamic_cast<Controllo*> (&c));
    juce::Component::SafePointer<HypnosisCoreEditor> ed (this);
    prendiTastiera();
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c).withParentComponent (this), [io, ed] (int r)
    {
        if (ed != nullptr)
            ed->rendiTastiera();
        if (io != nullptr && r == 1)
            io->tornaIniziale();
    });
}

void HypnosisCoreEditor::scriviValore (juce::Component&, Rett area, const juce::String& testo, std::function<void (const juce::String&)> fatto)
{
    chiudiCampo (true);
    campoArea = area;
    campoFatto = std::move (fatto);
    campo = std::make_unique<CampoValore>();
    const float k = scala(), punti = area.getHeight() > 22.0f ? 22.0f : tema::carattereMinimo;
    campo->setFont (tema::carattere (punti * k, false));
    campo->setJustification (juce::Justification::centred);
    campo->setIndents (2, 0);
    campo->setBorder ({});
    campo->setInputRestrictions (16);
    campo->setSelectAllWhenFocused (true);
    campo->setTitle ("Value");
    campo->setText (testo, false);
    campo->setBounds ((area * k).toNearestInt());
    campo->onReturnKey = [this] { chiudiCampo (true); };
    campo->annulla = [this] { chiudiCampo (false); };
    campo->onFocusLost = [this] { chiudiCampo (true); };
    prendiTastiera();
    addAndMakeVisible (*campo);
    campo->grabKeyboardFocus();
    campo->selectAll();
}
void HypnosisCoreEditor::chiudiCampo (bool conferma)
{
    if (campo == nullptr)
        return;
    // Il campo puo' chiudersi da una propria funzione: si stacca subito e si elimina al giro dopo.
    std::shared_ptr<CampoValore> vecchio (std::move (campo));
    const auto f = std::exchange (campoFatto, nullptr);
    vecchio->onFocusLost = nullptr;
    if (auto* ora = juce::Component::getCurrentlyFocusedComponent(); ora != nullptr && ora != vecchio.get() && isParentOf (ora))
        tastiera.tieni();                             // chiuso con Tab: si continua nel plugin
    const auto t = vecchio->getText();
    vecchio->setVisible (false);
    vecchio->setLookAndFeel (&juce::LookAndFeel::getDefaultLookAndFeel());
    removeChildComponent (vecchio.get());
    juce::MessageManager::callAsync ([vecchio] {});
    rendiTastiera();
    if (conferma && f != nullptr)
        f (t);
}
} // namespace hypnosis
