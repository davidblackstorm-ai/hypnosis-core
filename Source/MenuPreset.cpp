//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  MenuPreset.cpp
//==============================================================================
#include "MenuPreset.h"

namespace hypnosis
{
using tema::Rett;
using tema::Punto;

//--- Riquadro -------------------------------------------------------------------------------
namespace
{
constexpr float largoRiquadro = 430.0f;
constexpr float altaRiga = 21.0f;

/** A capo fra le parole; una parola piu' lunga della riga si spezza. Il messaggio si legge sempre intero. */
juce::StringArray righe (const juce::String& messaggio)
{
    const auto f = tema::carattere (tema::carattereMinimo);
    const float l = largoRiquadro - 40.0f;
    juce::StringArray r;
    juce::String resto = messaggio.trim();
    while (resto.isNotEmpty())
    {
        int n = resto.length();
        while (n > 1 && tema::larghezzaTesto (f, resto.substring (0, n)) > l)
        {
            const int spazio = resto.substring (0, n).trimEnd().lastIndexOfChar (' ');
            n = spazio > 0 ? spazio : n - 1;
        }
        r.add (resto.substring (0, n).trimEnd());
        resto = resto.substring (n).trimStart();
    }
    return r;
}
/** Le righe oltre la seconda allungano il riquadro. */
float extra (const Riquadro::Contenuto& c) { return altaRiga * static_cast<float> (juce::jmax (0, righe (c.messaggio).size() - (c.conTesto ? 1 : 2))); }
Rett areaPannello (const Riquadro::Contenuto& c) { return Rett (largoRiquadro, (c.conTesto ? 196.0f : 172.0f) + extra (c)).withCentre ({ tema::larghezza * 0.5f, 300.0f }); }
}
Riquadro::Bottone::Bottone (Riquadro& p, Finestra& f, Rett a, bool s) : Pezzo (f, a), padre (p), si (s)
{
    setWantsKeyboardFocus (true);
    setTitle (s ? p.contenuto.si : p.contenuto.no);
    setComponentID (s ? "si" : "no");
}
void Riquadro::Bottone::paint (juce::Graphics& g)       // figlio del riquadro, che copre tutta la finestra: stesse coordinate
{
    Pezzo::paint (g);
}
void Riquadro::Bottone::disegna (juce::Graphics& g, float)
{
    const auto r = getArea().reduced (1.0f);
    const bool forte = si;
    g.setGradientFill (forte ? juce::ColourGradient (juce::Colour (sopra ? 0xffffffff : 0xffe3e7ea), 0.0f, r.getY(), juce::Colour (0xffb4bac0), 0.0f, r.getBottom(), false)
                             : juce::ColourGradient (juce::Colour (sopra ? 0xff555960 : 0xff44474d), 0.0f, r.getY(), juce::Colour (0xff33363b), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.5f);
    g.setColour (juce::Colours::white.withAlpha (hasKeyboardFocus (false) ? 0.95f : 0.18f));
    g.drawRoundedRectangle (r, 4.5f, hasKeyboardFocus (false) ? 1.6f : 1.0f);
    tema::scrivi (g, si ? padre.contenuto.si : padre.contenuto.no, r, tema::carattere (tema::carattereMinimo, true), forte ? juce::Colour (0xff141619) : tema::bianco);
}
void Riquadro::Bottone::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        padre.chiudi (si);
}
bool Riquadro::Bottone::keyPressed (const juce::KeyPress& t)
{
    if (! t.isKeyCode (juce::KeyPress::returnKey) && ! t.isKeyCode (juce::KeyPress::spaceKey))
        return false;
    padre.chiudi (si);
    return true;
}
std::unique_ptr<juce::AccessibilityHandler> Riquadro::Bottone::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { padre.chiudi (si); }));
}

Riquadro::Riquadro (Finestra& f, juce::LookAndFeel& lf, Contenuto c, std::function<void (bool, const juce::String&)> fa)
    : Pezzo (f, { 0.0f, 0.0f, tema::larghezza, tema::altezza }), contenuto (std::move (c)), fatto (std::move (fa)),
      bSi (*this, f, Rett (116.0f, 32.0f).withPosition (areaPannello (contenuto).getRight() - 136.0f, areaPannello (contenuto).getBottom() - 50.0f), true),
      bNo (*this, f, Rett (116.0f, 32.0f).withPosition (areaPannello (contenuto).getRight() - 262.0f, areaPannello (contenuto).getBottom() - 50.0f), false),
      pannello (areaPannello (contenuto))
{
    setTitle (contenuto.titolo);
    setLookAndFeel (nullptr);
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    if (contenuto.conTesto)
    {
        campo.setLookAndFeel (&lf);
        campo.setTitle ("Preset name");
        campo.setInputRestrictions (PresetManager::nomeMassimo);
        campo.setJustification (juce::Justification::centredLeft);
        campo.setSelectAllWhenFocused (true);
        campo.setText (contenuto.testo, false);
        campo.onReturnKey = [this] { chiudi (true); };
        campo.onEscapeKey = [this] { chiudi (false); };
        addAndMakeVisible (campo);
    }
    if (! contenuto.soloAvviso)
        addAndMakeVisible (bNo);
    addAndMakeVisible (bSi);
}
void Riquadro::resized()
{
    const float k = finestra.scala();
    if (contenuto.conTesto)
    {
        campo.applyFontToAllText (tema::carattere (tema::carattereMinimo * k));
        campo.setIndents (juce::roundToInt (9.0f * k), 0);
        campo.setBounds ((Rett { pannello.getX() + 20.0f, pannello.getY() + 88.0f + extra (contenuto), pannello.getWidth() - 40.0f, 34.0f } * k).toNearestInt());
    }
    bSi.posiziona();
    bNo.posiziona();
}
void Riquadro::visibilityChanged()
{
    if (isShowing())
    {
        if (contenuto.conTesto) campo.grabKeyboardFocus();
        else                    bSi.grabKeyboardFocus();
    }
}
bool Riquadro::keyPressed (const juce::KeyPress& t)
{
    if (t.isKeyCode (juce::KeyPress::escapeKey))      chiudi (false);
    else if (t.isKeyCode (juce::KeyPress::returnKey)) chiudi (true);
    return true;                                      // finche' c'e' la domanda, nessun tasto arriva sotto
}
std::unique_ptr<juce::AccessibilityHandler> Riquadro::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
}
void Riquadro::chiudi (bool si)
{
    if (fatto == nullptr)
        return;
    const auto f = std::exchange (fatto, nullptr);
    const auto t = contenuto.conTesto ? campo.getText() : juce::String();
    setVisible (false);                               // chi ha aperto il riquadro lo elimina al giro dopo
    f (si, t);
}
void Riquadro::disegna (juce::Graphics& g, float)
{
    g.setColour (juce::Colour (0xff060709).withAlpha (0.62f));
    g.fillRect (getArea());
    for (const float e : { 14.0f, 9.0f, 4.0f })
    {
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillRoundedRectangle (pannello.translated (0.0f, 5.0f).expanded (e), 8.0f + e);
    }
    g.setGradientFill ({ juce::Colour (0xff2c2f34), 0.0f, pannello.getY(), juce::Colour (0xff1c1d21), 0.0f, pannello.getBottom(), false });
    g.fillRoundedRectangle (pannello, 8.0f);
    g.setColour (juce::Colour (0xff54585e));
    g.drawRoundedRectangle (pannello.reduced (0.5f), 7.5f, 1.0f);
    const float x = pannello.getX() + 20.0f, l = pannello.getWidth() - 40.0f;
    const auto ft = tema::carattere (18.0f, true);
    tema::scrivi (g, tema::accorcia (ft, contenuto.titolo, l), { x, pannello.getY() + 16.0f, l, 24.0f }, ft, tema::bianco, juce::Justification::centredLeft);

    const auto f = tema::carattere (tema::carattereMinimo);
    float y = pannello.getY() + 46.0f;
    for (const auto& t : righe (contenuto.messaggio))
    {
        tema::scrivi (g, t, { x, y, l, altaRiga }, f, tema::chiaro, juce::Justification::centredLeft);
        y += altaRiga;
    }
}

//--- BarraPreset ------------------------------------------------------------------------------------
BarraPreset::BarraPreset (Finestra& f, juce::LookAndFeel& lf) : Pezzo (f, { 522.0f, 19.0f, 232.0f, 29.0f }), presets (f.motore().presets), aspetto (lf)
{
    setComponentID ("preset");
    setTitle ("Preset");
    setTooltip ("Click the name to open the preset menu. An asterisk means that the preset has been changed.");
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    controlla();
}
BarraPreset::~BarraPreset() { cancelPendingUpdate(); }

void BarraPreset::controlla()
{
    if (menuAperto)
        seguiVoceAccesa();
    const auto r = presets.getRevision();
    const bool m = presets.isModified();
    if (r == revisione && m == modificato)
        return;
    revisione = r;
    modificato = m;
    nome = presets.getCurrentName();
    if (auto* h = getAccessibilityHandler())
        h->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
    setDescription (getScritta());
    repaint();
}
/** JUCE con le frecce accende la voce ma non fa scorrere il menu. Si agisce solo quando la voce cambia e non e' sotto il mouse:
    cosi' rotella e puntatore restano liberi (E032). */
void BarraPreset::seguiVoceAccesa()
{
    constexpr int freccia = 24;                       // alta quanto le frecce di scorrimento di JUCE, che coprono le voci sotto di loro
    // Stessa strada della rotella: JUCE sposta le voci di 240 punti per unita' e si ferma da solo in cima e in fondo.
    const auto scorri = [] (juce::Component& m, int punti)
    {
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
        const auto ora = juce::Time::getCurrentTime();
        const juce::MouseEvent e (mouse, {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &m, &m, ora, {}, ora, 0, false);
        juce::MouseWheelDetails w;
        w.deltaX = 0.0f;
        w.deltaY = static_cast<float> (-punti) / 240.0f;
        w.isReversed = w.isSmooth = w.isInertial = false;
        m.mouseWheelMove (e, w);
    };
    for (auto* m : getParentComponent()->getChildren())
    {
        if (dynamic_cast<Pezzo*> (m) != nullptr)
            continue;
        const auto* finestrella = m->getAccessibilityHandler();
        if (finestrella == nullptr || finestrella->getRole() != juce::AccessibilityRole::popupMenu)
            continue;
        const int n = m->getNumChildComponents();
        for (int i = 0; i < n; ++i)
        {
            auto* c = m->getChildComponent (i);
            const auto* h = c->getAccessibilityHandler();
            if (h == nullptr || ! h->getCurrentState().isSelected())
                continue;
            if (c != voceVista.getComponent() && ! c->isMouseOver (true))
            {
                // Due giri: in fondo e in cima JUCE ritocca l'altezza della finestrella.
                for (int giro = 0; giro < 2; ++giro)
                {
                    const int alta = m->getHeight();
                    if (c->getBottom() > alta - freccia && m->getChildComponent (n - 1)->getBottom() > alta)
                        scorri (*m, c->getBottom() - alta + freccia);
                    else if (c->getY() < freccia && m->getChildComponent (0)->getY() < 0)
                        scorri (*m, c->getY() - freccia);
                }
            }
            voceVista = c;
            return;
        }
    }
}
int BarraPreset::zona (juce::Point<float> p) const
{
    const float x = inProgetto (p).x - getArea().getX();
    return x < 32.0f ? -1 : x > getArea().getWidth() - 32.0f ? 1 : 0;
}
void BarraPreset::disegna (juce::Graphics& g, float)
{
    const auto a = getArea();
    const float y = a.getCentreY();
    for (const int v : { -1, 1 })
    {
        const float x = v < 0 ? a.getX() + 14.5f : a.getRight() - 14.5f, d = 3.3f * static_cast<float> (v);
        juce::Path p;
        p.startNewSubPath (x - d, y - 6.0f);
        p.lineTo (x + d, y);
        p.lineTo (x - d, y + 6.0f);
        g.setColour (sopra == v ? juce::Colours::white : juce::Colour (0xffb9bcc0));
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }
    const auto f = tema::carattere (tema::carattereMinimo, true);
    const Rett spazio = a.reduced (31.0f, 0.0f);
    const juce::String segno = modificato ? " *" : "";
    const float ls = tema::larghezzaTesto (f, segno);
    const auto t = tema::accorcia (f, nome, spazio.getWidth() - ls);
    const float l = tema::larghezzaTesto (f, t);
    tema::scrivi (g, t, spazio, f, sopra == 0 ? juce::Colours::white : tema::bianco);
    if (modificato)
        tema::scrivi (g, "*", { spazio.getCentreX() + 0.5f * l + 3.0f, a.getY(), 12.0f, a.getHeight() }, f, tema::rosso.brighter (0.25f), juce::Justification::centredLeft);
    if (hasKeyboardFocus (false))
    {
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawRoundedRectangle (a.reduced (1.0f), 5.5f, 1.2f);
    }
}
void BarraPreset::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().toFloat().contains (e.position))
        return;
    const int z = zona (e.position);
    if (z == 0 || e.mods.isPopupMenu()) apriMenu();
    else                                passo (z);
}
void BarraPreset::mouseMove (const juce::MouseEvent& e)
{
    const int z = zona (e.position);
    if (z != sopra)
    {
        sopra = z;
        repaint();
    }
}
void BarraPreset::mouseExit (const juce::MouseEvent&)
{
    sopra = 9;
    repaint();
}
bool BarraPreset::keyPressed (const juce::KeyPress& t)
{
    if (isCurrentlyBlockedByAnotherModalComponent())  // JUCE passa qui le frecce orizzontali del menu aperto: il preset non deve cambiare sotto
        return false;
    const auto e = [&t] (int c) { return t.getKeyCode() == c; };
    if (e (juce::KeyPress::returnKey) || e (juce::KeyPress::spaceKey))      apriMenu();
    else if (e (juce::KeyPress::leftKey) || e (juce::KeyPress::upKey))      passo (-1);
    else if (e (juce::KeyPress::rightKey) || e (juce::KeyPress::downKey))   passo (1);
    else return false;
    return true;
}
std::unique_ptr<juce::AccessibilityHandler> BarraPreset::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::comboBox,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { apriMenu(); })
                                                                                     .addAction (juce::AccessibilityActionType::showMenu, [this] { apriMenu(); }));
}
void BarraPreset::passo (int v)
{
    mostra (v < 0 ? presets.loadPrevious() : presets.loadNext());
}

juce::PopupMenu BarraPreset::creaMenu()
{
    presets.refreshUserPresets();
    const int corrente = presets.getCurrentIndex();
    const bool personale = corrente >= PresetManager::getNumFactoryPresets();
    juce::PopupMenu m;
    const auto sottomenu = [&] (const juce::String& banco)
    {
        juce::PopupMenu s;
        bool qui = false;
        for (const int i : presets.getPresetsInBank (banco))
        {
            s.addItem (primoPreset + i, presets.getPreset (i).nome, true, i == corrente);
            qui = qui || i == corrente;
        }
        const bool vuoto = s.getNumItems() == 0;
        if (vuoto)
            s.addItem (99, "No user presets yet", false, false);
        m.addSubMenu (banco, s, true, nullptr, qui);
    };
    bool conUtente = false;
    for (const auto& b : presets.getBanks())
    {
        if (b == PresetManager::bancoPersonale)
        {
            conUtente = true;
            m.addSeparator();
        }
        sottomenu (b);
    }
    if (! conUtente)
    {
        m.addSeparator();
        sottomenu (PresetManager::bancoPersonale);
    }
    m.addSeparator();
    m.addItem (salva, "Save");
    m.addItem (salvaCome, "Save As...");
    m.addItem (rinomina, "Rename...", personale);
    m.addItem (elimina, "Delete...", personale);
    m.addSeparator();
    m.addItem (importa, "Import...");
    m.addItem (esporta, "Export...");
    return m;
}
void BarraPreset::apriMenu()
{
    juce::Component::SafePointer<BarraPreset> io (this);
    const int largo = juce::roundToInt (static_cast<float> (getWidth()));
    menuAperto = true;
    finestra.prendiTastiera();
    creaMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (getParentComponent()).withMinimumWidth (largo).withMaximumNumColumns (1),
                              [io] (int r)
                              {
                                  if (io == nullptr)
                                      return;
                                  io->menuAperto = false;
                                  io->voceVista = nullptr;
                                  io->finestra.rendiTastiera();
                                  if (r > 0)
                                      io->esegui (r);
                              });
}

void BarraPreset::esegui (int voce)
{
    juce::Component::SafePointer<BarraPreset> io (this);
    const int corrente = presets.getCurrentIndex();
    const juce::String attuale = presets.getCurrentName();
    const bool personale = corrente >= PresetManager::getNumFactoryPresets();
    if (voce >= primoPreset)
    {
        mostra (presets.loadPreset (voce - primoPreset));
        return;
    }
    switch (voce)
    {
        case salva:
            // Un preset di fabbrica non si tocca: si passa a "Save As".
            if (personale) salvaConNome (attuale, false);
            else           esegui (salvaCome);
            break;
        case salvaCome:
            chiedi ({ "Save preset as", "Name of the new user preset:", personale ? attuale : attuale + " 2", "Save", "Cancel", true, false },
                    [io] (bool si, const juce::String& t) { if (io != nullptr && si) io->salvaConNome (t, false); });
            break;
        case rinomina:
            if (personale)
                chiedi ({ "Rename preset", "New name for \"" + attuale + "\":", attuale, "Rename", "Cancel", true, false },
                        [io, corrente] (bool si, const juce::String& t) { if (io != nullptr && si) io->mostra (io->presets.renameUserPreset (corrente, t)); });
            break;
        case elimina:
            if (personale)
                chiedi ({ "Delete preset", "Move \"" + attuale + "\" to the trash?", {}, "Delete", "Cancel", false, false },
                        [io, corrente] (bool si, const juce::String&) { if (io != nullptr && si) io->mostra (io->presets.deleteUserPreset (corrente)); });
            break;
        case importa:
            scelta = std::make_unique<juce::FileChooser> ("Import a HYPNOSIS CORE preset", juce::File(), juce::String ("*") + PresetManager::estensione);
            scelta->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [io] (const juce::FileChooser& c) { if (io != nullptr && c.getResult() != juce::File()) io->importaFile (c.getResult()); });
            break;
        case esporta:
            scelta = std::make_unique<juce::FileChooser> ("Export the current settings",
                                                          juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (PresetManager::nomePulito (attuale) + PresetManager::estensione),
                                                          juce::String ("*") + PresetManager::estensione);
            scelta->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [io] (const juce::FileChooser& c) { if (io != nullptr && c.getResult() != juce::File()) io->esportaFile (c.getResult()); });
            break;
        default:
            break;
    }
}
void BarraPreset::importaFile (const juce::File& f) { mostra (presets.importPreset (f)); }
void BarraPreset::esportaFile (const juce::File& f) { mostra (presets.exportPreset (f)); }

void BarraPreset::salvaConNome (const juce::String& t, bool sovrascrivi)
{
    const auto r = presets.saveUserPreset (t, sovrascrivi);
    if (r.esito != PresetManager::Esito::esisteGia)
    {
        mostra (r);
        return;
    }
    juce::Component::SafePointer<BarraPreset> io (this);
    const juce::String n = r.nome.isNotEmpty() ? r.nome : t;
    chiedi ({ "Replace preset?", "\"" + n + "\" already exists. Replace it with the current settings?", {}, "Replace", "Cancel", false, false },
            [io, t] (bool si, const juce::String&) { if (io != nullptr && si) io->salvaConNome (t, true); });
}
void BarraPreset::mostra (const PresetManager::Risultato& r)
{
    controlla();
    if (! r.ok())
        chiedi ({ "Preset", r.messaggio.isNotEmpty() ? r.messaggio : juce::String ("The operation could not be completed."), {}, "OK", "", false, true }, [] (bool, const juce::String&) {});
}
void BarraPreset::chiedi (Riquadro::Contenuto c, std::function<void (bool, const juce::String&)> f)
{
    auto* padre = getParentComponent();
    if (padre == nullptr)
        return;
    juce::Component::SafePointer<BarraPreset> io (this);
    // Chi risponde puo' aprire subito un'altra domanda: il riquadro vecchio si toglie prima.
    auto nuovo = std::make_unique<Riquadro> (finestra, aspetto, std::move (c), [io, risposta = std::move (f)] (bool si, const juce::String& t)
    {
        if (io != nullptr)
            io->triggerAsyncUpdate();
        risposta (si, t);
    });
    auto vecchio = std::move (riquadro);
    riquadro = std::move (nuovo);
    if (vecchio != nullptr)
        juce::MessageManager::callAsync ([v = std::shared_ptr<Riquadro> (std::move (vecchio))] {});
    finestra.prendiTastiera();
    padre->addChildComponent (*riquadro);
    riquadro->posiziona();
    riquadro->toFront (false);                        // la tastiera la prende da solo il campo del nome (o il pulsante)
    riquadro->setVisible (true);
}
void BarraPreset::handleAsyncUpdate()
{
    if (riquadro != nullptr && ! riquadro->isVisible())
    {
        riquadro.reset();
        finestra.rendiTastiera();
    }
}
void BarraPreset::posizionaRiquadro()
{
    if (riquadro != nullptr)
        riquadro->posiziona();
}
} // namespace hypnosis
