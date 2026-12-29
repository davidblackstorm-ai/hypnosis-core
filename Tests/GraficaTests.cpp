//==============================================================================
//  HYPNOSIS CORE - prove della finestra. Programma da console: la finestra vera del plugin vive dentro
//  una "finestra finta" in memoria (Lastra), che riceve mouse e tastiera e disegna con lo stesso motore
//  software usato dal plugin. Sullo schermo non compare niente. Niente rete o registro di sistema.
//  File scritti: solo in build/tmp/prova_grafica, tolti uno per uno.
//    --foto <cartella>   salva soltanto le immagini (100 %, 200 %, menu, riquadro) nella cartella indicata
//==============================================================================
#include "../Source/PluginEditor.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
 #include <psapi.h>
#elif JUCE_MAC
 #include <mach/mach.h>
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace
{
using namespace hypnosis;
using Segnale = std::vector<float>;
using tema::Punto;
using tema::Rett;

//--- LIMITI, dichiarati prima delle misure ----------------------------------------------
namespace limiti
{
constexpr double contrasto = 4.5;                // WCAG AA per testo normale
constexpr float scritte = 16.0f, scritteRidotte = 12.0f;  // pixel veri: al 100 % e alla finestra piu' piccola
constexpr int fondoLiscio = 14;                  // su 255: salto massimo fra pixel vicini dietro una scritta (tacche e bordi ne fanno 25 e piu')
constexpr double spettroDb = 0.3, spettroHz = 0.01;       // dB e frazione della frequenza (piu' mezza colonna)
constexpr double livelloDb = 0.15;
constexpr double filtroDb = 0.8;
constexpr double cpu100 = 5.0;                   // % di un core, finestra aperta con audio, anche con la Tension automatizzata (E021)
constexpr double cpuFerma = 0.3;                 // % di un core, niente audio
constexpr int livelli = 4;                       // su 255, fra disegno a pezzi e disegno completo
/** Tempi della regola del ritmo, in quadri: quelli del codice prima di E031, che non devono cambiare. */
namespace tempi { constexpr int a30 = 83, a60 = 168, forte30 = 56, forte20 = 46, ritorno30 = 135, ritorno60 = 151; }
constexpr double perditaKB = 64.0;               // KB per apertura, dopo le prime
}

int superate = 0, fallite = 0;
void titolo (const char* t) { std::printf ("\n== %s\n", t); }
void prova (bool ok, const char* formato, ...)
{
    std::printf (ok ? "ok       " : "FALLITA  ");
    va_list a;
    va_start (a, formato);
    std::vprintf (formato, a);
    va_end (a);
    std::printf ("\n");
    ++(ok ? superate : fallite);
}
double dB (double v) { return 20.0 * std::log10 (std::max (std::abs (v), 1.0e-15)); }

//--- finestra finta -----------------------------------------------------------------------
class Lastra : public juce::ComponentPeer
{
public:
    explicit Lastra (juce::Component& c) : juce::ComponentPeer (c, 0) {}
    void* getNativeHandle() const override { return nullptr; }
    void setVisible (bool) override {}
    void setTitle (const juce::String&) override {}
    void setBounds (const juce::Rectangle<int>& b, bool) override { limiti = b.withZeroOrigin(); handleMovedOrResized(); tela = {}; }
    juce::Rectangle<int> getBounds() const override { return limiti; }
    juce::Point<float> localToGlobal (juce::Point<float> p) override { return p; }
    juce::Point<float> globalToLocal (juce::Point<float> p) override { return p; }
    void setMinimised (bool m) override { ridotta = m; }
    bool isMinimised() const override { return ridotta; }
    bool isShowing() const override { return ! ridotta; }
    void setFullScreen (bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon (const juce::Image&) override {}
    bool contains (juce::Point<int> p, bool) const override { return limiti.contains (p); }
    OptionalBorderSize getFrameSizeIfPresent() const override { return OptionalBorderSize { juce::BorderSize<int>() }; }
    juce::BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop (bool) override { return true; }
    void toFront (bool) override {}
    void toBehind (juce::ComponentPeer*) override {}
    bool isFocused() const override { return fuoco; }
    void grabFocus() override { if (! fuoco) { fuoco = true; handleFocusGain(); } }
    void repaint (const juce::Rectangle<int>& r) override { sporche.add (r); }
    void performAnyPendingRepaintsNow() override {}
    void setAlpha (float) override {}
    juce::StringArray getAvailableRenderingEngines() override { return { "Software Renderer" }; }
    void textInputRequired (juce::Point<int>, juce::TextInputTarget&) override {}

    /** Ridisegna solo le zone sporche, come fa Windows. dpi = scala dello schermo. */
    long dipingi()
    {
        const int w = juce::roundToInt (std::ceil (limiti.getWidth() * dpi)), h = juce::roundToInt (std::ceil (limiti.getHeight() * dpi));
        if (tela.getWidth() != w || tela.getHeight() != h)
        {
            tela = juce::Image (juce::Image::RGB, w, h, true, juce::SoftwareImageType());
            sporche.add (limiti);
        }
        juce::RectangleList<int> zone;
        for (const auto& r : sporche)
            zone.add ((r.toFloat() * static_cast<float> (dpi)).getSmallestIntegerContainer().getIntersection (tela.getBounds()));
        sporche.clear();
        if (zone.isEmpty())
            return 0;
        long pixel = 0;
        for (const auto& r : zone)
            pixel += static_cast<long> (r.getWidth()) * r.getHeight();
        juce::LowLevelGraphicsSoftwareRenderer g (tela, {}, zone);
        g.addTransform (juce::AffineTransform::scale (static_cast<float> (dpi)));
        handlePaint (g);
        return pixel;
    }
    void quadro (double t) { callVBlankListeners (t); }

    juce::Rectangle<int> limiti;
    juce::RectangleList<int> sporche;
    juce::Image tela;
    double dpi = 1.0;
    bool fuoco = false, ridotta = false;
};

struct Palco : juce::Component
{
    juce::ComponentPeer* createNewPeer (int, void*) override { return new Lastra (*this); }
};

struct Testina : juce::AudioPlayHead
{
    bool conBpm = true;
    double bpm = 138.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        if (conBpm) p.setBpm (bpm);
        p.setIsPlaying (true);
        return p;
    }
};

juce::File cartellaProva() { return juce::File::getCurrentWorkingDirectory().getChildFile ("build/tmp/prova_grafica"); }
int attesePerse = 0;                               // le prossime attese a vuoto, come sul Mac occupato
/** Sul Mac, se il computer e' occupato e il tempo scade prima del primo giro, JUCE torna SENZA consegnare messaggi; su Windows li consegna sempre tutti (E036). */
void aspetta (int ms)
{
    if (attesePerse > 0) { --attesePerse; return; }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}
/** Fa girare i messaggi per almeno ms, e in ogni caso finche' tutti quelli gia' in coda sono stati consegnati.
    La coda e' in ordine: quando arriva il segnaposto, tutto cio' che era prima e' arrivato. Tre volte, perche' un messaggio puo' metterne in coda un altro. */
void gira (int ms = 5)
{
    aspetta (ms);
    for (int giro = 0; giro < 3; ++giro)
    {
        const auto arrivato = std::make_shared<bool> (false);
        juce::MessageManager::callAsync ([arrivato] { *arrivato = true; });
        const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds (20);
        while (! *arrivato && std::chrono::steady_clock::now() < limite)
            aspetta (2);
        if (! *arrivato)
        {
            prova (false, "i messaggi in coda non arrivano entro 20 secondi");
            return;
        }
    }
}

/** Schermi finti: plugin e JUCE credono di avere questi, quelli veri del computer non si toccano.
    Misure in punti logici dell'area utile, cioe' senza barre del sistema. Alla fine tornano quelli di prima. */
class SchermiFinti
{
public:
    struct Uno { int larga, alta; double scala; };
    explicit SchermiFinti (std::initializer_list<Uno> nuovi) : elenco (const_cast<juce::Displays&> (juce::Desktop::getInstance().getDisplays()).displays), prima (elenco)
    {
        elenco.clear();
        float x = 0.0f;
        for (const auto& n : nuovi)
        {
            juce::Displays::Display d {};
            d.isMain = elenco.isEmpty();               // il primo e' quello principale, gli altri alla sua destra
            d.userBounds = { x, 0.0f, static_cast<float> (n.larga), static_cast<float> (n.alta) };
            d.logicalBounds = d.userBounds.withHeight (d.userBounds.getHeight() + 25.0f);
            d.physicalBounds = (d.logicalBounds * static_cast<float> (n.scala)).toNearestInt();
            d.scale = n.scala;
            d.dpi = 96.0 * n.scala;
            elenco.add (d);
            x += static_cast<float> (n.larga);
        }
    }
    ~SchermiFinti() { elenco = prima; }

private:
    juce::Array<juce::Displays::Display>& elenco;
    const juce::Array<juce::Displays::Display> prima;
    JUCE_DECLARE_NON_COPYABLE (SchermiFinti)
};

/** Plugin, finestra e schermo finti. */
struct Scena
{
    HypnosisCoreProcessor p { cartellaProva() };
    Testina t;
    std::unique_ptr<Palco> palco;
    std::unique_ptr<HypnosisCoreEditor> ed;
    double fs, adesso = 1.0;
    juce::int64 orologio = 100000;
    bool conChiave;

    explicit Scena (double dpi = 1.0, int larga = 0, double frequenza = 48000.0, bool chiave = false) : fs (frequenza), conChiave (chiave)
    {
        p.setPlayHead (&t);
        p.enableAllBuses();
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (juce::AudioChannelSet::stereo());
        l.inputBuses.add (chiave ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
        l.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (l);
        p.setRateAndBufferSizeDetails (fs, 512);
        p.prepareToPlay (fs, 512);
        apri (dpi, larga);
    }
    ~Scena() { chiudi(); p.setPlayHead (nullptr); }

    /** Grandezza che sceglie il plugin da se', secondo lo schermo e quella ricordata. */
    static constexpr int naturale = -1;

    /** larga: larghezza fissata dalla prova; 0 = 1232 x 634. Cosi' posizioni e immagini non dipendono dallo schermo della macchina (E032). */
    void apri (double dpi = 1.0, int larga = 0)
    {
        ed.reset (dynamic_cast<HypnosisCoreEditor*> (p.createEditor()));
        if (larga != naturale)
        {
            const int w = larga > 0 ? larga : HypnosisCoreEditor::larghezzaBase;
            ed->setSize (w, juce::roundToInt (w * 634.0 / 1232.0));
        }
        palco = std::make_unique<Palco>();
        palco->setSize (ed->getWidth(), ed->getHeight());
        palco->addAndMakeVisible (*ed);
        palco->setVisible (true);
        palco->addToDesktop (0);
        lastra().dpi = dpi;
        quadro();
        lastra().dipingi();
    }
    void chiudi()
    {
        ed.reset();
        if (palco != nullptr)
            palco->removeFromDesktop();
        palco.reset();
        gira();
    }
    Lastra& lastra() { return *static_cast<Lastra*> (palco->getPeer()); }
    void allarga (int w) { ed->setSize (w, juce::roundToInt (w * 634.0 / 1232.0)); palco->setSize (ed->getWidth(), ed->getHeight()); quadro(); lastra().dipingi(); }

    void quadro (double passo = 1.0 / 60.0) { adesso += passo; lastra().quadro (adesso); }
    void metti (std::size_t i, float v) { auto* q = p.apvts.getParameter (par::voci[i].id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
    float vale (std::size_t i) const { return p.apvts.getRawParameterValue (par::voci[i].id)->load(); }

    /** Un blocco di audio dopo l'altro, con un quadro ogni sessantesimo di secondo. */
    template <typename F> void suona (double secondi, F&& campione, int blocco = 512, bool quadri = true)
    {
        juce::MidiBuffer m;
        const int canali = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> b (canali, blocco);
        const auto totale = static_cast<juce::int64> (secondi * fs);
        double prossimo = 0.0;
        for (juce::int64 q = 0; q < totale; q += blocco)
        {
            b.clear();
            for (int i = 0; i < blocco; ++i)
            {
                const float v = campione (static_cast<double> (n0 + i) / fs);
                for (int c = 0; c < canali; ++c)
                    b.setSample (c, i, v);
            }
            n0 += blocco;
            p.processBlock (b, m);
            for (const double fine = static_cast<double> (q + blocco) / fs; quadri && prossimo < fine; prossimo += 1.0 / 60.0)
            {
                quadro();
                lastra().dipingi();
            }
        }
    }
    juce::int64 n0 = 0;

    //--- mouse in punti di progetto
    Punto px (Punto c) const { return c * ed->scala(); }
    void mouse (Punto c, juce::ModifierKeys m, int dopo = 20)
    {
        orologio += dopo;
        lastra().handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, px (c), m, 0.0f, 0.0f, orologio);
    }
    void clic (Punto c, bool destro = false, int prima = 1000)
    {
        mouse (c, {}, prima);
        mouse (c, destro ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier);
        mouse (c, {});
    }
    void doppio (Punto c) { clic (c); clic (c, false, 60); }
    void trascina (Punto da, Punto a, int extra = 0)
    {
        const juce::ModifierKeys giu (juce::ModifierKeys::leftButtonModifier | extra);
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (extra);      // JUCE legge da qui Shift, Ctrl e Alt
        mouse (da, juce::ModifierKeys (extra), 1000);
        mouse (da, giu);
        for (int i = 1; i <= 10; ++i)
            mouse (da + (a - da) * (static_cast<float> (i) / 10.0f), giu, 12);
        mouse (a, juce::ModifierKeys (extra));
        juce::ModifierKeys::currentModifiers = {};
    }
    void rotella (Punto c, float d)
    {
        mouse (c, {}, 500);
        juce::MouseWheelDetails w;
        w.deltaX = 0.0f; w.deltaY = d; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        lastra().handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, px (c), orologio += 20, w);
    }
    bool tasto (int codice, juce::juce_wchar c = 0, int mod = 0) { return lastra().handleKeyPress (juce::KeyPress (codice, juce::ModifierKeys (mod), c)); }
    void scrivi (const juce::String& s) { for (auto x = s.getCharPointer(); ! x.isEmpty(); ++x) tasto (static_cast<int> (*x), *x); }

    Controllo* controllo (const juce::String& id)
    {
        for (auto* c : ed->getChildren())
            if (c->getComponentID() == id)
                return dynamic_cast<Controllo*> (c);
        return nullptr;
    }
    template <typename T> T* vista() { for (auto* c : ed->getChildren()) if (auto* v = dynamic_cast<T*> (c)) return v; return nullptr; }
    juce::Image foto() { lastra().dipingi(); return lastra().tela.createCopy(); }
};

/** Quanti pixel cambiano fra due immagini dentro la zona (punti di progetto). */
int diversi (const juce::Image& a, const juce::Image& b, Rett zona, float s)
{
    const auto z = (zona * s).getSmallestIntegerContainer().getIntersection (a.getBounds());
    int n = 0;
    for (int y = z.getY(); y < z.getBottom(); ++y)
        for (int x = z.getX(); x < z.getRight(); ++x)
            n += a.getPixelAt (x, y) != b.getPixelAt (x, y) ? 1 : 0;
    return n;
}

/** Differenza piu' grande fra due immagini, in livelli su 255. */
int scartoMassimo (const juce::Image& a, const juce::Image& b)
{
    const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
    int m = 0;
    for (int r = 0; r < a.getHeight(); ++r)
        for (int c = 0; c < a.getWidth() * 3; ++c)
            m = std::max (m, std::abs (static_cast<int> (x.getLinePointer (r)[c]) - static_cast<int> (y.getLinePointer (r)[c])));
    return m;
}

struct Gesti : juce::AudioProcessorParameter::Listener
{
    explicit Gesti (juce::AudioProcessorParameter& q) : p (q) { p.addListener (this); }
    ~Gesti() override { p.removeListener (this); }
    void parameterValueChanged (int, float) override { ++valori; fuori = fuori || aperti != 1; }
    void parameterGestureChanged (int, bool inizia) override { aperti += inizia ? 1 : -1; (inizia ? inizi : fini) += 1; }
    juce::AudioProcessorParameter& p;
    int valori = 0, inizi = 0, fini = 0, aperti = 0;
    bool fuori = false;
};

struct VoceMatrice { std::size_t i; Punto centro; const char* tipo; };
const std::vector<VoceMatrice>& matrice()
{
    static const std::vector<VoceMatrice> m {
        { par::hypnosis, { 122.0f, 241.5f }, "manopola" }, { par::hypnosisRate, { 292.0f, 241.5f }, "manopola" }, { par::tension, { 615.3f, 305.5f }, "manopola" },
        { par::outputGain, { 481.2f, 545.0f }, "manopola" }, { par::rumbleMix, { 957.3f, 217.0f }, "manopola" }, { par::rumbleCrossover, { 1094.3f, 217.0f }, "manopola" },
        { par::rumbleCutoff, { 911.3f, 355.0f }, "manopola" }, { par::rumblePhase, { 1024.3f, 355.0f }, "manopola" }, { par::rumbleDuck, { 1137.6f, 355.0f }, "manopola" },
        { par::pitchMod, { 228.0f, 595.0f }, "cursore" }, { par::phaseMod, { 331.0f, 595.0f }, "cursore" },
        { par::chaosMode, { 60.0f, 570.5f }, "interruttore" }, { par::hypnosisSync, { 110.0f, 595.0f }, "interruttore" }, { par::subPhaseLock, { 660.0f, 595.0f }, "interruttore" },
        { par::cavityOn, { 880.0f, 595.0f }, "interruttore" }, { par::midiTrigger, { 855.0f, 33.0f }, "interruttore" }, { par::oversample4x, { 950.0f, 33.0f }, "interruttore" },
        { par::bypass, { 795.0f, 33.0f }, "interruttore" }, { par::cavityModel, { 1097.0f, 595.0f }, "scelta" }, { par::scSource, { 1137.0f, 427.0f }, "menu" } };
    return m;
}

//==================================================================================
void controlliEParametri()
{
    titolo ("CONTROLLI E PARAMETRI, nei due versi");
    Scena s;
    std::array<bool, par::quanti> visti {};
    for (const auto& v : matrice())
    {
        const auto& voce = par::voci[v.i];
        visti[v.i] = true;
        auto* c = s.controllo (v.i == par::cavityModel ? juce::String (voce.id) + ".1" : juce::String (voce.id));
        if (c == nullptr || &c->getParametro() != s.p.apvts.getParameter (voce.id))
        {
            prova (false, "%-15s senza controllo", voce.id);
            continue;
        }
        auto& q = c->getParametro();
        // Host -> grafica: il disegno cambia nella zona del controllo e solo per colpa sua.
        q.setValueNotifyingHost (q.getDefaultValue());
        gira (2);
        const auto a = s.foto();
        const float altro = v.i == par::cavityModel ? 0.5f : q.getDefaultValue() > 0.5f ? 0.0f : 1.0f;
        q.setValueNotifyingHost (altro);
        gira (2);
        s.quadro();
        const auto b = s.foto();
        const int cambiati = diversi (a, b, c->getArea(), 1.0f);
        q.setValueNotifyingHost (q.getDefaultValue());
        gira (2);
        s.quadro();
        const int resto = diversi (a, s.foto(), c->getArea(), 1.0f);

        // Grafica -> host: mouse vero, con un solo gesto ben chiuso.
        Gesti g (q);
        const float prima = q.getValue();
        const juce::String tipo (v.tipo);
        bool giusto = false;
        if (tipo == "manopola")      { s.trascina (v.centro, v.centro + Punto (0.0f, prima > 0.5f ? 66.0f : -66.0f)); giusto = std::abs (std::abs (q.getValue() - prima) - 0.3f) < 0.02f || q.getValue() <= 0.0f || q.getValue() >= 1.0f; }
        else if (tipo == "cursore")  { s.trascina (v.centro, v.centro + Punto (prima > 0.5f ? -30.5f : 30.5f, 0.0f)); giusto = std::abs (std::abs (q.getValue() - prima) - 0.5f) < 0.02f; }
        else if (tipo == "menu")     { static_cast<SceltaChiave*> (c)->scegli (2); giusto = juce::roundToInt (s.vale (v.i)) == 2; }
        else                         { s.clic (v.centro); giusto = std::abs (q.getValue() - prima) > 0.4f; }
        const bool gesto = g.inizi == 1 && g.fini == 1 && ! g.fuori && g.valori > 0;
        prova (cambiati > 20 && resto == 0 && giusto && gesto, "%-15s %-12s host->grafica: %5d pixel, ritorno esatto (%d); mouse->host: %.3f -> %.3f, un gesto (%d valori)",
               voce.id, v.tipo, cambiati, resto, static_cast<double> (prima), static_cast<double> (q.getValue()), g.valori);
        q.setValueNotifyingHost (q.getDefaultValue());
        gira (2);
    }
    bool tutti = true;
    for (const bool x : visti) tutti = tutti && x;
    int orfani = 0;
    for (auto* c : s.ed->getChildren())
        if (auto* k = dynamic_cast<Controllo*> (c))
            orfani += visti[k->getIndice()] ? 0 : 1;
    prova (tutti && orfani == 0, "tutti i %d parametri hanno un controllo e nessun controllo e' finto", static_cast<int> (par::quanti));

    // Si ridisegna solo cio' che cambia: dopo tanti movimenti deve restare identico a un disegno completo.
    {
        Scena z;
        juce::Random caso (11);
        const auto confronta = [&] (int larga, double dpi)
        {
            z.chiudi();
            z.apri (dpi, larga);
            int peggio = 0;
            for (int k = 0; k < 60; ++k)
            {
                for (int j = 0; j < 4; ++j)
                {
                    auto* p = z.p.apvts.getParameter (par::voci[static_cast<std::size_t> (caso.nextInt (static_cast<int> (par::quanti)))].id);
                    p->setValueNotifyingHost (caso.nextFloat());
                    z.lastra().dipingi();
                }
                gira (1);
                z.quadro (0.1);                       // anche se la finestra ha scelto di rallentare
                const auto parziale = z.foto();
                z.ed->repaint();
                const auto intero = z.foto();
                peggio = std::max (peggio, scartoMassimo (parziale, intero));
            }
            return peggio;
        };
        const int a = confronta (1232, 1.0), b = confronta (2464, 1.0), c = confronta (1500, 1.25);
        // Pochi livelli su 255 = arrotondamento dei bordi tagliati in due; un pezzo dimenticato vale decine di livelli.
        auto rovinata = z.foto();
        const auto buona = rovinata.createCopy();
        rovinata.setPixelAt (700, 300, rovinata.getPixelAt (700, 300).brighter (0.3f));
        prova (a <= limiti::livelli && b <= limiti::livelli && c <= limiti::livelli && scartoMassimo (buona, rovinata) > limiti::livelli,
               "disegno a pezzi uguale al disegno completo, 180 confronti: scarto massimo %d, %d e %d livelli su 255 (limite %d; un solo pixel sbagliato si vede: %d)", a, b, c, limiti::livelli, scartoMassimo (buona, rovinata));
    }

    // Dettagli delle manopole.
    const Punto c { 615.3f, 305.5f };
    auto& t = *s.p.apvts.getParameter ("tension");
    s.metti (par::tension, 0.5f);
    s.trascina (c, c + Punto (0.0f, -44.0f), juce::ModifierKeys::shiftModifier);
    const float fine = t.getValue();
    s.doppio (c);
    const float iniziale = t.getValue();
    s.rotella (c, 0.5f);
    const float ruota = t.getValue();
    prova (std::abs (fine - 0.52f) < 0.003f && std::abs (iniziale - t.getDefaultValue()) < 1e-6f && ruota > iniziale + 0.02f,
           "Shift = fine (%.3f), doppio clic = valore iniziale (%.3f), rotella (%.3f)", static_cast<double> (fine), static_cast<double> (iniziale), static_cast<double> (ruota));
    // Valore scritto a mano su ogni manopola e cursore.
    const std::map<std::size_t, std::pair<const char*, float>> scritti { { par::hypnosis, { "42", 0.42f } }, { par::hypnosisRate, { "1,42 Hz", 1.42f } }, { par::tension, { "72.4%", 0.724f } },
        { par::outputGain, { "-2.4 dB", -2.4f } }, { par::rumbleMix, { "65", 0.65f } }, { par::rumbleCrossover, { "165", 165.0f } }, { par::rumbleCutoff, { "90 hz", 90.0f } },
        { par::rumblePhase, { "180", 180.0f } }, { par::rumbleDuck, { "900", 1.0f } }, { par::pitchMod, { "37", 0.37f } }, { par::phaseMod, { "12", 0.12f } } };
    const auto chiHaIlFuoco = [&s]
    {
        const auto* f = juce::Component::getCurrentlyFocusedComponent();
        const juce::String nome = f == nullptr ? juce::String ("nessuno") : f->getComponentID().isNotEmpty() ? f->getComponentID() : f->getName().isNotEmpty() ? f->getName() : f->getTitle();
        bool campo = false;
        for (auto* x : s.ed->getChildren()) campo = campo || dynamic_cast<juce::TextEditor*> (x) != nullptr;
        return "fuoco a \"" + nome + "\", finestra col fuoco " + juce::String (s.lastra().fuoco ? 1 : 0) + ", campo ancora aperto " + juce::String (campo ? 1 : 0);
    };
    // Due giri: normale, e con il computer occupato, cioe' con le prime attese che tornano a vuoto (E036).
    std::array<int, 2> giusti {};
    juce::StringArray sbagliati;
    for (const int lento : { 0, 1 })
    {
        for (const auto& [i, v] : scritti)
        {
            auto* q = s.p.apvts.getParameter (par::voci[i].id);
            q->setValueNotifyingHost (q->getDefaultValue());
            dynamic_cast<Continuo*> (s.controllo (par::voci[i].id))->apriTesto();
            s.scrivi (v.first);
            const auto scrivendo = chiHaIlFuoco();
            attesePerse = lento != 0 ? 3 : 0;
            s.tasto (juce::KeyPress::returnKey);
            gira (2);
            const bool ok = std::abs (s.vale (i) - v.second) < 0.002f * std::max (1.0f, std::abs (v.second));
            giusti[static_cast<std::size_t> (lento)] += ok ? 1 : 0;
            if (! ok)
                sbagliati.add (juce::String (par::voci[i].id) + (lento != 0 ? " (attese a vuoto)" : "") + ": letto " + juce::String (s.vale (i), 4) + ", atteso " + juce::String (v.second, 4)
                               + "; scrivendo: " + scrivendo + "; dopo Invio: " + chiHaIlFuoco());
        }
    }
    auto* k = dynamic_cast<Continuo*> (s.controllo ("tension"));
    k->apriTesto(); s.scrivi ("abc"); s.tasto (juce::KeyPress::returnKey);
    gira (2);
    const bool vuoto = std::abs (s.vale (par::tension) - 0.724f) < 0.002f;
    k->apriTesto(); s.scrivi ("5"); s.tasto (juce::KeyPress::escapeKey);
    gira (2);
    const int tutti11 = static_cast<int> (scritti.size());
    prova (tutti11 == 11 && giusti[0] == tutti11 && giusti[1] == tutti11 && vuoto && std::abs (s.vale (par::tension) - 0.724f) < 0.002f,
           "valori scritti a mano: %d su %d, con attese a vuoto come sul Mac occupato %d su %d; testo senza numeri ed Esc non cambiano niente (%.4f)%s%s", giusti[0], tutti11, giusti[1], tutti11,
           static_cast<double> (s.vale (par::tension)), sbagliati.isEmpty() ? "" : " -> ", sbagliati.joinIntoString (" | ").toRawUTF8());
    // Clic sul numero: si apre il campo.
    s.clic ({ 615.3f, 445.0f });
    bool aperto = false;
    for (auto* x : s.ed->getChildren()) aperto = aperto || dynamic_cast<juce::TextEditor*> (x) != nullptr;
    s.tasto (juce::KeyPress::escapeKey);
    gira (2);
    // Tastiera.
    k->grabKeyboardFocus();
    s.metti (par::tension, 0.5f);
    s.tasto (juce::KeyPress::upKey);
    const float su = t.getValue();
    s.tasto (juce::KeyPress::downKey, 0, juce::ModifierKeys::shiftModifier);
    const float giu = t.getValue();
    s.tasto (juce::KeyPress::endKey);
    const float maxi = t.getValue();
    s.tasto (juce::KeyPress::deleteKey);
    const bool spazio = s.tasto (juce::KeyPress::spaceKey, ' ');
    prova (aperto && std::abs (su - 0.51f) < 1e-4f && std::abs (giu - 0.509f) < 1e-4f && maxi >= 1.0f && std::abs (t.getValue() - t.getDefaultValue()) < 1e-6f && ! spazio,
           "clic sul numero apre il campo (%d); tastiera: frecce %.4f, Shift %.4f, Fine %.2f, Canc %.3f; lo spazio resta alla DAW (%d)", aperto ? 1 : 0,
           static_cast<double> (su), static_cast<double> (giu), static_cast<double> (maxi), static_cast<double> (t.getValue()), spazio ? 1 : 0);
    // Accessibilita': nome, ruolo e valore leggibile per ogni controllo.
    int letti = 0, totali = 0;
    for (auto* x : s.ed->getChildren())
        if (auto* z = dynamic_cast<Controllo*> (x))
        {
            ++totali;
            const auto h = z->createAccessibilityHandler();      // senza finestra vera di Windows JUCE non lo conserva
            const bool ok = h != nullptr && h->getTitle().isNotEmpty() && z->getTooltip().isNotEmpty()
                            && (h->getValueInterface() != nullptr ? h->getValueInterface()->getCurrentValueAsString().isNotEmpty() : h->getCurrentState().isCheckable());
            letti += ok ? 1 : 0;
        }
    prova (letti == totali && totali >= 20, "accessibilita': nome, stato o valore e spiegazione su %d controlli di %d", letti, totali);
    s.clic ({ 615.3f, 305.5f }, true);
    gira (2);
    bool menu = false;
    for (auto* x : s.ed->getChildren()) menu = menu || (dynamic_cast<Pezzo*> (x) == nullptr && dynamic_cast<juce::TooltipWindow*> (x) == nullptr && x->isVisible() && x->getHeight() > 20);
    juce::PopupMenu::dismissAllActiveMenus();
    gira (20);
    prova (menu, "tasto destro: menu del parametro dentro la finestra");
}

//==================================================================================
double luminanza (juce::Colour c)
{
    const auto f = [] (float v) { return v <= 0.03928f ? static_cast<double> (v) / 12.92 : std::pow ((static_cast<double> (v) + 0.055) / 1.055, 2.4); };
    return 0.2126 * f (c.getFloatRed()) + 0.7152 * f (c.getFloatGreen()) + 0.0722 * f (c.getFloatBlue());
}
double contrastoDi (juce::Colour testo, juce::Colour fondo)
{
    const double a = luminanza (testo), b = luminanza (fondo);
    return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
}

struct Esame { int testi = 0; float minimo = 1000.0f; double contrastoMinimo = 100.0; juce::StringArray difetti; int salto = 0; };

/** Regole comuni: grandezza minima, testo intero, niente sovrapposizioni, dentro la finestra, contrasto. */
Esame esamina (const std::vector<tema::TestoScritto>& scritti, const juce::Image& foto, float s, const juce::Image& nuda = {})
{
    Esame e;
    // Lo stesso testo ridisegnato (sfondo e controlli) si conta una volta.
    std::vector<tema::TestoScritto> unici;
    for (const auto& t : scritti)
    {
        bool gia = false;
        for (const auto& u : unici)
            gia = gia || (u.testo == t.testo && u.dove.getCentre().getDistanceFrom (t.dove.getCentre()) < 1.0f);
        if (! gia) unici.push_back (t);
    }
    e.testi = static_cast<int> (unici.size());
    for (std::size_t i = 0; i < unici.size(); ++i)
    {
        const auto& t = unici[i];
        e.minimo = std::min (e.minimo, t.punti);
        if (t.punti < limiti::scritte - 0.001f) e.difetti.add ("piccolo: " + t.testo);
        if (! t.entra)                                e.difetti.add ("tagliato: " + t.testo);
        if (! Rett (0, 0, tema::larghezza, tema::altezza).contains (t.dove)) e.difetti.add ("fuori: " + t.testo);
        for (std::size_t j = i + 1; j < unici.size(); ++j)
            if (const auto x = t.dove.getIntersection (unici[j].dove); x.getWidth() > 0.5f && x.getHeight() > 0.5f)
                e.difetti.add ("sovrapposti: " + t.testo + " / " + unici[j].testo);
        // La finestra senza lettere, dietro la scritta e un pixel attorno: niente tacche, righe o bordi.
        if (nuda.isValid())
        {
            const float base = t.dove.getY() + 0.76f * t.punti, alta = 0.711f * t.punti;
            const auto q = (Rett { t.dove.getX() - 1.0f, base - alta - 1.0f, t.dove.getWidth() + 2.0f, alta + 2.0f } * s).toNearestInt().getIntersection (nuda.getBounds());
            int salto = 0;
            for (int y = q.getY(); y + 1 < q.getBottom(); ++y)
                for (int x = q.getX(); x + 1 < q.getRight(); ++x)
                {
                    const int v = nuda.getPixelAt (x, y).getGreen();
                    salto = std::max (salto, std::max (std::abs (v - nuda.getPixelAt (x + 1, y).getGreen()), std::abs (v - nuda.getPixelAt (x, y + 1).getGreen())));
                }
            e.salto = std::max (e.salto, salto);
            if (salto > limiti::fondoLiscio) e.difetti.add ("tocca il disegno (" + juce::String (salto) + "): " + t.testo);
        }
        // Fondo vero attorno alle lettere: mediana dei pixel piu' lontani dal colore del testo.
        const auto z = (t.dove * s).getSmallestIntegerContainer().expanded (2).getIntersection (foto.getBounds());
        std::vector<std::pair<double, juce::Colour>> colori;
        for (int y = z.getY(); y < z.getBottom(); ++y)
            for (int x = z.getX(); x < z.getRight(); ++x)
            {
                const auto c = foto.getPixelAt (x, y);
                colori.push_back ({ std::abs (luminanza (c) - luminanza (t.colore)), c });
            }
        if (colori.empty()) continue;
        std::sort (colori.begin(), colori.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
        const double k = contrastoDi (t.colore, colori[colori.size() / 4].second);
        e.contrastoMinimo = std::min (e.contrastoMinimo, k);
        if (k < limiti::contrasto) e.difetti.add ("contrasto " + juce::String (k, 2) + ": " + t.testo);
    }
    return e;
}

void testi()
{
    titolo ("TESTI: interi, separati, almeno 16 pixel, lontani da tacche e bordi, contrasto");
    prova (HypnosisCoreEditor::scalaMinima * limiti::scritte >= limiti::scritteRidotte && std::abs (tema::carattereMinimo - limiti::scritte) < 0.001f, "alla finestra piu' piccola di uno schermo normale le scritte misurano %.1f pixel (limite %.0f)",
           static_cast<double> (HypnosisCoreEditor::scalaMinima * limiti::scritte), static_cast<double> (limiti::scritteRidotte));
    struct Prova { const char* nome; int larga; double dpi; };
    for (const auto& v : { Prova { "75 %", 924, 1.0 }, { "100 %", 1232, 1.0 }, { "150 %", 1848, 1.0 }, { "200 %", 2464, 1.0 },
                           { "100 % con Windows al 125 %", 1232, 1.25 }, { "100 % con Windows al 150 %", 1232, 1.5 }, { "100 % con Windows al 200 % / Retina", 1232, 2.0 },
                           { "71 %, schermo 1920 x 1080 al 200 %", 874, 2.0 }, { "63 %, schermo 800 x 600", 776, 1.0 } })
    {
        Scena s (v.dpi);
        s.allarga (v.larga);
        Esame totale;
        int esami = 0;
        // Tutti ai minimi, tutti ai massimi, iniziali; attivo e in B; nome del preset lunghissimo.
        for (int caso = 0; caso < 4; ++caso)
        {
            for (std::size_t i = 0; i < par::voci.size(); ++i)
            {
                auto* q = s.p.apvts.getParameter (par::voci[i].id);
                q->setValueNotifyingHost (caso == 0 ? 0.0f : caso == 1 ? 1.0f : caso == 2 ? q->getDefaultValue() : 0.5f);
            }
            s.t.conBpm = caso != 1;
            s.t.bpm = caso == 2 ? 400.0 : 138.0;
            s.suona (0.1, [] (double) { return 0.0f; });
            if (caso == 3)
            {
                s.p.presets.saveUserPreset ("THE LONGEST PRESET NAME THAT THE FIELD ACCEPTS, SIXTY LETTER", true);
                s.metti (par::tension, 0.9f);
            }
            gira (2);
            s.quadro();
            std::vector<tema::TestoScritto> scritti;
            tema::registroTesti = &scritti;
            tema::Sfondo fermo;                  // le scritte ferme, con le stesse misure della finestra
            fermo.prepara (static_cast<int> (std::ceil (s.ed->getWidth() * v.dpi)), static_cast<int> (std::ceil (s.ed->getHeight() * v.dpi)), s.ed->scala() * static_cast<float> (v.dpi));
            s.ed->repaint();
            s.lastra().dipingi();
            tema::registroTesti = nullptr;
            const auto conLettere = s.lastra().tela.createCopy();
            tema::nascondiTesti = true;          // lo sfondo si rifa' solo se cambia la grandezza
            s.allarga (v.larga + 4);
            s.allarga (v.larga);
            s.ed->repaint();
            const auto nuda = s.foto();
            tema::nascondiTesti = false;
            s.allarga (v.larga + 4);
            s.allarga (v.larga);
            const auto e = esamina (scritti, conLettere, s.ed->scala() * static_cast<float> (v.dpi), nuda);
            totale.salto = std::max (totale.salto, e.salto);
            totale.testi = std::max (totale.testi, e.testi);
            totale.minimo = std::min (totale.minimo, e.minimo);
            totale.contrastoMinimo = std::min (totale.contrastoMinimo, e.contrastoMinimo);
            for (const auto& d : e.difetti) totale.difetti.addIfNotAlreadyThere (d);
            ++esami;
        }
        for (int i = s.p.presets.getNumPresets(); --i >= PresetManager::getNumFactoryPresets();)
        {
            const auto n = s.p.presets.getPreset (i).nome;
            cartellaProva().getChildFile (n + PresetManager::estensione).deleteFile();
        }
        prova (totale.difetti.isEmpty() && totale.testi > 45, "%-37s %d testi, %d situazioni; il piu' piccolo %.1f, contrasto minimo %.2f:1, fondo liscio (salto %d)%s%s",
               v.nome, totale.testi, esami, static_cast<double> (totale.minimo), totale.contrastoMinimo, totale.salto, totale.difetti.isEmpty() ? "" : " -> ", totale.difetti.joinIntoString ("; ").toRawUTF8());
    }

    // La prova sa fallire.
    juce::Image foto (juce::Image::RGB, 400, 100, true, juce::SoftwareImageType());
    std::vector<tema::TestoScritto> scritti;
    {
        juce::Graphics g (foto);
        g.fillAll (juce::Colour (0xff202226));
        tema::registroTesti = &scritti;
        tema::scrivi (g, "PICCOLO", { 10, 10, 100, 20 }, tema::carattere (15.5f), tema::bianco);
        tema::scrivi (g, "TROPPO LUNGO", { 150, 10, 30, 20 }, tema::carattere (16.0f), tema::bianco);
        tema::scrivi (g, "SOPRA", { 300, 10, 60, 20 }, tema::carattere (16.0f), tema::bianco);
        tema::scrivi (g, "SOTTO", { 305, 14, 60, 20 }, tema::carattere (16.0f), tema::bianco);
        tema::scrivi (g, "SBIADITO", { 10, 60, 100, 20 }, tema::carattere (16.0f), juce::Colour (0xff55585c));
        tema::scrivi (g, "TACCA", { 150, 60, 100, 20 }, tema::carattere (16.0f), tema::bianco);
        tema::registroTesti = nullptr;
    }
    juce::Image nuda (juce::Image::RGB, 400, 100, true, juce::SoftwareImageType());
    {
        juce::Graphics g (nuda);
        g.fillAll (juce::Colour (0xff202226));
        g.setColour (juce::Colours::white.withAlpha (0.135f));       // debole come la griglia dello spettro
        g.fillRect (200, 40, 1, 60);
    }
    const auto e = esamina (scritti, foto, 1.0f, nuda);
    const auto d = e.difetti.joinIntoString ("; ");
    prova (d.contains ("piccolo: PICCOLO") && d.contains ("tagliato: TROPPO") && d.contains ("sovrapposti: SOPRA / SOTTO") && d.contains ("SBIADITO") && d.contains ("TACCA") && e.difetti.size() == 5,
           "la prova sa fallire: riconosce testo piccolo (15,5), tagliato, sovrapposto, sbiadito e sopra una riga (%d difetti su 5)", e.difetti.size());
}

//==================================================================================
double sinusoide (double hz, double ampiezza, double t) { return ampiezza * std::sin (2.0 * base::pi * hz * t); }

/** Tutto cio' che compare sopra la finestra: menu, riquadri dei preset, campo del valore, suggerimenti. */
void testiSopra()
{
    titolo ("TESTI di menu, riquadri, campi e suggerimenti; scritte che si possono premere");
    for (const int larga : { 924, 1232, 2464 })
    {
        Scena s;
        s.allarga (larga);
        const float k = s.ed->scala(), minimo = limiti::scritte * k - 0.01f;
        auto* b = s.vista<BarraPreset>();
        juce::StringArray difetti;
        const juce::Colour menuFermo = tema::fondoMenu, menuVivo (0xff3a3f46);
        double contrasto = 100.0;
        std::vector<tema::TestoScritto> scritti;

        // Menu con un banco aperto. Una finestra al 200 % sta solo su uno schermo grande; il menu piu' alto dello schermo ha la sua prova (schermiPiccoli).
        const SchermiFinti grande { { 2560, 1400, 1.0 } };
        std::vector<tema::TestoScritto> sotto;
        tema::registroTesti = &sotto;
        s.ed->repaint();
        s.lastra().dipingi();
        b->apriMenu();
        for (const int t : { juce::KeyPress::downKey, juce::KeyPress::downKey, juce::KeyPress::rightKey, juce::KeyPress::downKey }) s.tasto (t);
        tema::registroTesti = &scritti;
        s.ed->repaint();
        s.lastra().dipingi();
        tema::registroTesti = nullptr;
        for (auto* c : s.ed->getChildren())
            if (dynamic_cast<Pezzo*> (c) == nullptr && c->isVisible() && c->getHeight() > 60 && ! s.ed->getLocalBounds().contains (c->getBounds())) difetti.add ("menu fuori dalla finestra");
        juce::PopupMenu::dismissAllActiveMenus();
        gira (30);
        int voci = 0;
        for (const auto& t : scritti)
        {
            bool gia = false;
            for (const auto& u : sotto) gia = gia || (u.testo == t.testo && u.dove == t.dove);
            if (gia) continue;
            ++voci;
            const double c = std::min (contrastoDi (t.colore, menuFermo), t.colore == juce::Colours::white ? contrastoDi (t.colore, menuVivo) : 100.0);
            contrasto = std::min (contrasto, c);
            if (t.punti < minimo) difetti.add ("piccolo: " + t.testo);
            if (! t.entra) difetti.add ("tagliato: " + t.testo);
            if (c < limiti::contrasto) difetti.add ("contrasto: " + t.testo);
            if (t.testo.endsWith ("...") && ! juce::StringArray { "Save As...", "Rename...", "Delete...", "Import...", "Export..." }.contains (t.testo)) difetti.add ("accorciato: " + t.testo);
        }
        prova (difetti.isEmpty() && voci >= 20, "%3d %%: menu, %d voci intere, contrasto minimo %.2f:1 %s", juce::roundToInt (larga / 12.32), voci, contrasto, difetti.joinIntoString ("; ").toRawUTF8());

        // Riquadri: il piu' breve, quelli veri e i nomi piu' lunghi, con e senza spazi.
        difetti.clear();
        const juce::String lungo = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", frase = "THE LONGEST PRESET NAME THAT THE FIELD ACCEPTS, SIXTY LETTER";
        std::vector<Riquadro::Contenuto> casi { { "Save preset as", "Name of the new user preset:", "NOME", "Save", "Cancel", true, false },
                                                { "Preset", "The preset could not be exported. Check free space and permissions.", {}, "OK", "", false, true } };
        for (const auto& n : { lungo, frase })
        {
            casi.push_back ({ "Rename preset", "New name for \"" + n + "\":", n, "Rename", "Cancel", true, false });
            casi.push_back ({ "Delete preset", "Move \"" + n + "\" to the trash?", {}, "Delete", "Cancel", false, false });
            casi.push_back ({ "Replace preset?", "\"" + n + "\" already exists. Replace it with the current settings?", {}, "Replace", "Cancel", false, false });
        }
        Esame tutti;
        for (const auto& c : casi)
        {
            Riquadro q (*s.ed, s.ed->getLookAndFeel(), c, [] (bool, const juce::String&) {});
            s.ed->addAndMakeVisible (q);
            q.posiziona();
            scritti.clear();
            const auto ritrai = [&] (bool nudo)
            {
                juce::Image i (juce::Image::RGB, s.ed->getWidth(), s.ed->getHeight(), true, juce::SoftwareImageType());
                juce::Graphics g (i);
                tema::nascondiTesti = nudo;
                tema::registroTesti = nudo ? nullptr : &scritti;
                q.paintEntireComponent (g, true);
                tema::registroTesti = nullptr;
                tema::nascondiTesti = false;
                return i;
            };
            const auto pieno = ritrai (false), nudo = ritrai (true);
            const auto e = esamina (scritti, pieno, k, nudo);
            tutti.minimo = std::min (tutti.minimo, e.minimo);
            tutti.contrastoMinimo = std::min (tutti.contrastoMinimo, e.contrastoMinimo);
            for (const auto& d : e.difetti) difetti.addIfNotAlreadyThere (d);
            juce::String letto;
            for (const auto& t : scritti) letto << t.testo;
            if (! letto.removeCharacters (" ").contains (c.messaggio.removeCharacters (" "))) difetti.add ("messaggio incompleto: " + c.titolo);
            if (auto* campo = q.getCampo())
            {
                if (campo->getFont().getHeightInPoints() < minimo) difetti.add ("campo del nome piccolo");
                for (const auto& t : scritti)
                    if ((t.dove * k).toNearestInt().intersects (campo->getBounds())) difetti.add ("il campo copre: " + t.testo);
            }
            s.ed->removeChildComponent (&q);
        }
        prova (difetti.isEmpty(), "%3d %%: %d riquadri dei preset, messaggi interi, minimo %.1f, contrasto minimo %.2f:1 %s", juce::roundToInt (larga / 12.32), static_cast<int> (casi.size()),
               static_cast<double> (tutti.minimo), tutti.contrastoMinimo, difetti.joinIntoString ("; ").toRawUTF8());

        // Campo del valore, suggerimenti, scritte da premere.
        difetti.clear();
        int campi = 0, aiuti = 0, premute = 0;
        for (const auto& [i, dove] : { std::pair<std::size_t, Punto> { par::tension, { 615.3f, 445.0f } }, { par::outputGain, { 481.2f, 594.8f } }, { par::rumbleCutoff, { 911.3f, 404.6f } }, { par::hypnosis, { 122.0f, 307.5f } } })
        {
            juce::ignoreUnused (i);
            scritti.clear();
            tema::registroTesti = &scritti;
            tema::Sfondo fermo;
            fermo.prepara (s.ed->getWidth(), s.ed->getHeight(), k);
            s.ed->repaint();
            s.lastra().dipingi();
            tema::registroTesti = nullptr;
            s.clic (dove);
            for (auto* x : s.ed->getChildren())
                if (auto* t = dynamic_cast<juce::TextEditor*> (x))
                {
                    ++campi;
                    const auto campo = t->getBounds().toFloat() / k;       // copre solo il valore che si sta scrivendo (E030)
                    for (const auto& q : scritti)
                        if (const Rett lettere { q.dove.getX(), q.dove.getY() + 0.05f * q.punti, q.dove.getWidth(), 0.711f * q.punti }; ! campo.contains (lettere.getCentre()) && campo.getIntersection (lettere).getHeight() > 0.5f)
                            difetti.addIfNotAlreadyThere ("il campo del valore copre: " + q.testo);
                    if (t->getFont().getHeightInPoints() < minimo) difetti.add ("campo del valore piccolo");
                    if (static_cast<float> (t->getHeight()) < 1.17f * t->getFont().getHeightInPoints() || tema::larghezzaTesto (t->getFont(), "-24.0 dB") > static_cast<float> (t->getWidth() - 4)) difetti.add ("campo del valore stretto");
                }
            s.tasto (juce::KeyPress::escapeKey);
            gira (2);
        }
        scritti.clear();
        tema::registroTesti = &scritti;
        for (auto* c : s.ed->getChildren())
            if (auto* z = dynamic_cast<Pezzo*> (c); z != nullptr && z->getTooltip().isNotEmpty())
            {
                const auto r = s.ed->getLookAndFeel().getTooltipBounds (z->getTooltip(), z->getBounds().getCentre(), s.ed->getLocalBounds());
                juce::Image i (juce::Image::RGB, r.getWidth(), r.getHeight(), true, juce::SoftwareImageType());
                juce::Graphics g (i);
                s.ed->getLookAndFeel().drawTooltip (g, z->getTooltip(), r.getWidth(), r.getHeight());
                ++aiuti;
                if (! s.ed->getLocalBounds().contains (r)) difetti.add ("suggerimento fuori: " + z->getTooltip());
            }
        for (const auto& t : scritti)
            if (t.punti < minimo || ! t.entra) difetti.add ("suggerimento: " + t.testo);
        scritti.clear();
        s.ed->repaint();
        s.lastra().dipingi();
        tema::registroTesti = nullptr;
        for (const auto& [scritta, id] : { std::pair<const char*, const char*> { "MIDI", "midiTrigger" }, { "OVERSAMPLE 4X", "oversample4x" }, { "A", "bypass" }, { "B", "bypass" }, { "CHAOS MODE", "chaosMode" }, { "SYNC", "hypnosisSync" },
                                           { "SUB PHASE LOCK", "subPhaseLock" }, { "CAVITY MODEL:", "cavityOn" }, { "CONCRETE", "cavityModel" }, { "STEEL", "cavityModel" }, { "BUNKER", "cavityModel" }, { "SC AUTO", "scSource" }, { "PITCH MOD", "pitchMod" }, { "PHASE", "phaseMod" } })
        {
            bool ok = false;
            for (const auto& t : scritti)
                if (t.testo == scritta)
                {
                    ok = true;
                    for (const float f : { 0.02f, 0.5f, 0.98f })      // tutta la parola, non solo il centro
                    {
                        const auto* c = s.ed->getComponentAt ((Punto { t.dove.getX() + f * t.dove.getWidth(), t.dove.getCentreY() } * k).roundToInt());
                        ok = ok && c != nullptr && c->getComponentID().startsWith (id);
                    }
                }
            premute += ok ? 1 : 0;
            if (! ok) difetti.add (juce::String ("non si preme: ") + scritta);
        }
        prova (difetti.isEmpty() && campi == 4 && aiuti >= 20 && premute == 14, "%3d %%: %d campi del valore, %d suggerimenti interi, %d scritte su 14 si premono per tutta la parola %s", juce::roundToInt (larga / 12.32), campi, aiuti, premute,
               difetti.joinIntoString ("; ").toRawUTF8());
    }
}

void spettroELivelli()
{
    titolo ("SPETTRO E LIVELLI con segnali noti");
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& [hz, livello] : { std::pair<double, double> { 100.0, -12.0 }, { 1000.0, 0.0 }, { 43.7, -20.0 }, { 5000.0, -40.0 } })
        {
            Scena s (1.0, 0, fs);
            s.metti (par::bypass, 1.0f);              // B: esce esattamente cio' che entra
            const double f = hz, a = std::pow (10.0, livello / 20.0);
            s.suona (1.3, [f, a] (double t) { return static_cast<float> (sinusoide (f, a, t)); });
            auto* v = s.vista<VistaSpettro>();
            float massimo = -200.0f;
            double dove = 0.0;
            for (float x = 0.25f; x < 318.0f; x += 0.5f)
                if (const float m = v->getMostrato (0, tema::spettro::hzDi (x)); m > massimo + 0.001f) { massimo = m; dove = tema::spettro::hzDi (x); }
            const double mezzaColonna = tema::spettro::hzDi (tema::spettro::xDi (hz) + 0.5f) - hz;
            const double rum = static_cast<double> (v->getMostrato (1, hz));
            const auto* l = s.vista<Livelli>();
            const bool ok = std::abs (static_cast<double> (massimo) - livello) < limiti::spettroDb && std::abs (dove - hz) < mezzaColonna + limiti::spettroHz * hz && rum < -80.0
                            && std::abs (static_cast<double> (l->getPiccoDb()) - livello) < limiti::livelloDb && std::abs (static_cast<double> (l->getRmsDb()) - (livello - 3.0103)) < limiti::livelloDb;
            if (fs < 45000.0 || fs > 100000.0 || ! ok || hz < 500.0)
                prova (ok, "%6.0f Hz, seno %6.1f Hz %5.1f dBFS: spettro %.2f dB a %.1f Hz; picco %.2f dBFS, RMS %.2f dBFS", fs, hz, livello,
                       static_cast<double> (massimo), dove, static_cast<double> (l->getPiccoDb()), static_cast<double> (l->getRmsDb()));
        }
    // La prova sa fallire: un'analisi senza la correzione di Hann sbaglierebbe di 6 dB; il controllo vede 0,5 dB.
    {
        Analisi a;
        a.prepara (48000.0);
        Segnale u (16384), z (16384, 0.0f);
        double peggio = 0.0;
        for (int k = 0; k < 40; ++k)                 // fra una riga e l'altra della trasformata
        {
            const double hz = 200.0 + 0.0731 * 48000.0 / 16384.0 * k;
            for (std::size_t i = 0; i < u.size(); ++i) u[i] = static_cast<float> (sinusoide (hz, 0.5, static_cast<double> (i) / 48000.0));
            a.aggiungi (u.data(), z.data(), 16384);
            a.calcola();
            peggio = std::max (peggio, std::abs (static_cast<double> (a.livello (0, hz * 0.99, hz * 1.01)) + 6.0206));
        }
        const double sbagliato = std::abs (static_cast<double> (a.livello (0, 200.0, 212.0)) - dB (0.5 * std::pow (10.0, 0.5 / 20.0)));
        prova (peggio < limiti::spettroDb && sbagliato > limiti::spettroDb, "frequenze fra due righe: errore massimo %.3f dB; un errore di 0,5 dB verrebbe visto (%.2f)", peggio, sbagliato);
        // Due toni bassi vicini restano due.
        for (std::size_t i = 0; i < u.size(); ++i) u[i] = static_cast<float> (0.4 * std::sin (2.0 * base::pi * 50.0 * static_cast<double> (i) / 48000.0) + 0.4 * std::sin (2.0 * base::pi * 65.0 * static_cast<double> (i) / 48000.0));
        a.aggiungi (u.data(), z.data(), 16384);
        a.calcola();
        const float valle = a.livello (0, 57.0, 58.0), cima = std::min (a.livello (0, 49.0, 51.0), a.livello (0, 64.0, 66.0));
        prova (cima - valle > 12.0f, "bassi: 50 e 65 Hz ben separati (%.1f dB di valle)", static_cast<double> (cima - valle));
    }
    // Discesa uguale a 60, 30 e 20 quadri al secondo.
    std::array<float, 3> scesa {};
    int k = 0;
    for (const int fps : { 60, 30, 20 })
    {
        Scena s;
        s.metti (par::bypass, 1.0f);
        s.suona (1.0, [] (double t) { return static_cast<float> (sinusoide (100.0, 1.0, t)); });
        for (int i = 0; i < 1 * fps; ++i)             // un secondo senza audio
            s.quadro (1.0 / fps);
        scesa[static_cast<std::size_t> (k++)] = s.vista<VistaSpettro>()->getMostrato (0, 100.0);
    }
    prova (std::abs (scesa[0] - scesa[1]) < 1.6f && std::abs (scesa[0] - scesa[2]) < 1.6f && scesa[0] < -20.0f, "discesa indipendente dai quadri al secondo: %.1f / %.1f / %.1f dB dopo un secondo",
           static_cast<double> (scesa[0]), static_cast<double> (scesa[1]), static_cast<double> (scesa[2]));

    // Linea del filtro contro il rumble vero del motore, a basso livello.
    double peggio = 0.0;
    for (const auto& [cross, cut, tens] : { std::array<float, 3> { 180.0f, 130.0f, 0.0f }, { 300.0f, 90.0f, 0.5f }, { 120.0f, 400.0f, 0.0f }, { 240.0f, 200.0f, 1.0f } })
    {
        std::vector<double> scarti;
        for (const double hz : { 50.0, 80.0, 120.0, 180.0, 260.0 })
        {
            HypnosisCoreProcessor p (cartellaProva());
            p.setRateAndBufferSizeDetails (48000.0, 512);
            const auto m = [&p] (std::size_t i, float v) { auto* q = p.apvts.getParameter (par::voci[i].id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            m (par::hypnosis, 0.0f); m (par::rumbleMix, 1.0f); m (par::rumbleDuck, 0.0f); m (par::rumbleCrossover, cross); m (par::rumbleCutoff, cut); m (par::tension, tens); m (par::subPhaseLock, 0.0f);
            p.prepareToPlay (48000.0, 512);
            p.setVisualsActive (true);
            std::vector<float> u (512), r (512);
            juce::AudioBuffer<float> b (2, 512);
            juce::MidiBuffer midi;
            double e = 0.0;
            for (int q = 0; q < 200; ++q)
            {
                for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, static_cast<float> (sinusoide (hz, 0.004, (q * 512.0 + i) / 48000.0)));
                p.processBlock (b, midi);
                const int n = p.readSpectrumTap (u.data(), r.data(), 512);
                for (int i = 0; i < n && q >= 100; ++i) e += static_cast<double> (r[static_cast<std::size_t> (i)]) * static_cast<double> (r[static_cast<std::size_t> (i)]);
            }
            scarti.push_back (10.0 * std::log10 (e + 1e-30) - static_cast<double> (VistaSpettro::filtroDb (hz, static_cast<double> (cross), static_cast<double> (cut), tens)));
        }
        const auto [mi, ma] = std::minmax_element (scarti.begin(), scarti.end());
        peggio = std::max (peggio, *ma - *mi);
    }
    prova (peggio < limiti::filtroDb, "linea del filtro contro il rumble vero (4 regolazioni, 50-260 Hz): scarto massimo %.2f dB", peggio);

    // Meter: rosso solo oltre 0 dBFS, fermi a zero quando l'host smette di chiamare il motore.
    Scena s;
    s.metti (par::bypass, 1.0f);
    s.suona (0.5, [] (double t) { return static_cast<float> (sinusoide (200.0, 1.4, t)); });
    const float oltre = s.vista<Livelli>()->getPiccoDb();
    for (int i = 0; i < 180; ++i) s.quadro();
    prova (std::abs (static_cast<double> (oltre) - 2.92) < 0.15 && s.vista<Livelli>()->getPiccoDb() < -90.0f, "oltre 0 dBFS il picco vale %.2f dBFS; senza audio i livelli scendono (%.0f dB)",
           static_cast<double> (oltre), static_cast<double> (s.vista<Livelli>()->getPiccoDb()));

    // BPM, spia della chiave, riduzione e correlazione.
    Scena q (1.0, 0, 48000.0, true);
    q.metti (par::rumbleMix, 1.0f);
    const auto cassa = [] (double t) { const double x = std::fmod (t, 60.0 / 138.0); return static_cast<float> (0.8 * std::sin (2.0 * base::pi * 55.0 * x) * std::exp (-x / 0.1)); };
    q.suona (2.0, cassa);
    const bool spia = dynamic_cast<SceltaChiave*> (q.controllo ("scSource"))->getSegnale();
    const float corr = q.vista<Correlazione>()->getValore();
    const auto sync = q.ed->getScrittaBpm();
    q.t.conBpm = false;
    q.suona (0.1, cassa);
    prova (spia && std::abs (corr - q.p.getSubCorrelation()) < 0.12f && sync == "138.00 BPM  DAW SYNC" && q.ed->getScrittaBpm() == "138.00 BPM  NO SYNC",
           "spia della chiave accesa; correlazione mostrata %.2f, vera %.2f; \"%s\" e poi \"%s\"", static_cast<double> (corr), static_cast<double> (q.p.getSubCorrelation()), sync.toRawUTF8(), q.ed->getScrittaBpm().toRawUTF8());
}

//==================================================================================
void attrattore()
{
    titolo ("ATTRATTORE");
    // Il percorso raccolto e' quello del motore: un modulo a parte, con gli stessi parametri, passa per gli stessi punti.
    HypnosisCoreProcessor p (cartellaProva());
    p.setRateAndBufferSizeDetails (48000.0, 1024);
    auto* sinc = p.apvts.getParameter ("hypnosisSync");
    sinc->setValueNotifyingHost (0.0f);
    p.prepareToPlay (48000.0, 1024);
    p.setVisualsActive (true);
    HypnoticEngine solo;
    solo.prepare (48000.0, 512);
    solo.setSyncEnabled (false); // Il caos ingrandisce ogni differenza: servono i valori esatti del plugin, non 0,5 e 0,35 scritti a mano.
    solo.setRateHz (p.apvts.getRawParameterValue ("hypnosisRate")->load()); solo.setHypnosis (p.apvts.getRawParameterValue ("hypnosis")->load());
    solo.reset();
    juce::AudioBuffer<float> b (2, 1024), d (2, 256);
    juce::MidiBuffer m;
    std::vector<HypnosisCoreProcessor::PuntoAttrattore> punti (64);
    double errore = 0.0;
    int quanti = 0;
    for (int q = 0; q < 400; ++q)
    {
        b.clear();
        p.processBlock (b, m);
        const int n = p.readAttractorPath (punti.data(), 64);
        for (int i = 0; i < n; ++i, ++quanti)
        {
            d.clear();
            solo.process (d);
            const auto& vero = solo.getAttractorPoint();
            const auto& letto = punti[static_cast<std::size_t> (i)];
            errore = std::max ({ errore, std::abs (vero.x - static_cast<double> (letto.x)), std::abs (vero.y - static_cast<double> (letto.y)), std::abs (vero.z - static_cast<double> (letto.z)) });
        }
    }
    prova (quanti == 1600 && errore < 1e-6, "percorso vero: %d punti, differenza massima dal motore %.1e", quanti, errore);

    // La raccolta dei punti non cambia il suono di un solo bit.
    bool uguale = true;
    {
        HypnosisCoreProcessor a (cartellaProva()), c (cartellaProva());
        for (auto* x : { &a, &c })
        {
            x->setRateAndBufferSizeDetails (48000.0, 700);
            x->apvts.getParameter ("hypnosis")->setValueNotifyingHost (0.9f);
            x->apvts.getParameter ("chaosMode")->setValueNotifyingHost (1.0f);
            x->prepareToPlay (48000.0, 700);
        }
        c.setVisualsActive (true);
        juce::Random caso (5);
        juce::AudioBuffer<float> ba (2, 700), bc (2, 700);
        for (int q = 0; q < 300; ++q)
        {
            for (int i = 0; i < 700; ++i) for (int j = 0; j < 2; ++j) { const float v = caso.nextFloat() - 0.5f; ba.setSample (j, i, v); bc.setSample (j, i, v); }
            a.processBlock (ba, m);
            c.processBlock (bc, m);
            for (int j = 0; j < 2; ++j) uguale = uguale && std::memcmp (ba.getReadPointer (j), bc.getReadPointer (j), 700 * sizeof (float)) == 0;
        }
    }
    prova (uguale, "con la grafica attiva il suono e' identico bit per bit");

    Scena s;
    s.metti (par::hypnosis, 0.7f); s.metti (par::hypnosisRate, 2.0f);
    const auto muto = [] (double) { return 0.0f; };
    s.suona (3.0, muto);
    auto* v = s.vista<VistaAttrattore>();
    const auto a = s.foto();
    s.suona (0.5, muto);
    const auto c = s.foto();
    const int inMoto = diversi (a, c, tema::grigliaAttr, 1.0f);
    float x = 0, z = 0;
    s.p.getAttractorState (x, z);
    const double distanza = std::hypot (static_cast<double> (x - v->getTesta().x), static_cast<double> (z - v->getTesta().z));
    const auto fermoCon = [&] (std::size_t i, float val, float ritorno)
    {
        s.metti (i, val);
        s.suona (2.0, muto);
        const auto f1 = s.foto();
        s.suona (0.5, muto);
        const int d2 = diversi (f1, s.foto(), tema::grigliaAttr, 1.0f);
        const bool tenue = v->getVita() <= 0.0f;
        s.metti (i, ritorno);
        s.suona (1.0, muto);
        return d2 == 0 && tenue && v->getVita() > 0.9f;
    };
    const bool zero = fermoCon (par::hypnosis, 0.0f, 0.7f), inB = fermoCon (par::bypass, 1.0f, 0.0f);
    prova (inMoto > 300 && distanza < 0.35 && zero && inB, "in moto (%d pixel in mezzo secondo), testa a %.2f da quella vera (scala -1..+1, ritardo di pochi centesimi di secondo); fermo e tenue con Hypnosis a 0 e in B, poi riparte",
           inMoto, distanza);
    bool dentro = true;
    LorenzAttractor lungo { { 1.0, 1.0, 20.0 } };
    for (int i = 0; i < 400000; ++i)
    {
        lungo.avanza (0.01);
        const auto q = lungo.leggi();
        dentro = dentro && tema::grigliaAttr.contains (VistaAttrattore::proietta ({ static_cast<float> (q.x), static_cast<float> (q.y), static_cast<float> (q.z) }));
    }
    prova (dentro, "5000 orbite: la traiettoria resta sempre dentro il vetro");
}

//==================================================================================
int voceMenu (const juce::PopupMenu& m, const juce::String& testo, bool& viva, bool& segnata)
{
    for (juce::PopupMenu::MenuItemIterator i (m, true); i.next();)
        if (i.getItem().text == testo && i.getItem().subMenu == nullptr)
        {
            viva = i.getItem().isEnabled;
            segnata = i.getItem().isTicked;
            return i.getItem().itemID;
        }
    return 0;
}

void preset()
{
    titolo ("PRESET: barra, menu, riquadri (cartella di prova)");
    Scena s;
    auto& pm = s.p.presets;
    auto* b = s.vista<BarraPreset>();
    bool viva = false, segnata = false;
    {
        const auto m = b->creaMenu();
        int fabbrica = 0, banchi = 0, utente = 0;
        for (juce::PopupMenu::MenuItemIterator i (m, true); i.next();)
        {
            const auto& v = i.getItem();
            fabbrica += v.itemID >= BarraPreset::primoPreset ? 1 : 0;
            banchi += v.subMenu != nullptr ? 1 : 0;
            utente += v.text == "USER" ? 1 : 0;
        }
        int comandi = 0;
        for (const char* t : { "Save", "Save As...", "Import...", "Export..." }) comandi += voceMenu (m, t, viva, segnata) > 0 && viva ? 1 : 0;
        const bool rin = voceMenu (m, "Rename...", viva, segnata) > 0 && ! viva, del = voceMenu (m, "Delete...", viva, segnata) > 0 && ! viva;
        prova (fabbrica == 48 && banchi == 7 && utente == 1 && comandi == 4 && rin && del, "menu: %d preset di fabbrica, %d banchi compreso USER, comandi; Rename e Delete spenti sui preset di fabbrica", fabbrica, banchi);
    }
    const auto scegliPreset = [&] (const juce::String& n) { const int id = voceMenu (b->creaMenu(), n, viva, segnata); if (id > 0) b->esegui (id); return id > 0; };
    const bool caricato = scegliPreset ("DEEP BUNKER RUMBLE") && b->getScritta() == "DEEP BUNKER RUMBLE" && std::abs (s.vale (par::tension) - pm.getFactoryValues (pm.getCurrentIndex())[par::tension]) < 1e-5f;
    voceMenu (b->creaMenu(), "DEEP BUNKER RUMBLE", viva, segnata);
    const int qui = pm.getCurrentIndex();
    s.clic ({ 740.0f, 33.0f });
    const int dopo = pm.getCurrentIndex();
    s.clic ({ 536.0f, 33.0f });
    prova (caricato && segnata && dopo == qui + 1 && pm.getCurrentIndex() == qui, "scelta dal menu con segno sul preset attivo; frecce avanti e indietro con il mouse");
    s.trascina ({ 615.3f, 305.5f }, { 615.3f, 280.0f });
    s.quadro();
    prova (b->getScritta() == "DEEP BUNKER RUMBLE *", "preset cambiato: compare il segno (\"%s\")", b->getScritta().toRawUTF8());

    const auto rispondi = [&] (const char* scritto, bool si)
    {
        auto* r = b->getRiquadro();
        if (r == nullptr || ! r->isVisible()) return juce::String ("NESSUN RIQUADRO");
        const auto t = r->getContenuto().titolo + "|" + r->getContenuto().messaggio;
        if (scritto != nullptr && r->getCampo() != nullptr) r->getCampo()->setText (scritto, false);
        r->chiudi (si);
        s.quadro();
        return t;
    };
    b->esegui (BarraPreset::salva);                       // su un preset di fabbrica diventa Save As
    const auto t1 = rispondi ("PROVA UNO", true);
    const float tens = s.vale (par::tension);
    gira (5);
    const bool salvato = b->getScritta() == "PROVA UNO" && cartellaProva().getChildFile ("PROVA UNO.hypnosis").existsAsFile() && b->getRiquadro() == nullptr;
    prova (t1.startsWith ("Save preset as|") && salvato, "Save su un preset di fabbrica chiede il nome e salva fra i personali");
    s.metti (par::tension, 0.11f);
    b->esegui (BarraPreset::salva);
    const auto t2 = rispondi (nullptr, false);            // no: il file resta com'era
    pm.loadPreset (pm.getCurrentIndex());
    const bool intatto = std::abs (s.vale (par::tension) - tens) < 1e-4f;
    s.metti (par::tension, 0.11f);
    b->esegui (BarraPreset::salva);
    rispondi (nullptr, true);
    pm.loadPreset (pm.getCurrentIndex());
    prova (t2.startsWith ("Replace preset?|") && intatto && std::abs (s.vale (par::tension) - 0.11f) < 1e-4f, "sovrascrittura solo dopo conferma: con No resta il vecchio, con Si diventa il nuovo");
    b->esegui (BarraPreset::rinomina);
    rispondi ("PROVA DUE", true);
    const bool rinominato = b->getScritta() == "PROVA DUE" && cartellaProva().getChildFile ("PROVA DUE.hypnosis").existsAsFile() && ! cartellaProva().getChildFile ("PROVA UNO.hypnosis").existsAsFile();
    const auto fuori = cartellaProva().getChildFile ("esportato").withFileExtension (".hypnosis");
    b->esportaFile (fuori);
    const bool esportato = fuori.existsAsFile();
    b->importaFile (fuori);
    const bool importato = b->getRiquadro() == nullptr || ! b->getRiquadro()->isVisible();
    prova (rinominato && esportato && importato, "rinomina, esporta e importa (\"%s\")", b->getScritta().toRawUTF8());
    const auto rotto = cartellaProva().getChildFile ("rotto.txt");
    rotto.replaceWithText ("ciao");
    b->importaFile (rotto);
    const auto t3 = rispondi (nullptr, true);
    b->esegui (BarraPreset::salvaCome);
    const auto t4 = rispondi ("...", true);
    const auto t5 = b->getRiquadro() != nullptr && b->getRiquadro()->isVisible() ? rispondi (nullptr, true) : juce::String ("nessuno");
    prova (t3.contains ("not a HYPNOSIS CORE preset") && t4.startsWith ("Save preset as") && t5.startsWith ("Preset|") && t5.length() > 12, "errori mostrati: \"%s\"; \"%s\"", t3.toRawUTF8(), t5.toRawUTF8());

    pm.cestino = [] (const juce::File& f) { return f.deleteFile(); };     // mai il Cestino vero durante le prove
    int eliminati = 0;
    for (int giro = 0; giro < 10 && pm.getNumPresets() > PresetManager::getNumFactoryPresets(); ++giro)
    {
        pm.loadPreset (pm.getNumPresets() - 1);
        const int prima = pm.getNumPresets();
        b->esegui (BarraPreset::elimina);
        rispondi (nullptr, false);
        const bool resta = pm.getNumPresets() == prima;
        b->esegui (BarraPreset::elimina);
        rispondi (nullptr, true);
        eliminati += resta && pm.getNumPresets() == prima - 1 ? 1 : 0;
    }
    prova (eliminati >= 1 && pm.getNumPresets() == 48, "eliminazione solo dopo conferma (%d preset di prova tolti)", eliminati);
    // Tastiera nel riquadro: Esc annulla, Invio conferma, e nessun tasto arriva ai controlli sotto.
    b->esegui (BarraPreset::salvaCome);
    s.tasto (juce::KeyPress::escapeKey);
    gira (5);                                         // JUCE avvisa di Esc e Invio al giro dopo
    const bool chiuso = b->getRiquadro() == nullptr || ! b->getRiquadro()->isVisible();
    b->esegui (BarraPreset::salvaCome);
    s.scrivi ("DA TASTIERA");
    s.tasto (juce::KeyPress::returnKey);
    gira (5);
    const bool conInvio = cartellaProva().getChildFile ("DA TASTIERA.hypnosis").existsAsFile();
    prova (chiuso && conInvio, "tastiera: Esc annulla (%d), si scrive il nome e Invio salva (%d, \"%s\")", chiuso ? 1 : 0, conInvio ? 1 : 0, b->getScritta().toRawUTF8());
    for (const char* n : { "DA TASTIERA.hypnosis", "esportato.hypnosis", "rotto.txt" }) cartellaProva().getChildFile (n).deleteFile();
}

//==================================================================================
void stato()
{
    titolo ("STATO E GRANDEZZA DELLA FINESTRA");
    juce::MemoryBlock chiusa, aperta;
    const SchermiFinti grande { { 1920, 1040, 1.0 } };
    {
        Scena s (1.0, Scena::naturale);
        s.metti (par::tension, 0.724f); s.metti (par::cavityModel, 2.0f); s.metti (par::bypass, 1.0f);
        const int larga = s.ed->getWidth(), alta = s.ed->getHeight();
        s.p.getStateInformation (aperta);
        s.allarga (1601);
        s.p.getStateInformation (chiusa);
        const auto a = juce::String::fromUTF8 (static_cast<const char*> (aperta.getData()), static_cast<int> (aperta.getSize()));
        juce::ignoreUnused (a);
        prova (larga == 1232 && alta == 634, "la finestra predefinita su uno schermo grande e' %d x %d", larga, alta);
        s.chiudi();
    }
    {
        Scena s;
        const auto prima = s.foto();
        s.p.setStateInformation (chiusa.getData(), static_cast<int> (chiusa.getSize()));      // con la finestra aperta
        gira (2);
        s.quadro();
        const int cambiati = diversi (prima, s.foto(), { 0, 0, 1232, 634 }, 1.0f);
        const bool valori = std::abs (s.vale (par::tension) - 0.724f) < 1e-5f && juce::roundToInt (s.vale (par::cavityModel)) == 2 && s.vale (par::bypass) > 0.5f;
        s.chiudi();
        s.apri (1.0, Scena::naturale);
        prova (valori && cambiati > 2000 && s.ed->getWidth() == 1601, "stato con la finestra aperta: controlli aggiornati (%d pixel); alla riapertura larga %d", cambiati, s.ed->getWidth());
    }
    {
        HypnosisCoreProcessor p (cartellaProva());
        p.setStateInformation (chiusa.getData(), static_cast<int> (chiusa.getSize()));
        const int w = p.larghezzaFinestra.load();
        juce::MemoryBlock ancora;
        p.getStateInformation (ancora);
        const juce::String cattivo = juce::String::fromUTF8 (static_cast<const char*> (chiusa.getData()), static_cast<int> (chiusa.getSize())).replace ("window=1601", "window=999999999");
        p.setStateInformation (cattivo.toRawUTF8(), static_cast<int> (cattivo.getNumBytesAsUTF8()));
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
        prova (w == 1601 && ancora == chiusa && e->getWidth() <= 2464 && e->getWidth() >= 924, "a finestra chiusa lo stato si rilegge identico; una larghezza assurda resta nei limiti (%d)", e->getWidth());
        e.reset();
        gira();
    }
    Scena s;
    s.allarga (924);
    const bool piccola = s.ed->getWidth() == 924 && s.ed->getHeight() == 476;
    s.allarga (2464);
    prova (piccola && s.ed->getWidth() == 2464 && s.ed->getHeight() == 1268 && s.ed->isResizable(), "ridimensionabile da 924 x 476 a 2464 x 1268");
}

//==================================================================================
/** E020 - i numeri e la legenda dello spettro non devono mai essere toccati da una curva, con nessun segnale. */
/** La trasformata della vista contro quella di JUCE, su rumore, alle tre lunghezze usate (48, 96 e 192 kHz). */
/** La finestrella numero n fra i menu aperti (0 = il primo, 1 = il suo sottomenu). */
juce::Component* menuAperto (juce::Component& ed, int n)
{
    for (auto* c : ed.getChildren())
        if (dynamic_cast<Pezzo*> (c) == nullptr && dynamic_cast<juce::TooltipWindow*> (c) == nullptr && c->isVisible() && c->getNumChildComponents() > 3 && n-- == 0)
            return c;
    return nullptr;
}

#if JUCE_WINDOWS
/** Un programma ospite come Live: finestra nativa estranea a JUCE, mai mostrata, con un pezzo suo che ha il fuoco e l'editor del plugin come figlio.
    I tasti si consegnano a chi ha il fuoco nativo, come fa Windows. */
struct Ospite
{
    static LRESULT CALLBACK riceve (HWND h, UINT m, WPARAM w, LPARAM l)
    {
        if (m == WM_KEYDOWN)
        {
            ++tasti();
            ultimo() = static_cast<int> (w);
        }
        return DefWindowProcW (h, m, w, l);
    }
    static int& tasti()  { static int n = 0; return n; }
    static int& ultimo() { static int n = 0; return n; }

    Ospite()
    {
        WNDCLASSW c {};
        c.lpfnWndProc = riceve;
        c.hInstance = GetModuleHandleW (nullptr);
        c.lpszClassName = L"HypnosisProvaOspite";
        RegisterClassW (&c);
        radice = CreateWindowExW (0, c.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 1400, 800, nullptr, nullptr, c.hInstance, nullptr);
        suo = CreateWindowExW (0, c.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 1300, 0, 50, 50, radice, nullptr, c.hInstance, nullptr);
        altro = CreateWindowExW (0, c.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 1300, 60, 50, 50, radice, nullptr, c.hInstance, nullptr);
        SetFocus (suo);
        prima = GetFocus() == suo;
        apri();
    }
    ~Ospite()
    {
        chiudi();
        DestroyWindow (radice);
        UnregisterClassW (L"HypnosisProvaOspite", GetModuleHandleW (nullptr));
    }
    void apri()
    {
        ed.reset (dynamic_cast<HypnosisCoreEditor*> (p.createEditor()));
        ed->setSize (1232, 634);
        cornice = std::make_unique<juce::Component>();
        cornice->setSize (1232, 634);
        cornice->addAndMakeVisible (*ed);
        cornice->setVisible (true);
        cornice->addToDesktop (0, radice);
        nostra = static_cast<HWND> (cornice->getPeer()->getNativeHandle());
    }
    void chiudi()
    {
        ed.reset();
        cornice.reset();
        gira (30);
    }
    template <typename T> T* vista() { for (auto* c : ed->getChildren()) if (auto* v = dynamic_cast<T*> (c)) return v; return nullptr; }
    void clic (Punto c, bool destro = false)
    {
        // Con la finestra nascosta Windows non sa quale pezzo c'e' sotto il mouse: il clic si consegna al controllo.
        // Il percorso completo del mouse in JUCE e' nella prova tastieraDeiMenu.
        SendMessageW (nostra, WM_MOUSEACTIVATE, reinterpret_cast<WPARAM> (radice), MAKELPARAM (HTCLIENT, destro ? WM_RBUTTONDOWN : WM_LBUTTONDOWN));
        auto* sotto = ed->getComponentAt ((c * ed->scala()).roundToInt());
        const auto ora = juce::Time::getCurrentTime();
        const juce::ModifierKeys bottone (destro ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier);
        const auto dove = sotto->getLocalPoint (ed.get(), c * ed->scala());
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), dove, bottone, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sotto, sotto, ora, dove, ora, 1, false);
        sotto->mouseDown (e);
        sotto->mouseUp (e);
    }
    void premi (int tasto)
    {
        if (const HWND f = GetFocus())
            PostMessageW (f, WM_KEYDOWN, static_cast<WPARAM> (tasto), static_cast<LPARAM> (MapVirtualKeyW (static_cast<UINT> (tasto), 0)) << 16 | 1);
        MSG m;
        while (PeekMessageW (&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE))
        {
            TranslateMessage (&m);
            DispatchMessageW (&m);
        }
    }
    bool spazioAllHost() { const int n = tasti(); premi (VK_SPACE); return tasti() == n + 1 && ultimo() == VK_SPACE; }
    int menuVisibili() const
    {
        int n = 0;
        for (auto* c : ed->getChildren())
            n += dynamic_cast<Pezzo*> (c) == nullptr && dynamic_cast<juce::TooltipWindow*> (c) == nullptr && dynamic_cast<juce::ResizableCornerComponent*> (c) == nullptr && c->isVisible() && c->getNumChildComponents() > 0 ? 1 : 0;
        return n;
    }

    HypnosisCoreProcessor p { cartellaProva() };
    HWND radice = nullptr, suo = nullptr, altro = nullptr, nostra = nullptr;
    std::unique_ptr<juce::Component> cornice;
    std::unique_ptr<HypnosisCoreEditor> ed;
    bool prima = false;
};

/** Menu, riquadri e campi dentro un ospite: i tasti arrivano finche' servono, poi il fuoco torna a chi l'aveva (E034). */
void tastieraInOspite()
{
    titolo ("TASTIERA dentro un programma ospite: editor figlio di una finestra estranea che ha il fuoco");
    Ospite o;
    prova (o.prima && GetFocus() == o.suo && ! IsWindowVisible (o.radice), "aprendo la finestra del plugin il fuoco resta all'ospite; niente sullo schermo");
    const Punto barra { 638.0f, 33.0f }, chiave { 1137.0f, 427.0f }, manopola { 615.3f, 305.5f };
    struct Caso { const char* nome; Punto dove; bool destro; };
    for (const auto& c : { Caso { "preset", barra, false }, Caso { "SC AUTO", chiave, false }, Caso { "tasto destro", manopola, true } })
    {
        SetFocus (o.suo);
        o.clic (c.dove, c.destro);
        const bool aperto = o.menuVisibili() == 1, preso = GetFocus() == o.nostra;
        const int n = Ospite::tasti();
        o.premi (VK_DOWN);
        const bool freccia = Ospite::tasti() == n;
        o.premi (VK_ESCAPE);
        const bool chiuso = o.menuVisibili() == 0 && Ospite::tasti() == n;
        juce::PopupMenu::dismissAllActiveMenus();
        gira (30);
        const bool reso = GetFocus() == o.suo, spazio = o.spazioAllHost();
        prova (aperto && preso && freccia && chiuso && reso && spazio, "menu %s aperto col mouse (%d): fuoco preso (%d), freccia al menu (%d), Esc lo chiude (%d); poi fuoco reso (%d) e spazio all'ospite (%d)",
               c.nome, aperto ? 1 : 0, preso ? 1 : 0, freccia ? 1 : 0, chiuso ? 1 : 0, reso ? 1 : 0, spazio ? 1 : 0);
    }
    auto& preset = o.p.presets;
    const auto finisci = [] { juce::PopupMenu::dismissAllActiveMenus(); gira (30); };
    {
        // Secondo banco, terza voce, Invio.
        SetFocus (o.suo);
        preset.loadPreset (0);
        o.clic (barra);
        o.premi (VK_LEFT);                                 // con il menu aperto non deve cambiare preset sotto
        const int ferma = preset.getCurrentIndex();
        for (const int t : { VK_DOWN, VK_DOWN, VK_RIGHT, VK_DOWN, VK_DOWN, VK_RETURN }) o.premi (t);
        gira (30);
        const int atteso = preset.getPresetsInBank (preset.getBanks()[1])[2], avuto = preset.getCurrentIndex();
        finisci();
        prova (ferma == 0 && avuto == atteso && GetFocus() == o.suo && o.spazioAllHost(), "preset scelto con frecce e Invio: %d (atteso %d), freccia sinistra innocua (%d); fuoco reso", avuto, atteso, ferma);
    }
    {
        SetFocus (o.suo);
        preset.loadPreset (0);
        o.clic (chiave);
        for (const int t : { VK_DOWN, VK_DOWN, VK_RETURN }) o.premi (t);
        gira (30);
        const int v = juce::roundToInt (o.p.apvts.getRawParameterValue ("scSource")->load());
        finisci();
        prova (v == 1 && GetFocus() == o.suo && o.spazioAllHost(), "chiave scelta con frecce e Invio: %d (attesa 1); fuoco reso", v);
    }
    {
        // Dal menu a "Save As...": il campo del nome prende la tastiera, alla chiusura torna all'ospite.
        SetFocus (o.suo);
        o.clic (barra);
        for (const int t : { VK_UP, VK_UP, VK_UP, VK_RETURN }) o.premi (t);
        gira (30);
        auto* q = o.vista<BarraPreset>()->getRiquadro();
        const bool aperto = q != nullptr && q->isVisible() && GetFocus() == o.nostra;
        finisci();
        o.premi (VK_ESCAPE);
        gira (30);
        const bool chiuso = o.vista<BarraPreset>()->getRiquadro() == nullptr;
        if (! chiuso) { q->chiudi (false); gira (30); }
        prova (aperto && chiuso && GetFocus() == o.suo && o.spazioAllHost(), "Save As dal menu: riquadro con la tastiera (%d), Esc lo chiude (%d); fuoco reso (%d)", aperto ? 1 : 0, chiuso ? 1 : 0, GetFocus() == o.suo ? 1 : 0);
    }
    {
        SetFocus (o.suo);
        o.clic ({ 615.3f, 445.0f });
        const bool preso = GetFocus() == o.nostra;
        for (const int t : { 0x34, 0x32, VK_RETURN }) o.premi (t);
        gira (30);
        const double v = static_cast<double> (o.p.apvts.getRawParameterValue ("tension")->load());
        prova (preso && std::abs (v - 0.42) < 0.002 && GetFocus() == o.suo && o.spazioAllHost(), "valore scritto a mano (%.2f, atteso 0.42) e Invio: fuoco reso (%d)", v, GetFocus() == o.suo ? 1 : 0);
    }
    {
        // Mentre il menu e' aperto l'utente va altrove nell'ospite: nessun furto alla chiusura.
        SetFocus (o.suo);
        o.clic (barra);
        const bool preso = GetFocus() == o.nostra;
        SetFocus (o.altro);
        finisci();
        prova (preso && GetFocus() == o.altro, "fuoco spostato dall'utente a menu aperto: resta dove l'ha messo (%d)", GetFocus() == o.altro ? 1 : 0);
    }
    {
        // Fuoco nella finestra principale della DAW, separata da quella del plugin; poi in nessuna.
        const HWND principale = CreateWindowExW (0, L"HypnosisProvaOspite", L"", WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        SetFocus (principale);
        o.clic (barra);
        const bool preso = GetFocus() == o.nostra;
        o.premi (VK_ESCAPE);
        finisci();
        const bool reso = GetFocus() == principale && o.spazioAllHost();
        SetFocus (nullptr);
        o.clic (barra);
        const bool preso2 = GetFocus() == o.nostra;
        o.premi (VK_ESCAPE);
        finisci();
        const bool cornice = GetFocus() == o.radice && o.spazioAllHost();
        DestroyWindow (principale);
        prova (preso && reso && preso2 && cornice, "fuoco nella finestra principale separata: reso a lei (%d); se non l'aveva nessuno, alla cornice della DAW (%d)", reso ? 1 : 0, cornice ? 1 : 0);
    }
    {
        // Chi lavora con la tastiera nel plugin ci resta.
        SetFocus (o.suo);
        o.vista<BarraPreset>()->grabKeyboardFocus();
        o.premi (VK_RETURN);
        const bool aperto = o.menuVisibili() == 1;
        o.premi (VK_ESCAPE);
        gira (30);
        finisci();
        prova (aperto && GetFocus() == o.nostra && o.vista<BarraPreset>()->hasKeyboardFocus (false), "menu aperto con la tastiera dal plugin: alla chiusura il fuoco resta sulla barra dei preset");
    }
    {
        // Finestra del plugin chiusa con il menu ancora aperto.
        SetFocus (o.suo);
        o.clic (barra);
        const bool preso = GetFocus() == o.nostra;
        o.chiudi();
        const bool reso = GetFocus() == o.suo;
        finisci();
        o.apri();
        prova (preso && reso && GetFocus() == o.suo, "finestra chiusa a menu aperto: fuoco reso (%d); riaperta, non lo ruba", reso ? 1 : 0);
    }
}
#elif JUCE_MAC
/** Un ospite come Live o Logic: finestra nativa mai mostrata, con una vista sua che ha il fuoco e la vista del plugin come figlia. */
struct Ospite
{
    template <typename Risposta, typename... Dati>
    static Risposta manda (id a, const char* messaggio, Dati... dati)
    {
        return reinterpret_cast<Risposta (*) (id, SEL, Dati...)> (objc_msgSend) (a, sel_registerName (messaggio), dati...);
    }
    static id vista (const juce::Component& c) { return static_cast<id> (c.getWindowHandle()); }

    Ospite()
    {
        ed.reset (dynamic_cast<HypnosisCoreEditor*> (p.createEditor()));
        ed->setSize (1232, 634);
        radice.setSize (1400, 700);
        radice.addToDesktop (0);                           // invisibile: niente sullo schermo e nessun fuoco preso da sola
        suo.setSize (50, 50);
        suo.setVisible (true);
        suo.addToDesktop (0, vista (radice));
        cornice.setSize (1232, 634);
        cornice.addAndMakeVisible (*ed);
        cornice.setVisible (true);
        cornice.addToDesktop (0, vista (radice));
        manda<BOOL> (finestra(), "makeFirstResponder:", vista (suo));
    }
    id finestra() const       { return manda<id> (vista (radice), "window"); }
    id chiHaIlFuoco() const   { return manda<id> (finestra(), "firstResponder"); }

    HypnosisCoreProcessor p { cartellaProva() };
    juce::Component radice, suo, cornice;                  // l'editor si distrugge prima della cornice, la radice per ultima
    std::unique_ptr<HypnosisCoreEditor> ed;
};

/** Il ramo Mac di Tastiera.cpp con viste vere: aprendo un menu il fuoco passa al plugin, chiudendolo torna alla vista dell'ospite (E034). */
void tastieraInOspite()
{
    titolo ("TASTIERA dentro un programma ospite: vista del plugin in una finestra che ha gia' il fuoco altrove");
    Ospite o;
    const bool prima = o.chiHaIlFuoco() == Ospite::vista (o.suo);
    const Punto dove = Punto { 1137.0f, 427.0f } * o.ed->scala();
    auto* sotto = o.ed->getComponentAt (dove.roundToInt());
    const auto qui = sotto->getLocalPoint (o.ed.get(), dove);
    const auto ora = juce::Time::getCurrentTime();
    const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), qui, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                              0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sotto, sotto, ora, qui, ora, 1, false);
    sotto->mouseDown (e);
    sotto->mouseUp (e);
    const bool preso = o.chiHaIlFuoco() == Ospite::vista (o.cornice);
    juce::PopupMenu::dismissAllActiveMenus();
    gira (30);
    const bool reso = o.chiHaIlFuoco() == Ospite::vista (o.suo);
    prova (prima && preso && reso, "menu SC AUTO: fuoco all'ospite (%d), a menu aperto al plugin (%d), poi reso alla vista che l'aveva (%d)", prima ? 1 : 0, preso ? 1 : 0, reso ? 1 : 0);
}
#else
void tastieraInOspite() {}
#endif

/** Come sopra senza finestre vere, su ogni sistema: chi apre col mouse chiede la tastiera, chi chiude la lascia (E034). */
void tastieraDeiMenu()
{
    titolo ("TASTIERA dei menu aperti col mouse");
    struct Caso { const char* nome; Punto dove; bool destro; };
    for (const auto& c : { Caso { "preset", { 638.0f, 33.0f }, false }, Caso { "SC AUTO", { 1137.0f, 427.0f }, false }, Caso { "tasto destro", { 615.3f, 305.5f }, true } })
    {
        Scena s;
        juce::Component::unfocusAllComponents();
        s.lastra().fuoco = false;
        const auto dentro = [&s] { const auto* f = juce::Component::getCurrentlyFocusedComponent(); return f != nullptr && s.ed->isParentOf (f); };
        const bool prima = dentro();
        s.clic (c.dove, c.destro);
        const bool durante = s.lastra().fuoco && dentro();
        s.tasto (juce::KeyPress::escapeKey);
        juce::PopupMenu::dismissAllActiveMenus();
        gira (30);
        const bool dopo = dentro();
        prova (! prima && durante && ! dopo, "menu %s: tastiera prima %d, a menu aperto %d, dopo %d", c.nome, prima ? 1 : 0, durante ? 1 : 0, dopo ? 1 : 0);
    }
}

/** Schermi piccoli, scalati, piu' di uno o nessuno: la finestra ci sta intera, risponde all'host, ricorda la grandezza, e il menu si percorre tutto (E032). */
void schermiPiccoli()
{
    titolo ("SCHERMI: piccoli, scalati, piu' di uno, nessuno (simulati)");
    struct Caso { const char* nome; SchermiFinti::Uno schermo; int larga; };
    for (const auto& c : { Caso { "1024 x 768, Mac con Dock", { 1024, 665, 1.0 }, 993 }, Caso { "1366 x 768", { 1366, 728, 1.0 }, 1232 }, Caso { "1366 x 768 al 125 %", { 1093, 582, 1.25 }, 1018 },
                           Caso { "1920 x 1080 al 200 %", { 960, 500, 2.0 }, 874 }, Caso { "800 x 600", { 800, 560, 1.0 }, 776 } })
    {
        const SchermiFinti finto { c.schermo };
        Scena s (c.schermo.scala, Scena::naturale);
        const int w = s.ed->getWidth(), h = s.ed->getHeight();
        const bool dentro = w <= c.schermo.larga && h <= juce::roundToInt (0.9 * c.schermo.alta) + 1;      // un decimo resta alla cornice del programma
        const bool giuste = w == c.larga && std::abs (h - w * 634.0 / 1232.0) <= 0.51;
        // Ogni parametro cambiato dall'host si vede, nel punto dove il controllo sta davvero.
        const float scala = s.ed->scala() * static_cast<float> (c.schermo.scala);
        int minimo = 1000000, muti = 0;
        juce::String chi;
        for (const auto& v : matrice())
        {
            auto* k = s.controllo (v.i == par::cavityModel ? juce::String (par::voci[v.i].id) + ".1" : juce::String (par::voci[v.i].id));
            auto& q = k->getParametro();
            const auto a = s.foto();
            q.setValueNotifyingHost (v.i == par::cavityModel ? 0.5f : q.getDefaultValue() > 0.5f ? 0.0f : 1.0f);
            gira (2);
            s.quadro (0.1);
            const int n = diversi (a, s.foto(), k->getArea(), scala);
            q.setValueNotifyingHost (q.getDefaultValue());
            gira (2);
            s.quadro (0.1);
            const int resto = diversi (a, s.foto(), k->getArea(), scala);
            minimo = std::min (minimo, n);
            if (n <= 20 || resto != 0) { ++muti; chi << " " << par::voci[v.i].id; }
        }
        prova (dentro && giuste && muti == 0, "%-25s area utile %d x %d: finestra %d x %d (attesa larga %d), intera e in proporzione; 20 controlli seguono l'host (almeno %d pixel)%s",
               c.nome, c.schermo.larga, c.schermo.alta, w, h, c.larga, minimo, chi.toRawUTF8());
    }
    {
        // La grandezza scelta resta scritta nello stato anche se oggi lo schermo e' piccolo.
        HypnosisCoreProcessor p (cartellaProva());
        p.larghezzaFinestra.store (1601);
        const auto apre = [&p] { const std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); return e->getWidth(); };
        int piccolo = 0, dopo = 0, grande = 0, dueGrandi = 0, dueNuova = 0, nessuno = 0;
        { const SchermiFinti f { { 1024, 665, 1.0 } }; piccolo = apre(); dopo = p.larghezzaFinestra.load(); }
        { const SchermiFinti f { { 1920, 1040, 1.0 } }; grande = apre(); }
        prova (piccolo == 993 && dopo == 1601 && grande == 1601, "grandezza scelta 1601: su schermo piccolo si apre larga %d e la scelta resta %d; tornando allo schermo grande %d", piccolo, dopo, grande);
        { const SchermiFinti f { { 1093, 582, 1.25 }, { 1920, 1040, 1.0 } }; dueGrandi = apre(); p.larghezzaFinestra.store (0); dueNuova = apre(); }
        prova (dueGrandi == 1601 && dueNuova == 1018, "portatile piu' schermo esterno: la grandezza scelta sull'esterno torna (%d); la prima volta conta quello principale (%d)", dueGrandi, dueNuova);
        { const SchermiFinti f {}; nessuno = apre(); }
        prova (nessuno == 1232, "nessuno schermo collegato: si apre lo stesso, larga %d", nessuno);
        gira();
    }
    // Menu piu' alto dello schermo: con la rotella ogni voce si vede intera.
    for (const int alta : { 665, 300 })
    {
        const SchermiFinti finto { { 1024, alta, 1.0 } };
        Scena s (1.0, 2464);
        s.vista<BarraPreset>()->apriMenu();
        auto* m = menuAperto (*s.ed, 0);
        int voci = 0, somma = 0, alto = 0;
        std::set<const juce::Component*> viste;
        if (m != nullptr)
        {
            voci = m->getNumChildComponents();
            alto = m->getHeight();
            for (const auto* c : m->getChildren()) somma += c->getHeight();
            const Punto dentro = (m->getPosition() + juce::Point<int> (m->getWidth() / 2, m->getHeight() / 2)).toFloat() / s.ed->scala();
            for (int k = 0; k < 40; ++k)
            {
                for (const auto* c : m->getChildren()) if (m->getLocalBounds().contains (c->getBounds())) viste.insert (c);
                s.rotella (dentro, -0.2f);
            }
        }
        const bool intera = m != nullptr && m->getY() >= 0 && m->getBottom() <= alta;
        juce::PopupMenu::dismissAllActiveMenus();
        gira (30);
        prova (intera && somma > alto && static_cast<int> (viste.size()) == voci, "schermo alto %d, menu di %d punti in %d: con la rotella si vedono intere %d voci su %d", alta, somma, alto, static_cast<int> (viste.size()), voci);
    }
    // Con la tastiera serve una finestra vera del sistema: creata, mai mostrata. La voce scelta resta sempre in vista e fuori dalle frecce di scorrimento.
    for (const int larga : { 2464, 1232 })
        for (const bool banco : { false, true })
        {
            const SchermiFinti finto { { 1024, 260, 1.0 } };
            HypnosisCoreProcessor p (cartellaProva());
            std::unique_ptr<HypnosisCoreEditor> ed (dynamic_cast<HypnosisCoreEditor*> (p.createEditor()));
            ed->setSize (larga, juce::roundToInt (larga * 634.0 / 1232.0));
            juce::Component nascosta;
            nascosta.setSize (ed->getWidth(), ed->getHeight());
            nascosta.addAndMakeVisible (*ed);
            nascosta.addToDesktop (0);
            BarraPreset* b = nullptr;
            for (auto* c : ed->getChildren()) if (auto* x = dynamic_cast<BarraPreset*> (c)) b = x;
            b->apriMenu();
            const auto premi = [&] (int t) { nascosta.getPeer()->handleKeyPress (juce::KeyPress (t)); b->controlla(); };
            if (banco) { premi (juce::KeyPress::downKey); premi (juce::KeyPress::rightKey); }
            auto* m = menuAperto (*ed, banco ? 1 : 0);
            juce::StringArray nomi;
            int fuori = 0, passi = 0;
            for (int k = 0; m != nullptr && k < 40; ++k)
            {
                premi (k < 20 ? juce::KeyPress::downKey : juce::KeyPress::upKey);
                const int n = m->getNumChildComponents();
                for (auto* c : m->getChildren())
                    if (auto* h = c->getAccessibilityHandler(); h != nullptr && h->getCurrentState().isSelected())
                    {
                        ++passi;
                        nomi.addIfNotAlreadyThere (h->getTitle());
                        const bool coperta = (c->getY() < 24 && m->getChildComponent (0)->getY() < 0) || (c->getBottom() > m->getHeight() - 24 && m->getChildComponent (n - 1)->getBottom() > m->getHeight());
                        fuori += m->getLocalBounds().contains (c->getBounds()) && ! coperta ? 0 : 1;
                    }
            }
            const int attese = banco ? 8 : 11;            // spente escluse: Rename e Delete
            const bool mostrata = nascosta.isVisible();
            juce::PopupMenu::dismissAllActiveMenus();
            gira (30);
            nascosta.removeFromDesktop();
            prova (passi == 40 && fuori == 0 && nomi.size() == attese && ! mostrata, "tastiera nel menu %s al %d %%, schermo alto 260: %d voci su %d, in vista %d volte su %d (40 tasti, giu' e su)",
                   banco ? "di un banco" : "dei preset", juce::roundToInt (larga / 12.32), nomi.size(), attese, passi - fuori, passi);
        }
}

void trasformata()
{
    for (const int ordine : { 14, 15, 16 })
    {
        const int n = 1 << ordine;
        const juce::dsp::FFT vera (ordine);
        Trasformata nostra;
        nostra.prepara (n);
        std::vector<juce::dsp::Complex<float>> entra (static_cast<std::size_t> (n)), esce (static_cast<std::size_t> (n));
        juce::Random caso (4711 + ordine);
        for (int i = 0; i < n; ++i)
        {
            const float a = caso.nextFloat() * 2.0f - 1.0f, b = caso.nextFloat() * 2.0f - 1.0f;
            entra[static_cast<std::size_t> (i)] = { a, b };
            nostra.reale()[i] = a;
            nostra.immaginaria()[i] = b;
        }
        vera.perform (entra.data(), esce.data(), false);
        nostra.esegui();
        double errore = 0.0, energia = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto e = esce[static_cast<std::size_t> (i)];
            const double dr = static_cast<double> (e.real() - nostra.reale()[i]), di = static_cast<double> (e.imag() - nostra.immaginaria()[i]);
            errore += dr * dr + di * di;
            energia += static_cast<double> (std::norm (e));
        }
        const double db = 10.0 * std::log10 (errore / energia + 1.0e-30);
        prova (db < -110.0, "trasformata di %d punti uguale a quella di JUCE: scarto %.1f dB", n, db);
    }
}

void numeriDelloSpettro()
{
    titolo ("SPETTRO: numeri e legenda sempre leggibili, con qualsiasi segnale");
    for (const int larga : { 924, 1232, 2464 })
    {
        Scena s;
        s.allarga (larga);
        std::vector<tema::TestoScritto> scritti;
        tema::registroTesti = &scritti;
        tema::Sfondo fermo;
        fermo.prepara (s.ed->getWidth(), s.ed->getHeight(), s.ed->scala());
        s.ed->repaint();
        s.lastra().dipingi();
        tema::registroTesti = nullptr;
        juce::StringArray visti;
        std::vector<Rett> zone;
        for (const auto& t : scritti)
            if (tema::cornSpettro.contains (t.dove.getCentre()) && ! visti.contains (t.testo))
            {
                visti.add (t.testo);
                zone.push_back (t.dove);
            }
        s.ed->repaint();
        const auto ferma = s.foto();
        juce::Random caso (5);
        const float k = s.ed->scala();
        int toccati = 0, curve = 0;
        juce::String chi;
        // Sette segnali: rumore pieno, toni altissimi, toni sotto ogni numero, silenzio con filtro aperto e chiuso.
        for (int c = 0; c < 7; ++c)
        {
            s.metti (par::bypass, c < 4 ? 1.0f : 0.0f);
            s.metti (par::rumbleMix, c >= 4 ? 1.0f : 0.35f);
            s.metti (par::tension, c >= 5 ? 1.0f : 0.15f);
            s.metti (par::rumbleCutoff, c == 6 ? 400.0f : 130.0f);
            s.metti (par::rumbleCrossover, c == 6 ? 300.0f : 180.0f);
            s.metti (par::rumbleDuck, 0.0f);
            s.suona (1.2, [c, &caso] (double t)
            {
                const float r = caso.nextFloat() * 2.0f - 1.0f;
                const auto tono = [t] (double hz, double a) { return static_cast<float> (a * std::sin (2.0 * base::pi * hz * t)); };
                if (c == 0 || c == 4) return r;
                if (c == 1) return tono (100.0, 4.0) + tono (1000.0, 4.0) + tono (10000.0, 4.0);
                if (c == 2) return tono (23.0, 1.0) + tono (32.0, 1.0) + tono (19000.0, 1.0);
                if (c == 3) return r * 8.0f;
                return 4.0f * r;
            });
            s.ed->repaint();
            const auto f = s.foto();
            // Confronto con la stessa zona dello sfondo fermo, nello stesso stato A o B.
            for (std::size_t i = 0; i < zone.size(); ++i)
                if (const int n = diversi (ferma, f, zone[i], k); n > 0)
                {
                    toccati += n;
                    if (! chi.contains ("[" + visti[static_cast<int> (i)] + "]")) chi << "[" << visti[static_cast<int> (i)] << "]";
                }
            curve = std::max (curve, diversi (ferma, f, tema::grigliaSp, k));
        }
        prova (zone.size() == 10 && toccati == 0 && curve > 2000, "%3d %%: %d scritte nello spettro, %d pixel toccati dalle curve con 7 segnali (limite 0; le curve cambiano fino a %d pixel) %s",
               juce::roundToInt (larga / 12.32), static_cast<int> (zone.size()), toccati, curve, chi.toRawUTF8());
    }
}

/** Un minuto di techno finta: cassa, basso, piatti. */
float musica (double t)
{
    static juce::Random caso (77);
    const double battuta = 60.0 / 138.0, x = std::fmod (t, battuta), y = std::fmod (t + 0.5 * battuta, battuta), z = std::fmod (t, 0.25 * battuta);
    const double fase = 2.0 * base::pi * (48.0 * x + 150.0 * 0.022 * (1.0 - std::exp (-x / 0.022)));
    const double cassa = 0.62 * std::sin (fase) * std::exp (-x / 0.17) * std::min (1.0, x / 0.0006);
    const double basso = 0.10 * std::tanh (3.0 * std::sin (2.0 * base::pi * 55.0 * t)) * (x > 0.12 ? 1.0 : 0.0);
    const double r = static_cast<double> (caso.nextFloat()) * 2.0 - 1.0;
    static double pre = 0.0;
    const double alto = r - pre;
    pre = r;
    const double piatto = 0.055 * alto * std::exp (-y / 0.045) + 0.020 * alto * std::exp (-z / 0.018);
    const double stab = 0.05 * (std::sin (2.0 * base::pi * 220.0 * t) + std::sin (2.0 * base::pi * 261.6 * t) + 0.6 * std::sin (2.0 * base::pi * 659.0 * t)) * std::exp (-std::fmod (t + 0.27, 1.5 * battuta) / 0.09);
    return static_cast<float> (cassa + basso + piatto + stab);
}

double memoriaMB()
{
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX m {};
    m.cb = sizeof (m);
    if (K32GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&m), sizeof (m)))
        return static_cast<double> (m.PrivateUsage) / 1048576.0;
   #elif JUCE_MAC
    task_vm_info_data_t m {};
    mach_msg_type_number_t quante = TASK_VM_INFO_COUNT;
    if (task_info (mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t> (&m), &quante) == KERN_SUCCESS)
        return static_cast<double> (m.phys_footprint) / 1048576.0;
   #endif
    return 0.0;
}

struct Misura { double cpu = 0.0, mpx = 0.0, massimoMs = 0.0; int fps = 0; };
Misura usoGrafica (Scena& s, double secondi, bool conAudio, bool automazione = false)
{
    using Ora = std::chrono::steady_clock;
    Misura m;
    long pixel = 0;
    double tot = 0.0;
    juce::AudioBuffer<float> b (2, 800);
    juce::MidiBuffer midi;
    const int quadri = static_cast<int> (secondi * 60.0);
    for (int q = 0; q < quadri; ++q)
    {
        if (conAudio)
        {
            for (int i = 0; i < 800; ++i, ++s.n0) { const float v = musica (static_cast<double> (s.n0) / s.fs); b.setSample (0, i, v); b.setSample (1, i, v); }
            s.p.processBlock (b, midi);
        }
        const auto a = Ora::now();
        if (automazione)
            s.metti (par::tension, 0.5f + 0.5f * static_cast<float> (std::sin (q * 0.05)));
        s.quadro();
        pixel += s.lastra().dipingi();
        const double ms = std::chrono::duration<double, std::milli> (Ora::now() - a).count();
        tot += ms;
        m.massimoMs = std::max (m.massimoMs, ms);
    }
    m.cpu = 100.0 * tot / (1000.0 * secondi);
    m.mpx = static_cast<double> (pixel) / 1.0e6 / secondi;
    m.fps = s.ed->getQuadriAlSecondo();
    return m;
}

/** Quanto costa ogni parte: si misura nascondendo le altre. */
void dettaglio()
{
    for (const bool automazione : { false, true })
    for (int k = 0; k < 7; ++k)
    {
        Scena s;
        for (const auto& [i, v] : { std::pair<std::size_t, float> { par::hypnosis, 0.68f }, { par::hypnosisRate, 1.42f }, { par::rumbleMix, 0.65f }, { par::rumbleDuck, 0.82f }, { par::tension, 0.724f } }) s.metti (i, v);
        s.quadro();
        juce::Component* parti[] { nullptr, s.vista<VistaAttrattore>(), s.vista<VistaSpettro>(), s.vista<Livelli>(), s.vista<Correlazione>(), s.controllo ("rumbleDuck"), s.controllo ("tension") };
        if (k > 0) parti[k]->setVisible (false);
        usoGrafica (s, 2.0, true, automazione);
        double m = 100.0;
        for (int i = 0; i < 5; ++i) m = std::min (m, usoGrafica (s, 2.0, true, automazione).cpu);
        std::printf ("         %s senza %-12s %.2f %%\n", automazione ? "automazione" : "musica     ", k == 0 ? "niente" : k == 1 ? "attrattore" : k == 2 ? "spettro" : k == 3 ? "livelli" : k == 4 ? "correlazione" : k == 5 ? "ducking" : "tension", m);
    }
}

/** La regola dei quadri al secondo con costi simulati: stesso esito su qualsiasi computer (E031). */
void ritmo()
{
    namespace tempi = limiti::tempi;
    titolo ("RITMO: costi simulati, indipendenti dalla velocita' del computer");
    static constexpr double alSecondo = 1000.0 / 60.0;
    const auto carico = [] (double quota) { return quota * alSecondo; };       // ms per quadro che a 60 quadri fanno quella quota
    // Quanti quadri servono per arrivare al ritmo voluto; -1 = mai, entro 3000.
    const auto attesa = [] (Ritmo& r, double ms, int meta)
    {
        for (int i = 1; i <= 3000; ++i)
        {
            r.aggiungi (ms);
            if (r.getQuadri() == meta) return i;
        }
        return -1;
    };
    const auto minimo = [] (Ritmo& r, double ms, int volte)
    {
        int m = r.getQuadri();
        for (int i = 0; i < volte; ++i) { r.aggiungi (ms); m = std::min (m, r.getQuadri()); }
        return m;
    };
    for (const double lenta : { 200.0, 500.0, 1500.0 })
    {
        Ritmo apre, dopo, doppia;
        apre.aggiungi (lenta);                         // il costo dell'apertura arriva col primo quadro
        const int a = minimo (apre, carico (0.24), 600);
        const int prima = minimo (dopo, carico (0.24), 600);
        dopo.aggiungi (lenta);                         // un intoppo isolato mentre si lavora
        const int b = std::min (prima, minimo (dopo, carico (0.24), 600));
        doppia.aggiungi (lenta);                       // apertura e subito un ridimensionamento
        doppia.aggiungi (lenta);
        const int c = minimo (doppia, carico (0.24), 600);
        prova (a == 60 && b == 60 && c == 60, "costo isolato di %.0f ms e carico 24 %%: quadri minimi %d all'apertura, %d a finestra aperta, %d con due costi di fila (sempre 60)", lenta, a, b, c);
    }
    {
        Ritmo r;
        const int giu = attesa (r, carico (0.35), 30), resta = minimo (r, carico (0.35), 1200), su = attesa (r, carico (0.10), 60);
        prova (giu == tempi::a30 && resta == 30 && su == tempi::a60, "carico continuo 35 %%: a 30 quadri dopo %d quadri (atteso %d) e ci resta; tornato al 10 %% risale a 60 dopo %d (atteso %d)", giu, tempi::a30, su, tempi::a60);
    }
    {
        Ritmo r;
        const int a = attesa (r, carico (0.70), 30), b = attesa (r, carico (0.70), 20), c = attesa (r, carico (0.10), 30), d = attesa (r, carico (0.10), 60);
        prova (a == tempi::forte30 && b == tempi::forte20 && c == tempi::ritorno30 && d == tempi::ritorno60,
               "carico continuo 70 %%: 60 -> 30 dopo %d quadri (%d), -> 20 dopo altri %d (%d); al 10 %%: -> 30 dopo %d (%d), -> 60 dopo altri %d (%d)",
               a, tempi::forte30, b, tempi::forte20, c, tempi::ritorno30, d, tempi::ritorno60);
    }
    {
        Ritmo r;                                       // oltre tutto un processore: al massimo un decimo di secondo piu' tardi di prima (46)
        const int giu = attesa (r, carico (3.0), 30);
        prova (giu > 0 && giu <= 52, "carico continuo 300 %%: scende a 30 dopo %d quadri (entro 52)", giu);
    }
    {
        Ritmo r;                                       // costi diseguali, come con lo spettro calcolato un quadro si' e uno no
        int giu = -1;
        for (int i = 1; i <= 600 && giu < 0; ++i) { r.aggiungi (carico (i % 2 == 0 ? 0.55 : 0.20)); if (r.getQuadri() == 30) giu = i; }
        prova (giu > 0 && giu <= 120, "carico vero ma diseguale (20 e 55 %% alternati, media 37,5): scende a 30 dopo %d quadri (entro 120)", giu);
    }
}

/** Ridimensionamento continuo: le ricostruzioni dello sfondo non sono carico di animazione (E031). Si contano i quadri, non il tempo. */
void ritmoRidimensionando()
{
    Scena s;
    std::vector<double> costi;
    s.suona (0.3, [] (double t) { return musica (t); });
    s.ed->registroCosti = &costi;
    const int volte = 90;
    for (int k = 0; k < volte; ++k)
    {
        s.allarga (1232 + 4 * (1 + k % 20));           // ogni volta una grandezza nuova: quadro e disegno completo
        s.quadro();
    }
    const int durante = static_cast<int> (costi.size());
    costi.clear();
    for (int k = 0; k < 30; ++k) { s.quadro(); s.lastra().dipingi(); }
    prova (durante == volte && costi.size() == 30 && s.ed->getQuadriAlSecondo() == 60, "ridimensionamento continuo: %d misure su %d quadri (le %d ricostruzioni escluse), poi %d su 30", durante, 2 * volte, volte, static_cast<int> (costi.size()));
    s.ed->registroCosti = nullptr;
}

/** Diagnosi: costi veri di apertura e ingrandimento, moltiplicati per simulare un computer piu' lento, dentro la regola. */
void diagnosiRitmo()
{
    for (const int larga : { 1232, 2464 })
    {
        Scena s;
        std::vector<double> costi;
        s.ed->registroCosti = &costi;
        s.allarga (larga);
        s.metti (par::hypnosis, 1.0f);
        usoGrafica (s, 6.0, true, true);
        s.ed->registroCosti = nullptr;
        double somma = 0.0;
        for (std::size_t i = 60; i < costi.size(); ++i) somma += costi[i];
        const double media = somma / static_cast<double> (costi.size() - 60);
        std::printf ("%d: primi costi %.1f %.1f %.1f %.1f %.1f ms; a regime %.2f ms per quadro (%.1f %%)\n", larga, costi[0], costi[1], costi[2], costi[3], costi[4], media, media * 6.0);
        if (larga == 1232) std::printf ("dopo un riquadro aperto (36 %% per 10 s) e carico di nuovo al 24 %%: ");
        if (larga == 1232)
        {
            Ritmo r;
            for (int i = 0; i < 600; ++i) r.aggiungi (6.0);
            const int durante = r.getQuadri();
            for (int i = 0; i < 3600; ++i) r.aggiungi (4.0);
            std::printf ("%d quadri, poi %d\n", durante, r.getQuadri());
        }
        for (const double quota : { 0.10, 0.15, 0.20, 0.24, 0.27, 0.35 })
        {
            const double k = quota * 1000.0 / 60.0 / media;
            Ritmo r, senza;
            int m = 60, n = 60;
            for (std::size_t i = 0; i < costi.size(); ++i)
            {
                r.aggiungi (k * costi[i]);
                m = std::min (m, r.getQuadri());
                if (i >= 2) { senza.aggiungi (k * costi[i]); n = std::min (n, senza.getQuadri()); }
            }
            std::printf ("   computer %.1f volte piu' lento, carico %.0f %%: quadri minimi %d, alla fine %d; senza i primi due costi: %d\n", k, quota * 100.0, m, r.getQuadri(), n);
        }
    }
    // Menu e riquadri aperti: costo a regime dei quadri che ci stanno sotto.
    for (const int larga : { 1232, 2464 })
        for (const int caso : { 0, 1, 2 })
        {
            Scena s;
            s.allarga (larga);
            auto* b = s.vista<BarraPreset>();
            if (caso == 1) b->apriMenu();
            if (caso == 2) b->esegui (BarraPreset::salvaCome);
            usoGrafica (s, 1.0, true, true);
            const auto m = usoGrafica (s, 3.0, true, true);
            std::printf ("%d %s: %.2f %% di un core, %d quadri\n", larga, caso == 0 ? "finestra libera" : caso == 1 ? "menu aperto" : "riquadro aperto", m.cpu, m.fps);
            juce::PopupMenu::dismissAllActiveMenus();
            gira (20);
        }
}

void prestazioni()
{
    titolo ("LEGGEREZZA (tutto disegnato dal processore, 60 quadri al secondo)");
    double base100 = 0.0;
    for (const auto& [larga, dpi] : { std::pair<int, double> { 1232, 1.0 }, { 2464, 1.0 }, { 1232, 1.5 } })
    {
        Scena s (dpi);
        s.allarga (larga);
        for (const auto& [i, v] : { std::pair<std::size_t, float> { par::hypnosis, 0.68f }, { par::hypnosisRate, 1.42f }, { par::rumbleMix, 0.65f }, { par::rumbleDuck, 0.82f }, { par::tension, 0.724f } }) s.metti (i, v);
        usoGrafica (s, 1.0, true);
        std::vector<Misura> giri;
        for (int k = 0; k < 5; ++k) giri.push_back (usoGrafica (s, 3.0, true));
        std::sort (giri.begin(), giri.end(), [] (const Misura& a, const Misura& b) { return a.cpu < b.cpu; });
        const auto m = giri[2];
        std::vector<Misura> giriAuto;
        for (int k = 0; k < 5; ++k) giriAuto.push_back (usoGrafica (s, 3.0, true, true));
        std::sort (giriAuto.begin(), giriAuto.end(), [] (const Misura& a, const Misura& b) { return a.cpu < b.cpu; });
        const auto au = giriAuto[2];
        const double quota = larga == 1232 && dpi < 1.1 ? limiti::cpu100 : limiti::cpu100 * 4.0;
        if (larga == 1232 && dpi < 1.1) base100 = m.cpu;
        prova (m.cpu < quota && au.cpu < quota && m.fps == 60 && au.fps == 60, "%d %% (Windows al %d %%): %.2f %% di un core con musica, %.2f %% con Tension automatizzata (limite %.0f); quadro peggiore %.1f ms; %.1f milioni di pixel al secondo",
               juce::roundToInt (larga / 12.32), juce::roundToInt (dpi * 100), m.cpu, au.cpu, quota, m.massimoMs, m.mpx);
        usoGrafica (s, 6.0, false);                    // lascia scendere tutto
        const auto ferma = usoGrafica (s, 3.0, false);
        s.lastra().ridotta = true;
        const auto nascosta = usoGrafica (s, 2.0, true);
        prova (ferma.cpu < limiti::cpuFerma && ferma.mpx <= 0.0 && nascosta.cpu < 0.05 && nascosta.mpx <= 0.0, "          ferma: %.3f %%, zero pixel; finestra ridotta: %.4f %%", ferma.cpu, nascosta.cpu);
    }
    {
        // Una finestra lenta deve accorgersene: qui il ritmo si abbassa simulando un disegno enorme (dpi 9).
        // Con dpi 6 il disegno alleggerito (E027) stava a cavallo della soglia del 30 %: non era piu' una finestra lenta (E029).
        Scena s (9.0);
        s.metti (par::hypnosis, 1.0f);
        const auto m = usoGrafica (s, 4.0, true);
        prova (m.cpu > 30.0 && m.fps < 60, "computer in difficolta': con un carico del %.0f %% i quadri al secondo diventano %d", m.cpu, m.fps);
    }
    for (const int larga : { 1232, 2464 })
    {
        // La prova contraria: con un carico normale, anche con la Tension automatizzata, i quadri restano sempre 60.
        Scena s (1.0);
        s.allarga (larga);
        s.metti (par::hypnosis, 1.0f);
        int minimo = 60;
        double carico = 0.0;
        for (int k = 0; k < 12; ++k)
        {
            const auto m = usoGrafica (s, 0.5, true, true);
            minimo = std::min (minimo, m.fps);
            carico = std::max (carico, m.cpu);
        }
        prova (minimo == 60 && carico < 30.0, "carico normale al %d %% (al massimo %.1f %%): in 6 secondi i quadri non scendono mai sotto %d", juce::roundToInt (larga / 12.32), carico, minimo);
    }
    {
        const double prima = memoriaMB();
        double dopo10 = 0.0;
        juce::Array<double> apertura;
        {
            Scena s;
            const double con = memoriaMB();
            s.chiudi();
            for (int k = 0; k < 60; ++k)
            {
                const auto a = juce::Time::getMillisecondCounterHiRes();
                s.apri();
                apertura.add (juce::Time::getMillisecondCounterHiRes() - a);
                usoGrafica (s, 0.2, true);
                s.chiudi();
                gira (3);
                if (k == 9) dopo10 = memoriaMB();
            }
            const double fine = memoriaMB(), perKB = (fine - dopo10) * 1024.0 / 50.0;
            apertura.sort();
            prova (perKB < limiti::perditaKB, "50 aperture e chiusure (dopo 10 di avvio): %.1f KB in piu' ciascuna (limite %.0f); finestra aperta %.1f MB; apertura completa %.0f ms (mediana)", perKB, limiti::perditaKB, con - prima, apertura[30]);
        }
    }
    juce::ignoreUnused (base100);
}

//==================================================================================
void salva (const juce::Image& i, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream o (f);
    juce::PNGImageFormat().writeImageToStream (i, o);
}
/** Dodici quadri durante l'automazione di Tension, sempre gli stessi: per confrontare due versioni del disegno. */
void sequenza (const juce::File& dove)
{
    dove.createDirectory();
    for (const auto& [larga, dpi] : { std::pair<int, double> { 1232, 1.0 }, { 1232, 1.5 }, { 2464, 1.0 } })
    {
        Scena s (dpi);
        s.allarga (larga);
        for (const auto& [i, v] : { std::pair<std::size_t, float> { par::hypnosis, 0.68f }, { par::hypnosisRate, 1.42f }, { par::rumbleMix, 0.65f }, { par::rumbleDuck, 0.82f } }) s.metti (i, v);
        for (int k = 0; k < 4; ++k)
        {
            usoGrafica (s, 0.65, true, true);
            salva (s.foto(), dove.getChildFile ("q_" + juce::String (larga) + "_" + juce::String (juce::roundToInt (dpi * 100.0)) + "_" + juce::String (k) + ".png"));
        }
    }
}

void foto (const juce::File& dove)
{
    dove.createDirectory();
    for (const auto& [larga, nome] : { std::pair<int, const char*> { 1232, "hypnosis_core_100.png" }, { 2464, "hypnosis_core_200.png" }, { 776, "schermo_800x600.png" } })
    {
        Scena s (1.0, 0, 48000.0, true);
        s.allarga (larga);
        for (int i = 0; i < s.p.presets.getNumFactoryPresets(); ++i)
            if (s.p.presets.getPreset (i).nome == "DEEP BUNKER RUMBLE") s.p.presets.loadPreset (i);
        s.suona (14.05, [] (double t) { return musica (t); });
        salva (s.foto(), dove.getChildFile (nome));
        if (larga != 1232) continue;
        dynamic_cast<Continuo*> (s.controllo ("rumbleCutoff"))->grabKeyboardFocus();
        s.metti (par::cavityOn, 1.0f); s.metti (par::oversample4x, 1.0f); s.metti (par::midiTrigger, 1.0f); s.metti (par::chaosMode, 1.0f); s.metti (par::scSource, 2.0f);
        s.suona (3.0, [] (double t) { return musica (t); });
        salva (s.foto(), dove.getChildFile ("stato_acceso.png"));
        s.metti (par::bypass, 1.0f); s.metti (par::hypnosisSync, 0.0f); s.metti (par::subPhaseLock, 0.0f);
        s.suona (2.0, [] (double t) { return musica (t); });
        salva (s.foto(), dove.getChildFile ("stato_B.png"));
        s.metti (par::bypass, 0.0f);
        auto* b = s.vista<BarraPreset>();
        b->esegui (BarraPreset::salvaCome);
        s.quadro();
        salva (s.foto(), dove.getChildFile ("riquadro.png"));
        b->getRiquadro()->chiudi (false);
        gira();
        {
            Riquadro q (*s.ed, s.ed->getLookAndFeel(), { "Replace preset?", "\"DEEP BUNKER RUMBLE 2\" already exists. Replace it with the current settings?", {}, "Replace", "Cancel", false, false }, [] (bool, const juce::String&) {});
            s.ed->addAndMakeVisible (q);
            q.posiziona();
            salva (s.foto(), dove.getChildFile ("conferma.png"));
        }
        s.clic ({ 911.3f, 404.6f });
        salva (s.foto(), dove.getChildFile ("campo.png"));
        s.tasto (juce::KeyPress::escapeKey);
        gira();
        b->apriMenu();
        for (const int t : { juce::KeyPress::downKey, juce::KeyPress::downKey, juce::KeyPress::rightKey, juce::KeyPress::downKey }) s.tasto (t);
        salva (s.foto(), dove.getChildFile ("menu.png"));
        juce::PopupMenu::dismissAllActiveMenus();
        gira (30);
    }
}
} // namespace

//==================================================================================
int main (int quanti, char** argomenti)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    const juce::ScopedJuceInitialiser_GUI juceAcceso;
    std::printf ("HYPNOSIS CORE - prove della grafica - %s\n", juce::SystemStats::getJUCEVersion().toRawUTF8());
    if (quanti > 2 && std::strcmp (argomenti[1], "--foto") == 0)
    {
        foto (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argomenti[2])));
        return 0;
    }
    if (quanti > 2 && std::strcmp (argomenti[1], "--sequenza") == 0)
    {
        sequenza (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argomenti[2])));
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--ritmo") == 0)
    {
        ritmo();
        ritmoRidimensionando();
        diagnosiRitmo();
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--costi") == 0)
    {
        dettaglio();
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--tastiera") == 0)
    {
        tastieraDeiMenu();
        tastieraInOspite();
        return 0;
    }
    if (quanti > 1 && std::strcmp (argomenti[1], "--controlli") == 0)
    {
        controlliEParametri();
        return 0;
    }
    std::optional<SchermiFinti> piccolo;               // "--schermo-piccolo": tutta la suite come su una macchina con schermo 1024 x 768 (E032)
    if (quanti > 1 && std::strcmp (argomenti[1], "--schermo-piccolo") == 0)
        piccolo.emplace (std::initializer_list<SchermiFinti::Uno> { { 1024, 665, 1.0 } });
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        std::printf ("Schermo %s: area utile %.0f x %.0f, scala %.2f\n", piccolo.has_value() ? "simulato" : "della macchina", static_cast<double> (d->userBounds.getWidth()), static_cast<double> (d->userBounds.getHeight()), d->scale);
    controlliEParametri();
    testi();
    testiSopra();
    spettroELivelli();
    trasformata();
    numeriDelloSpettro();
    attrattore();
    preset();
    stato();
    schermiPiccoli();
    tastieraDeiMenu();
    tastieraInOspite();
    ritmo();
    ritmoRidimensionando();
    prestazioni();
    std::printf ("\nESITO: %s (%d su %d)\n", fallite == 0 ? "TUTTE SUPERATE" : "CI SONO PROVE FALLITE", superate, superate + fallite);
    return fallite == 0 ? 0 : 1;
}
