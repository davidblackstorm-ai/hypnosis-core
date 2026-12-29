//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Controlli.cpp
//==============================================================================
#include "Controlli.h"

namespace hypnosis
{
using tema::Rett;
using tema::Punto;

namespace
{
constexpr float gradiInRad = juce::MathConstants<float>::pi / 180.0f;

/** Valore per i lettori di schermo, con testo e unita'. */
struct ValoreLetto : juce::AccessibilityValueInterface
{
    explicit ValoreLetto (Controllo& c) : controllo (c) {}
    bool isReadOnly() const override                         { return false; }
    double getCurrentValue() const override                  { return static_cast<double> (controllo.valore01()); }
    void setValue (double v) override                        { controllo.imposta01 (static_cast<float> (v)); }
    juce::String getCurrentValueAsString() const override    { return controllo.testoValore(); }
    void setValueAsString (const juce::String& s) override   { controllo.impostaTesto (s); }
    AccessibleValueRange getRange() const override           { return { { 0.0, 1.0 }, 0.01 }; }
    Controllo& controllo;
};
/** Pulsante o casella con stato acceso/spento. */
struct Premibile : juce::AccessibilityHandler
{
    Premibile (juce::Component& c, juce::AccessibilityRole ruolo, std::function<void()> premi, std::function<bool()> acceso)
        : juce::AccessibilityHandler (c, ruolo, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, premi)
                                                                            .addAction (juce::AccessibilityActionType::toggle, premi)),
          stato (std::move (acceso)) {}
    juce::AccessibleState getCurrentState() const override
    {
        const auto s = juce::AccessibilityHandler::getCurrentState().withCheckable();
        return stato() ? s.withChecked() : s;
    }
    std::function<bool()> stato;
};
bool eConferma (const juce::KeyPress& t) { return t.isKeyCode (juce::KeyPress::returnKey) || t.isKeyCode (juce::KeyPress::spaceKey); }

void conAlone (juce::Graphics& g, const juce::Path& p, juce::Colour c, float alone, float forza)
{
    for (const float s : { 1.0f, 0.82f, 0.64f, 0.47f, 0.31f, 0.16f })
    {
        g.setColour (c.withMultipliedAlpha (forza * 0.055f * (1.6f - s)));
        g.strokePath (p, juce::PathStrokeType (2.0f * alone * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.fillPath (p);
}
/** Lancetta (rettangolo dai bordi tondi, dal raggio "da" al raggio "a") con il suo alone a sei strati.
    La stessa geometria di un tracciato ripassato sei volte, ma calcolata a pixel: e' la voce che pesava
    di piu' con la Tension automatizzata (E021). "s" = pixel veri per punto di progetto. */
void lancetta (juce::Graphics& g, juce::Image& tela, float s, Punto c, float gradi, float da, float a, float largo,
               juce::Colour col, float alone, float forza)
{
    constexpr std::array<float, 6> strati { 1.0f, 0.82f, 0.64f, 0.47f, 0.31f, 0.16f };
    const float sn = std::sin (gradi * gradiInRad), cs = std::cos (gradi * gradiInRad);
    const float mx = 0.5f * largo, my = 0.5f * (a - da), cy = -0.5f * (a + da), raggio = 0.32f * largo;
    const Punto centro { c.x - cy * sn, c.y + cy * cs };
    const float lx = std::abs (cs) * mx + std::abs (sn) * my + alone, ly = std::abs (sn) * mx + std::abs (cs) * my + alone;
    const int x0 = static_cast<int> (std::floor ((centro.x - lx) * s)) - 1, x1 = static_cast<int> (std::ceil ((centro.x + lx) * s)) + 1;
    const int y0 = static_cast<int> (std::floor ((centro.y - ly) * s)) - 1, y1 = static_cast<int> (std::ceil ((centro.y + ly) * s)) + 1;
    const int w = x1 - x0, h = y1 - y0;
    if (tela.getWidth() < w || tela.getHeight() < h)
        tela = juce::Image (juce::Image::ARGB, juce::jmax (w, tela.getWidth()), juce::jmax (h, tela.getHeight()), false, juce::SoftwareImageType());

    std::array<float, 6> quanto {};
    for (std::size_t k = 0; k < strati.size(); ++k)
        quanto[k] = juce::jlimit (0.0f, 1.0f, col.getFloatAlpha() * forza * 0.055f * (1.6f - strati[k]));
    const float cr = col.getFloatRed(), cg = col.getFloatGreen(), cb = col.getFloatBlue(), pieno = col.getFloatAlpha(), passo = 1.0f / s;
    const float lontano = raggio + alone + passo;
    {
        juce::Image::BitmapData dati (tela, 0, 0, w, h, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            auto* riga = reinterpret_cast<juce::PixelARGB*> (dati.getLinePointer (y));
            const float dy = (static_cast<float> (y0 + y) + 0.5f) * passo - c.y;
            for (int x = 0; x < w; ++x)
            {
                const float dx = (static_cast<float> (x0 + x) + 0.5f) * passo - c.x;
                const float u = dx * cs + dy * sn, v = dy * cs - dx * sn;      // nel riferimento della lancetta
                const float qx = std::abs (u) - (mx - raggio), qy = std::abs (v - cy) - (my - raggio);
                if (std::max (qx, qy) > lontano)                               // quasi tutto il riquadro: trasparente
                {
                    riga[x].setARGB (0, 0, 0, 0);
                    continue;
                }
                const float ex = std::max (qx, 0.0f), ey = std::max (qy, 0.0f);
                const float d = std::sqrt (ex * ex + ey * ey) + std::min (std::max (qx, qy), 0.0f) - raggio;
                float resto = 1.0f;                                            // quanto si vede ancora il fondo
                if (const float fuori = std::abs (d); fuori < alone + passo)
                    for (std::size_t k = 0; k < strati.size(); ++k)
                        resto *= 1.0f - quanto[k] * juce::jlimit (0.0f, 1.0f, (alone * strati[k] - fuori) * s + 0.5f);
                const float dentro = pieno * juce::jlimit (0.0f, 1.0f, 0.5f - d * s);
                const float copre = 1.0f - resto * (1.0f - dentro), a8 = 255.0f * copre;
                riga[x].setARGB (static_cast<juce::uint8> (a8 + 0.5f), static_cast<juce::uint8> (cr * a8 + 0.5f),
                                 static_cast<juce::uint8> (cg * a8 + 0.5f), static_cast<juce::uint8> (cb * a8 + 0.5f));
            }
        }
    }
    tema::posa (g, tela.getClippedImage ({ 0, 0, w, h }), { x0, y0 }, s);
}
} // namespace

//--- Pezzo ------------------------------------------------------------------------------
Pezzo::Pezzo (Finestra& f, Rett a) : finestra (f), area (a) {}

void Pezzo::posiziona() { setBounds ((area * finestra.scala()).getSmallestIntegerContainer()); }

Punto Pezzo::inProgetto (juce::Point<float> p) const
{
    return (p + getPosition().toFloat()) / finestra.scala();
}
void Pezzo::rinfresca (Rett zona)
{
    repaint (((zona * finestra.scala()).getSmallestIntegerContainer() - getPosition()).expanded (1));
}
void Pezzo::paint (juce::Graphics& g)
{
    const float k = finestra.scala(), fisica = g.getInternalContext().getPhysicalPixelScaleFactor() * k;
    g.addTransform (juce::AffineTransform::scale (k).translated (-getPosition().toFloat()));
    disegna (g, fisica);
}

//--- Controllo ---------------------------------------------------------------------------
Controllo::Controllo (Finestra& f, std::size_t i, Rett a)
    : Pezzo (f, a), indice (i), parametro (*f.motore().apvts.getParameter (par::voci[i].id)),
      legame (parametro, [this] (float) { cambiato(); if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged); })
{
    setComponentID (par::voci[i].id);
    setTitle (par::voci[i].nome);
    setWantsKeyboardFocus (true);
    // Il mouse non ruba la tastiera: la barra spaziatrice deve continuare a far partire la DAW.
    setMouseClickGrabsKeyboardFocus (false);
}
juce::String Controllo::testoValore() const
{
    const auto& v = par::voci[indice];
    if (v.tipo == par::Tipo::interruttore || v.tipo == par::Tipo::scelta)
        return parametro.getCurrentValueAsText();
    return par::testo (v.tipo, parametro.convertFrom0to1 (valore01())).replace (" %", "%");
}
void Controllo::imposta01 (float v)       { legame.setValueAsCompleteGesture (parametro.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, v))); }
void Controllo::impostaTesto (const juce::String& s)
{
    if (s.containsAnyOf ("0123456789"))
        imposta01 (parametro.getValueForText (s));
}
void Controllo::iniziaGesto()             { if (! gesto) { gesto = true;  legame.beginGesture(); } }
void Controllo::durante01 (float v)       { legame.setValueAsPartOfGesture (parametro.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, v))); }
void Controllo::finisciGesto()            { if (gesto)   { gesto = false; legame.endGesture(); } }

void Controllo::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        finestra.menuParametro (parametro, *this, e.getPosition());
}
void Controllo::segnaFuoco (juce::Graphics& g, Rett r, float raggio)
{
    if (! hasKeyboardFocus (false))
        return;
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.drawRoundedRectangle (r, raggio, 1.2f);
}

//--- Continuo -----------------------------------------------------------------------------
void Continuo::mouseDown (const juce::MouseEvent& e)
{
    Controllo::mouseDown (e);
    trascina = false;
    if (e.mods.isPopupMenu())
        return;
    trascina = true;
    ultimo = e.position;
}
void Continuo::mouseDrag (const juce::MouseEvent& e)
{
    if (! trascina)
        return;
    // Somma di piccoli passi: Shift si puo' premere e lasciare a meta' corsa senza salti.
    const auto d = (e.position - ultimo) / finestra.scala();
    ultimo = e.position;
    if (d.isOrigin())
        return;
    iniziaGesto();
    durante01 (valore01() + spostamento (d) * (e.mods.isShiftDown() ? 0.1f : 1.0f));
}
void Continuo::mouseUp (const juce::MouseEvent& e)
{
    finisciGesto();
    const bool clic = trascina && ! e.mouseWasDraggedSinceMouseDown() && e.getNumberOfClicks() == 1;
    trascina = false;
    if (clic && zonaTesto().contains (inProgetto (e.position)))
        apriTesto();
}
void Continuo::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && ! zonaTesto().contains (inProgetto (e.position)))
        tornaIniziale();
}
void Continuo::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (trascina || w.isInertial)
        return;
    const float d = (std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (std::abs (d) > 0.0f)
        imposta01 (valore01() + juce::jlimit (-0.08f, 0.08f, d * 0.1f) * (e.mods.isShiftDown() ? 0.1f : 1.0f));
}
bool Continuo::keyPressed (const juce::KeyPress& t)
{
    if (isCurrentlyBlockedByAnotherModalComponent())  // frecce orizzontali di un menu aperto: vedi BarraPreset
        return false;
    const float passo = t.getModifiers().isShiftDown() ? 0.001f : 0.01f;
    const auto e = [&t] (int codice) { return t.getKeyCode() == codice; };
    if (e (juce::KeyPress::upKey) || e (juce::KeyPress::rightKey))        imposta01 (valore01() + passo);
    else if (e (juce::KeyPress::downKey) || e (juce::KeyPress::leftKey))  imposta01 (valore01() - passo);
    else if (e (juce::KeyPress::pageUpKey))                               imposta01 (valore01() + 0.1f);
    else if (e (juce::KeyPress::pageDownKey))                             imposta01 (valore01() - 0.1f);
    else if (e (juce::KeyPress::homeKey))                                 imposta01 (0.0f);
    else if (e (juce::KeyPress::endKey))                                  imposta01 (1.0f);
    else if (e (juce::KeyPress::deleteKey) || e (juce::KeyPress::backspaceKey)) tornaIniziale();
    else if (e (juce::KeyPress::returnKey))                               apriTesto();
    else return false;
    return true;
}
void Continuo::apriTesto()
{
    finestra.scriviValore (*this, zonaTesto(), testoValore(), [this] (const juce::String& s) { impostaTesto (s); });
}
std::unique_ptr<juce::AccessibilityHandler> Continuo::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<ValoreLetto> (*this) });
}

//--- Manopola --------------------------------------------------------------------------------
namespace
{
Rett areaManopola (Punto c, const tema::Forma& f, float yValore)
{
    const float r = f.arco + f.spessoreArco + f.alone;
    return Rett (2.0f * r, 2.0f * r).withCentre (c).getUnion (Rett (90.0f, 20.0f).withCentre ({ c.x, yValore }));
}
}
Manopola::Manopola (Finestra& f, std::size_t i, Punto c, const tema::Forma& fo, float yValore, float pt, bool a)
    : Continuo (f, i, areaManopola (c, fo, yValore)), centro (c), forma (fo),
      testo (Rett (90.0f, pt > 20.0f ? 28.0f : 20.0f).withCentre ({ c.x, yValore })), punti (pt), conArco (a), eGrande (&fo == &tema::grande)
{
    gradiVisti = tema::gradi (valore01());
}
bool Manopola::hitTest (int x, int y)
{
    const auto p = inProgetto (juce::Point<int> (x, y).toFloat());
    return p.getDistanceFrom (centro) <= forma.taccaA || testo.contains (p);
}
void Manopola::mouseMove (const juce::MouseEvent& e)
{
    const bool s = testo.contains (inProgetto (e.position));
    if (s != sopraTesto)
    {
        sopraTesto = s;
        setMouseCursor (s ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor);
        rinfresca (testo);
    }
}
void Manopola::mouseExit (const juce::MouseEvent&)
{
    if (sopraTesto)
    {
        sopraTesto = false;
        rinfresca (testo);
    }
}
void Manopola::setRiduzione (float r)
{
    r = juce::jlimit (0.0f, 1.0f, r);
    // Un terzo di punto lungo l'arco: sotto non si vedrebbe la differenza.
    if (std::abs (r - riduzione) < 0.002f && (r > 0.0f || riduzione <= 0.0f))
        return;
    const float prima = std::exchange (riduzione, r);
    rinfrescaArco (tema::gradi (prima), tema::gradi (r), 3.0f);
}
/** Ridisegna solo il tratto d'arco fra due angoli. */
void Manopola::rinfrescaArco (float da, float a, float largo)
{
    if (da > a) std::swap (da, a);
    const auto punto = [this] (float gr, float r) { return Punto { centro.x + r * std::sin (gr * gradiInRad), centro.y - r * std::cos (gr * gradiInRad) }; };
    // Grandezza mai nulla: JUCE scarta dalle unioni i rettangoli vuoti e un pezzo d'arco non verrebbe ridisegnato.
    auto z = Rett (1.0f, 1.0f).withCentre (punto (da, forma.arco)).getUnion (Rett (1.0f, 1.0f).withCentre (punto (a, forma.arco)));
    for (const float asse : { -90.0f, 0.0f, 90.0f })
        if (asse > da && asse < a)
            z = z.getUnion (Rett (1.0f, 1.0f).withCentre (punto (asse, forma.arco)));
    rinfresca (z.expanded (largo));
}
void Manopola::cambiato()
{
    const float gr = tema::gradi (valore01()), prima = std::exchange (gradiVisti, gr);
    if (conArco)
        rinfrescaArco (prima, gr, forma.spessoreArco + forma.alone + 1.0f);
    for (const float g : { prima, gr })
    {
        const float s = std::sin (g * gradiInRad), c = -std::cos (g * gradiInRad);
        rinfresca (Rett (Punto { centro.x + forma.lancettaDa * s, centro.y + forma.lancettaDa * c }, Punto { centro.x + forma.spiaA * s, centro.y + forma.spiaA * c }).expanded (eGrande ? 11.0f : 7.0f));
    }
    if (auto t = testoValore(); t != testoVisto)
    {
        testoVisto = std::move (t);
        rinfresca (testo.expanded (2.0f));
    }
}
void Manopola::disegna (juce::Graphics& g, float fisica)
{
    const float gr = tema::gradi (valore01()), vita = finestra.attivo() ? 1.0f : 0.38f;
    if (conArco)
    {
        arco.prepara (forma, centro, fisica, eGrande);
        const float raggio = forma.arco + forma.spessoreArco + forma.alone;
        arco.disegna (g, centro, raggio + 2.0f, -tema::corsa, gr, vita);
        if (eGrande && valore01() > 0.002f)       // inizio tondo, come nel disegno approvato
        {
            const Punto p { centro.x - forma.arco * std::sin (tema::corsa * gradiInRad), centro.y - forma.arco * std::cos (tema::corsa * gradiInRad) };
            g.setColour (tema::luce.withAlpha (vita));
            g.fillEllipse (Rett (forma.spessoreArco, forma.spessoreArco).withCentre (p));
        }
    }
    if (riduzione > 0.002f)
    {
        juce::Path p;
        p.addCentredArc (centro.x, centro.y, forma.arco, forma.arco, 0.0f, -tema::corsa * gradiInRad, tema::gradi (riduzione) * gradiInRad, true);
        g.setColour (tema::rosso.withAlpha (0.92f * vita));
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }
    const float sn = std::sin (gr * gradiInRad), cs = -std::cos (gr * gradiInRad);
    const Rett ago = Rett (Punto { centro.x + forma.lancettaDa * sn, centro.y + forma.lancettaDa * cs }, Punto { centro.x + forma.spiaA * sn, centro.y + forma.spiaA * cs }).expanded (eGrande ? 10.0f : 6.0f);
    if (g.clipRegionIntersects (ago.getSmallestIntegerContainer()))
    {
        lancetta (g, telaLancetta, fisica, centro, gr, forma.spiaDa, forma.spiaA, forma.spiaLarga, tema::rosso.withMultipliedAlpha (vita), eGrande ? 6.0f : 3.6f, 1.25f);
        lancetta (g, telaLancetta, fisica, centro, gr, forma.lancettaDa, forma.lancettaA, forma.lancettaLarga, tema::luce.withMultipliedAlpha (0.35f + 0.65f * vita), eGrande ? 4.5f : 1.8f, 0.8f);
    }
    if (hasKeyboardFocus (false))
    {
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawEllipse (Rett (2.0f * forma.ghiera, 2.0f * forma.ghiera).withCentre (centro), 1.3f);
    }
    if (! g.clipRegionIntersects (testo.getSmallestIntegerContainer()))
        return;
    const auto f = tema::carattere (punti, eGrande);
    tema::scrivi (g, testoValore(), testo, f, sopraTesto ? juce::Colours::white : eGrande ? juce::Colour (0xffdcdee0) : tema::chiaro);
}

//--- Cursore -------------------------------------------------------------------------------------
Cursore::Cursore (Finestra& f, std::size_t i, Rett b, float yn, const char* n)
    : Continuo (f, i, Rett { b.getX() - 9.0f, yn - 10.0f, b.getWidth() + 18.0f, b.getCentreY() + 14.0f - yn + 10.0f }), binario (b), yNome (yn), nome (n)
{
}
void Cursore::disegna (juce::Graphics& g, float)
{
    const float vita = finestra.attivo() ? 1.0f : 0.5f, y = binario.getCentreY();
    const float x = binario.getX() + 8.0f + valore01() * (binario.getWidth() - 16.0f);
    // Binario incassato.
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawRoundedRectangle (binario.translated (0.0f, 0.8f), 3.4f, 1.0f);
    g.setColour (juce::Colour (0xff0a0b0d));
    g.fillRoundedRectangle (binario, 3.4f);
    const auto pieno = binario.reduced (1.2f).withRight (x);
    g.setGradientFill ({ juce::Colour (0xff9a9da1).withMultipliedAlpha (vita), 0.0f, pieno.getY(), juce::Colour (0xff66696e).withMultipliedAlpha (vita), 0.0f, pieno.getBottom(), false });
    g.fillRoundedRectangle (pieno, 2.4f);
    // Pomello.
    const Punto c { x, y };
    g.setColour (juce::Colours::black.withAlpha (0.42f));
    g.fillEllipse (Rett (18.6f, 18.6f).withCentre (c.translated (0.0f, 1.8f)));
    g.setColour (juce::Colour (0xff101114));
    g.fillEllipse (Rett (17.4f, 17.4f).withCentre (c));
    g.setGradientFill ({ juce::Colour (0xff85888c), x, y - 8.0f, juce::Colour (0xff303237), x, y + 8.0f, false });
    g.fillEllipse (Rett (15.6f, 15.6f).withCentre (c));
    g.setGradientFill ({ juce::Colour (0xff55585d), x, y - 7.0f, juce::Colour (0xff34363b), x, y + 7.0f, false });
    g.fillEllipse (Rett (13.4f, 13.4f).withCentre (c));
    g.setColour (juce::Colour (0xffc3c6c9));
    g.fillRoundedRectangle (Rett (1.9f, 11.0f).withCentre (c), 0.9f);
    // Il nome lascia il posto al valore quando serve leggerlo.
    const bool valore = sopra || isMouseButtonDown() || hasKeyboardFocus (false);
    tema::scrivi (g, valore ? testoValore() : nome, zonaTesto(), tema::carattere (tema::carattereMinimo, false), valore ? juce::Colours::white : tema::tenue.brighter (0.1f));
    segnaFuoco (g, binario.expanded (7.0f, 7.0f), 8.0f);
}

//--- Tasto ------------------------------------------------------------------------------------------
Tasto::Tasto (Finestra& f, std::size_t i, Rett a, Stile s, const char* t) : Controllo (f, i, a), stile (s), scritta (t) {}

void Tasto::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && getLocalBounds().toFloat().contains (e.position))
        cambia();
}
bool Tasto::keyPressed (const juce::KeyPress& t)
{
    if (! eConferma (t))
        return false;
    cambia();
    return true;
}
std::unique_ptr<juce::AccessibilityHandler> Tasto::createAccessibilityHandler()
{
    return std::make_unique<Premibile> (*this, juce::AccessibilityRole::toggleButton, [this] { cambia(); }, [this] { return acceso(); });
}
void Tasto::disegna (juce::Graphics& g, float)
{
    const bool su = acceso();
    const float vita = finestra.attivo() || stile == Stile::ab ? 1.0f : 0.6f;
    const auto a = getArea();
    const auto scura = juce::Colour (0xff16181b);

    const auto pulsante = [&g, this] (Rett r, bool lit)
    {
        g.setColour (juce::Colour (0xff0f1013));
        g.drawRoundedRectangle (r.expanded (0.7f), 4.8f, 1.6f);
        if (lit)
            g.setGradientFill ({ juce::Colour (0xffe9ecef), 0.0f, r.getY(), juce::Colour (0xffb9bec4), 0.0f, r.getBottom(), false });
        else
            g.setGradientFill ({ juce::Colour (sopra ? 0xff50545a : 0xff44474d), 0.0f, r.getY(), juce::Colour (sopra ? 0xff3f4248 : 0xff33363b), 0.0f, r.getBottom(), false });
        g.fillRoundedRectangle (r, 4.2f);
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.6f : 0.17f));
        g.drawRoundedRectangle (r.reduced (0.6f), 3.8f, 0.9f);
    };

    switch (stile)
    {
        case Stile::levetta:
        {
            const Rett p { a.getX() + 1.0f, a.getCentreY() - 7.8f, 29.0f, 15.6f };
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (p.translated (0.0f, 0.9f), 7.8f, 1.0f);
            g.setColour (juce::Colour (0xff0b0c0e));
            g.fillRoundedRectangle (p, 7.8f);
            g.setColour (su ? juce::Colour (0xff7e868d).withMultipliedAlpha (vita) : juce::Colour (0xff24262a));
            g.fillRoundedRectangle (p.reduced (1.7f), 6.1f);
            const Punto c { su ? p.getRight() - 7.8f : p.getX() + 7.8f, p.getCentreY() };
            if (su)
                conAlone (g, [c] { juce::Path q; q.addEllipse (Rett (11.0f, 11.0f).withCentre (c)); return q; }(), tema::luce.withMultipliedAlpha (vita), 3.0f, 0.8f);
            g.setGradientFill ({ juce::Colour (su ? 0xfffafcfd : 0xff8d9094), c.x, c.y - 6.0f, juce::Colour (su ? 0xffc8d0d6 : 0xff55585d), c.x, c.y + 6.0f, false });
            g.fillEllipse (Rett (12.2f, 12.2f).withCentre (c));
            if (scritta.isNotEmpty())
                tema::scrivi (g, scritta, a.withTrimmedLeft (36.0f), tema::carattere (tema::carattereMinimo, false),
                              su || sopra ? tema::bianco : tema::tenue.brighter (0.1f), juce::Justification::centredLeft);
            segnaFuoco (g, p.expanded (2.5f), 10.0f);
            break;
        }
        case Stile::pulsante:
            pulsante (a.reduced (1.6f), su);
            tema::scrivi (g, scritta, a, tema::carattere (tema::carattereMinimo, su), su ? scura : juce::Colour (0xffdcdee1));
            segnaFuoco (g, a.reduced (0.6f), 5.0f);
            break;

        case Stile::ab:
        {
            // A = plugin, B = originale (parametro bypass acceso). La meta' in uso e' sempre illuminata.
            const auto r = a.reduced (1.6f);
            pulsante (r, false);
            const auto sinistra = r.withWidth (0.5f * r.getWidth()), destra = r.withTrimmedLeft (0.5f * r.getWidth());
            const auto scelta = (su ? destra : sinistra).reduced (1.6f);
            const auto alto = su ? tema::rosso.brighter (0.15f) : juce::Colour (0xfff1f3f5), basso = su ? juce::Colour (0xffe03c36) : juce::Colour (0xffbfc5cb);
            juce::Path q;
            q.addRoundedRectangle (scelta, 3.0f);
            conAlone (g, q, alto, 3.0f, 0.5f);
            g.setGradientFill ({ alto, 0.0f, scelta.getY(), basso, 0.0f, scelta.getBottom(), false });
            g.fillPath (q);
            const auto f = tema::carattere (tema::carattereMinimo, true);
            tema::scrivi (g, "A", sinistra, f, su ? juce::Colour (0xffd3d6da) : scura);
            tema::scrivi (g, "B", destra, f, su ? juce::Colour (0xff160605) : juce::Colour (0xffd3d6da));
            segnaFuoco (g, a.reduced (0.6f), 5.0f);
            break;
        }
        case Stile::lucchetto:
        {
            const auto c = (su ? tema::bianco : tema::tenue).withMultipliedAlpha (vita);
            const float x = a.getX() + 3.0f, y = a.getCentreY();
            g.setColour (c);
            g.drawRoundedRectangle ({ x, y - 2.2f, 11.2f, 9.2f }, 1.6f, 1.25f);
            juce::Path arcoSu;                       // aperto quando il blocco e' spento
            const float dx = su ? 0.0f : 6.6f;
            arcoSu.startNewSubPath (x + 2.6f + dx, y - (su ? 2.2f : 3.6f));
            arcoSu.lineTo (x + 2.6f + dx, y - 4.4f);
            arcoSu.addArc (x + 2.6f + dx, y - 7.6f, 6.0f, 6.4f, -90.0f * gradiInRad, 90.0f * gradiInRad);
            arcoSu.lineTo (x + 8.6f + dx, y - 2.2f);
            if (! su)
                arcoSu.applyTransform (juce::AffineTransform::translation (-0.4f, -0.4f));
            g.strokePath (arcoSu, juce::PathStrokeType (1.25f));
            g.fillEllipse (Rett (2.4f, 2.4f).withCentre ({ x + 5.6f, y + 1.6f }));
            g.fillRect (Rett { x + 5.1f, y + 1.8f, 1.0f, 2.8f });
            tema::scrivi (g, scritta, a.withTrimmedLeft (22.6f), tema::carattere (tema::carattereMinimo, false), sopra ? juce::Colours::white : su ? tema::bianco : tema::tenue.brighter (0.1f), juce::Justification::centredLeft);
            segnaFuoco (g, a, 5.0f);
            break;
        }
        case Stile::sincronia:
        {
            // Il disegno approvato, con un compito vero: onda = libero, barra = a tempo.
            const float x = a.getX() + 1.0f, y = a.getCentreY();
            const auto linea = tema::tenue.withAlpha (0.75f);
            const auto onda = su ? tema::tenue.withAlpha (0.8f) : juce::Colours::white, barra = su ? juce::Colour (0xffe3e6e9) : juce::Colour (0xff6c6f74);
            g.setColour (linea);
            for (const auto& [da, l] : { std::pair<float, float> { 0.0f, 5.5f }, { 13.5f, 5.0f }, { 21.0f, 4.0f }, { 28.5f, 5.0f }, { 40.5f, 5.0f } })
                g.fillRect (Rett { x + da, y - 0.6f, l, 1.2f });
            juce::Path p;
            p.startNewSubPath (x + 5.5f, y);
            p.quadraticTo (x + 7.8f, y - 9.2f, x + 9.5f, y - 7.2f);
            p.quadraticTo (x + 12.0f, y - 3.0f, x + 13.3f, y);
            p.quadraticTo (x + 11.8f, y + 8.2f, x + 9.5f, y + 7.4f);
            p.quadraticTo (x + 7.0f, y + 6.0f, x + 5.5f, y);
            p.closeSubPath();
            g.setColour (onda.withMultipliedAlpha (vita));
            g.strokePath (p, juce::PathStrokeType (1.2f));
            juce::Path b;
            b.addRoundedRectangle (x + 34.5f, y - 7.0f, 5.4f, 14.0f, 1.3f);
            if (su) conAlone (g, b, barra.withMultipliedAlpha (vita), 2.4f, 0.6f);
            else  { g.setColour (barra); g.fillPath (b); }
            tema::scrivi (g, scritta, a.withTrimmedLeft (50.5f), tema::carattere (tema::carattereMinimo, false), sopra ? juce::Colours::white : su ? tema::bianco : tema::tenue, juce::Justification::centredLeft);
            segnaFuoco (g, a, 5.0f);
            break;
        }
    }
}

//--- VoceScelta ------------------------------------------------------------------------------------------
VoceScelta::VoceScelta (Finestra& f, std::size_t i, int q, Rett a, const char* t) : Controllo (f, i, a), quale (q), scritta (t)
{
    setComponentID (juce::String (par::voci[i].id) + "." + juce::String (q));
    setTitle (juce::String (par::voci[i].nome) + " " + scritta);
}
void VoceScelta::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && getLocalBounds().toFloat().contains (e.position))
        scegli();
}
bool VoceScelta::keyPressed (const juce::KeyPress& t)
{
    if (! eConferma (t))
        return false;
    scegli();
    return true;
}
std::unique_ptr<juce::AccessibilityHandler> VoceScelta::createAccessibilityHandler()
{
    return std::make_unique<Premibile> (*this, juce::AccessibilityRole::radioButton, [this] { scegli(); }, [this] { return scelta(); });
}
void VoceScelta::disegna (juce::Graphics& g, float)
{
    const bool si = scelta(), cavita = finestra.motore().apvts.getRawParameterValue (par::voci[par::cavityOn].id)->load() > 0.5f;
    const auto a = getArea();
    const auto f = tema::carattere (tema::carattereMinimo, si);
    tema::scrivi (g, scritta, a, f, sopra ? juce::Colours::white : si ? tema::bianco : juce::Colour (0xffb3b6ba));
    if (si)
    {
        const float l = tema::larghezzaTesto (f, scritta);
        juce::Path p;
        p.addRoundedRectangle (Rett (l, 1.6f).withCentre ({ a.getCentreX(), a.getBottom() - 1.6f }), 0.8f);
        if (cavita && finestra.attivo()) conAlone (g, p, tema::rosso, 2.4f, 0.8f);
        else { g.setColour (juce::Colour (0xff777a7f)); g.fillPath (p); }
    }
    segnaFuoco (g, a, 4.0f);
}

//--- SceltaChiave -------------------------------------------------------------------------------------------
SceltaChiave::SceltaChiave (Finestra& f, Rett a) : Controllo (f, par::scSource, a) {}

juce::PopupMenu SceltaChiave::creaMenu() const
{
    juce::PopupMenu m;
    m.addSectionHeader ("DUCKING KEY");
    const char* nomi[] { "Auto (sidechain when it has signal)", "Internal (kick from the main input)", "External (sidechain only)" };
    for (int i = 0; i < 3; ++i)
        m.addItem (i + 1, nomi[i], true, scelta() == i);
    return m;
}
void SceltaChiave::apriMenu()
{
    juce::Component::SafePointer<SceltaChiave> io (this);
    finestra.prendiTastiera();
    creaMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (getParentComponent()), [io] (int r)
    {
        if (io == nullptr)
            return;
        io->finestra.rendiTastiera();
        if (r > 0)
            io->scegli (r - 1);
    });
}
void SceltaChiave::setSegnale (bool s)
{
    if (s != segnale)
    {
        segnale = s;
        repaint();
    }
}
void SceltaChiave::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && getLocalBounds().toFloat().contains (e.position))
        apriMenu();
}
bool SceltaChiave::keyPressed (const juce::KeyPress& t)
{
    if (isCurrentlyBlockedByAnotherModalComponent())  // frecce orizzontali di un menu aperto: vedi BarraPreset
        return false;
    const auto e = [&t] (int c) { return t.getKeyCode() == c; };
    if (eConferma (t))                                                    apriMenu();
    else if (e (juce::KeyPress::upKey) || e (juce::KeyPress::leftKey))    scegli (juce::jmax (0, scelta() - 1));
    else if (e (juce::KeyPress::downKey) || e (juce::KeyPress::rightKey)) scegli (juce::jmin (2, scelta() + 1));
    else return false;
    return true;
}
std::unique_ptr<juce::AccessibilityHandler> SceltaChiave::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::comboBox,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { apriMenu(); })
                                                                                     .addAction (juce::AccessibilityActionType::showMenu, [this] { apriMenu(); }),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<ValoreLetto> (*this) });
}
void SceltaChiave::disegna (juce::Graphics& g, float)
{
    const auto a = getArea().reduced (1.0f);
    g.setColour (juce::Colours::white.withAlpha (sopra ? 0.3f : 0.14f));
    g.drawRoundedRectangle (a, 4.0f, 1.0f);
    g.setColour (juce::Colour (0xff121316).withAlpha (0.75f));
    g.fillRoundedRectangle (a.reduced (0.7f), 3.6f);
    const Punto c { a.getX() + 10.0f, a.getCentreY() };
    juce::Path p;
    p.addEllipse (Rett (6.0f, 6.0f).withCentre (c));
    if (segnale) conAlone (g, p, tema::rosso, 3.0f, 1.2f);
    else       { g.setColour (juce::Colour (0xff4b4e53)); g.fillPath (p); }
    const char* nomi[] { "SC AUTO", "SC INTERNAL", "SC EXTERNAL" };
    tema::scrivi (g, nomi[juce::jlimit (0, 2, scelta())], a.withTrimmedLeft (18.0f).withTrimmedRight (13.0f), tema::carattere (tema::carattereMinimo, false),
                  sopra ? juce::Colours::white : tema::chiaro);
    juce::Path v;
    v.addTriangle (a.getRight() - 11.0f, c.y - 1.8f, a.getRight() - 5.0f, c.y - 1.8f, a.getRight() - 8.0f, c.y + 2.2f);
    g.setColour (tema::tenue);
    g.fillPath (v);
    segnaFuoco (g, a, 4.0f);
}
} // namespace hypnosis
