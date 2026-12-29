//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Tema.cpp
//==============================================================================
#include "Tema.h"

#include <BinaryData.h>

#include <cmath>

namespace hypnosis
{
namespace tema
{
#if HYPNOSIS_PROVE_GRAFICA
std::vector<TestoScritto>* registroTesti = nullptr;
bool nascondiTesti = false;
#endif

const Forma grande  { 106.0f, 93.5f, 89.3f, 83.2f,  135.5f, 9.8f, 15.0f,  50.5f, 80.0f, 4.6f,  94.5f, 106.0f, 5.0f,  146.0f, 154.0f, 161.0f };
const Forma media   { 45.6f,  40.0f, 38.4f, 34.6f,  49.9f,  3.9f, 5.0f,   15.0f, 30.5f, 3.4f,  37.2f, 44.8f,  3.2f,  54.0f,  59.5f,  62.3f };
const Forma piccola { 28.9f,  25.4f, 24.1f, 21.6f,  32.0f,  2.6f, 3.2f,   7.6f,  17.8f, 2.7f,  23.4f, 28.4f,  2.6f,  35.0f,  39.5f,  41.5f };

namespace
{
constexpr float pi = juce::MathConstants<float>::pi;
float stringi (float v) noexcept                          { return juce::jlimit (0.0f, 1.0f, v); }
/** 0 prima di a, 1 dopo b, morbido in mezzo. */
float sfuma (float a, float b, float x) noexcept          { const float t = stringi ((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
float mescola (float a, float b, float t) noexcept        { return a + (b - a) * t; }

struct Rgb { float r, g, b; };
Rgb mescola (Rgb a, Rgb b, float t) noexcept              { return { mescola (a.r, b.r, t), mescola (a.g, b.g, t), mescola (a.b, b.b, t) }; }
/** Grigio freddo del disegno approvato: il verde da' la luminosita', rosso e blu lo seguono. */
Rgb grigio (float g) noexcept                             { return { g - 2.0f, g, g + 5.0f }; }

/** Rumore ripetibile fra -1 e 1. */
float grana (int x, int y) noexcept
{
    auto h = static_cast<std::uint32_t> (x) * 374761393u + static_cast<std::uint32_t> (y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float> ((h ^ (h >> 16)) & 0xffffu) / 32767.5f - 1.0f;
}

/** Luce del pannello, dal disegno approvato (canale verde). */
float lucePannello (float x, float y) noexcept
{
    static constexpr std::array<float, 9> xs { 28, 205, 398, 416, 615, 814, 846, 1020, 1206 };
    static constexpr std::array<float, 8> ys { 78, 138, 218, 328, 408, 478, 548, 618 };
    static constexpr float t[8][9] = {
        { 32, 35, 43, 47, 50, 46, 44, 37, 32 }, { 31, 34, 42, 46, 48, 44, 43, 36, 30 },
        { 29, 32, 38, 43, 45, 40, 39, 33, 29 }, { 27, 29, 34, 36, 37, 34, 34, 30, 26 },
        { 25, 27, 30, 32, 33, 31, 30, 27, 25 }, { 24, 25, 28, 29, 30, 28, 29, 26, 24 },
        { 23, 24, 26, 27, 27, 27, 26, 24, 23 }, { 22, 23, 25, 26, 25, 24, 25, 23, 22 } };
    std::size_t i = 0, j = 0;
    while (i + 2 < xs.size() && x > xs[i + 1]) ++i;
    while (j + 2 < ys.size() && y > ys[j + 1]) ++j;
    const float u = stringi ((x - xs[i]) / (xs[i + 1] - xs[i])), v = stringi ((y - ys[j]) / (ys[j + 1] - ys[j]));
    return mescola (mescola (t[j][i], t[j][i + 1], u), mescola (t[j + 1][i], t[j + 1][i + 1], u), v);
}
float luceBarra (float x) noexcept
{
    static constexpr std::array<float, 11> xs { 12, 23, 198, 368, 508, 648, 828, 948, 1048, 1118, 1220 };
    static constexpr std::array<float, 11> t  { 31, 32, 38, 45, 49, 51, 46, 39, 36, 34, 33 };
    std::size_t i = 0;
    while (i + 2 < xs.size() && x > xs[i + 1]) ++i;
    return mescola (t[i], t[i + 1], stringi ((x - xs[i]) / (xs[i + 1] - xs[i])));
}

constexpr float xSinistra = 12.0f, xDestra = 1219.0f, yBarra = 67.0f, xSep1 = 402.0f, xSep2 = 829.5f, yFine = 632.0f;

/** Metallo di fondo: telaio ai lati, barra, tre pannelli con spigoli illuminati. */
Rgb metallo (float x, float y, float pixel, int px, int py) noexcept
{
    const bool telaio = x < xSinistra || x > xDestra;
    float g;
    if (telaio)
        g = mescola (50.0f, 31.0f, sfuma (250.0f, 634.0f, y));
    else if (y < yBarra)
        g = luceBarra (x) + 1.5f * (0.5f - y / yBarra);
    else
        g = lucePannello (x, y);
    g += 1.15f * grana (px, py) + 0.55f * grana (px / 3 + 911, py);

    // Fessure scure con un filo di luce ai due lati.
    const auto fessura = [&g, pixel] (float d, float prima, float dopo)
    {
        const float mezzo = std::max (1.15f, 0.8f * pixel), filo = std::max (1.0f, pixel);
        if (std::abs (d) < mezzo)                 g = mescola (g, 12.0f, 0.92f);
        else if (d < 0.0f && d > -mezzo - filo)   g += prima;
        else if (d > 0.0f && d < mezzo + filo)    g += dopo;
    };
    fessura (x - xSinistra, 6.0f, 15.0f);
    fessura (x - xDestra, 14.0f, 8.0f);
    if (! telaio)
    {
        fessura (y - yBarra, 5.0f, 17.0f);
        if (y > yBarra + 1.0f)
        {
            fessura (x - xSep1, 14.0f, 18.0f);
            fessura (x - xSep2, 14.0f, 18.0f);
        }
    }
    if (y < std::max (1.0f, pixel))                              g += 16.0f;
    if (y > yFine && y < yFine + std::max (1.0f, pixel))         g = 48.0f;
    else if (y >= yFine + std::max (1.0f, pixel))                g = 14.0f;
    if (x < std::max (1.0f, pixel) || x > larghezza - std::max (1.0f, pixel)) g += 15.0f;
    return grigio (g);
}

/** Riflessi del cappello spazzolato, un valore ogni 10 gradi: dalla manopola TENSION del disegno approvato. */
float riflesso (float gradiGiro) noexcept
{
    static constexpr std::array<float, 36> t { 71, 57, 49, 43, 39, 40, 42, 48, 52, 57, 55, 50, 48, 55, 70, 84, 78, 70,
                                               58, 48, 40, 35, 34, 37, 44, 49, 57, 57, 56, 52, 50, 64, 78, 89, 90, 82 };
    float p = gradiGiro / 10.0f;
    p -= 36.0f * std::floor (p / 36.0f);
    const auto i = static_cast<std::size_t> (p) % 36;
    const float u = p - std::floor (p), a = t[(i + 35) % 36], b = t[i], c = t[(i + 1) % 36], d = t[(i + 2) % 36];
    return b + 0.5f * u * (c - a + u * (2.0f * a - 5.0f * b + 4.0f * c - d + u * (3.0f * (b - c) + d - a)));
}

/** Corpo di una manopola in un punto: colore e quanto copre il pannello sotto. */
void corpo (const Forma& f, float dx, float dy, float pixel, int seme, Rgb& c, float& copre) noexcept
{
    const float r = std::sqrt (dx * dx + dy * dy), bordo = 0.5f * pixel;
    const float giro = std::atan2 (dx, -dy) * 180.0f / pi;
    const float su = r > 0.01f ? -dy / r : 0.0f;                     // 1 = lato in alto, verso la luce
    const float s = f.ghiera / 106.0f, dettaglio = std::sqrt (s);

    // Ombra portata, piu' lunga in basso.
    const float oy = dy - 0.085f * f.ghiera;
    const float d = std::sqrt (dx * dx + oy * oy);
    copre = 0.62f * (1.0f - sfuma (f.ghiera * 0.93f, f.ghiera * 1.17f, d));
    c = { 6.0f, 7.0f, 9.0f };
    const auto strato = [&c, &copre] (Rgb nuovo, float a) { c = mescola (c, nuovo, copre > 0.0f || a > 0.0f ? a / (a + copre * (1.0f - a) + 1.0e-6f) : 0.0f); copre = a + copre * (1.0f - a); };

    // Ghiera: filo scuro, spigolo chiaro, anello lucido.
    strato (grigio (13.0f), 0.9f * (1.0f - sfuma (f.ghiera + 0.6f * dettaglio, f.ghiera + 1.9f * dettaglio + bordo, r)));
    if (r < f.ghiera + pixel)
    {
        const float a = 1.0f - sfuma (f.ghiera - bordo, f.ghiera + bordo, r);
        const float spigolo = 1.0f - sfuma (0.0f, 1.7f * dettaglio, f.ghiera - r);
        float g = 52.0f + 34.0f * su - 9.0f * (1.0f - std::abs (su)) * (dx > 0.0f ? 1.0f : 0.0f);
        g += spigolo * (26.0f + 26.0f * su);
        g += 1.6f * std::sin (r * 5.1f);
        strato (grigio (g), a);
        // Spigolo interno chiaro e solco nero.
        const float interno = 1.0f - sfuma (0.0f, 1.5f * dettaglio, std::abs (r - f.solco));
        strato (grigio (60.0f + 38.0f * su), 0.75f * interno);
        strato (grigio (mescola (15.0f, 30.0f, stringi (su))), 1.0f - sfuma (f.solco - 1.6f * dettaglio - bordo, f.solco - 0.6f * dettaglio + bordo, r));
    }
    // Zigrinatura: dentini illuminati dall'alto.
    if (r < f.solco)
    {
        const float denti = std::round (2.0f * pi * f.zigrinatura / std::max (2.35f, 3.2f * dettaglio));
        const float onda = std::cos (giro * pi / 180.0f * denti);
        const float raggio = f.zigrinatura + 0.55f * dettaglio * onda;
        const float g = 62.0f + 58.0f * su + 8.0f * onda * (0.45f + 0.55f * std::abs (su)) - 10.0f * (dx > 0.0f && su < 0.3f ? 1.0f : 0.0f);
        strato (grigio (std::max (20.0f, g)), 1.0f - sfuma (raggio - bordo - 0.25f, raggio + bordo + 0.25f, r));
        // Cappello: filo chiaro sul bordo, poi alluminio spazzolato con riflessi a ventaglio.
        const float ac = 1.0f - sfuma (f.cappello - bordo, f.cappello + bordo, r);
        if (ac > 0.0f)
        {
            const float righe = grana (static_cast<int> (r * 2.6f / dettaglio) + seme, 77) * 2.3f
                              + grana (static_cast<int> (r * 1.1f / dettaglio) + seme, static_cast<int> ((giro + 180.0f) * 0.22f)) * 1.3f;
            float h = riflesso (giro) + (1.0f - s) * 9.0f;
            h = mescola (58.0f, h, sfuma (0.0f, 0.12f * f.cappello, r)) + righe * sfuma (0.0f, 0.2f * f.cappello, r);
            const float filo = 1.0f - sfuma (0.2f * dettaglio, 1.9f * dettaglio, f.cappello - r);
            h += filo * (34.0f + 44.0f * su);
            strato (grigio (h), ac);
        }
    }
}

struct Manopolina { Punto centro; const Forma* forma; };
const std::array<Manopolina, 9> corpi {{
    { { 122.0f, 241.5f }, &media }, { { 292.0f, 241.5f }, &media }, { { 615.3f, 305.5f }, &grande }, { { 481.2f, 545.0f }, &piccola },
    { { 957.3f, 217.0f }, &piccola }, { { 1094.3f, 217.0f }, &piccola }, { { 911.3f, 355.0f }, &piccola }, { { 1024.3f, 355.0f }, &piccola }, { { 1137.6f, 355.0f }, &piccola } }};

juce::Colour versoRosso (float g)
{
    // Bianco fino in alto, rosa, poi rosso pieno: come l'arco TENSION del disegno approvato.
    if (g < 2.0f)  return luce;
    if (g < 30.0f) return luce.interpolatedWith (juce::Colour (0xffffcfca), (g - 2.0f) / 28.0f);
    return juce::Colour (0xffffcfca).interpolatedWith (rosso, stringi ((g - 30.0f) / 32.0f));
}

void tacca (juce::Graphics& g, Punto c, float gr, float da, float a, float spessore, juce::Colour col)
{
    const float an = gr * pi / 180.0f, sx = std::sin (an), cy = -std::cos (an);
    g.setColour (col);
    g.drawLine (c.x + da * sx, c.y + da * cy, c.x + a * sx, c.y + a * cy, spessore);
}

void corona (juce::Graphics& g, Punto c, const Forma& f, int passi, int maggioreOgni, float opacita, bool codaRossa, bool soloAssi = false)
{
    for (int i = 0; i <= passi; ++i)
    {
        const float gr = -corsa + 2.0f * corsa * static_cast<float> (i) / static_cast<float> (passi);
        const bool m = soloAssi ? std::abs (std::remainder (gr, 90.0f)) < 0.5f : i % maggioreOgni == 0;
        if (std::abs (gr) > corsa - 0.5f)
            continue;                                // li' ci sono i numeri della scala
        juce::Colour col = juce::Colours::white.withAlpha ((m ? 0.42f : 0.27f) * opacita);
        if (codaRossa)
            col = col.interpolatedWith (rosso.withAlpha (0.36f), 0.8f * sfuma (55.0f, 95.0f, gr));
        tacca (g, c, gr, m ? f.taccaDa - 0.6f : f.taccaDa, m ? f.taccaMaggioreA : f.taccaA, m ? 1.25f : 0.95f, col);
    }
}
void binario (juce::Graphics& g, Punto c, const Forma& f, float da, juce::Colour col, float spessore)
{
    juce::Path p;
    p.addCentredArc (c.x, c.y, f.arco, f.arco, 0.0f, da * pi / 180.0f, corsa * pi / 180.0f, true);
    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (spessore, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
}

/** Vano incassato: bordo nero in alto, filo di luce in basso. */
void vano (juce::Graphics& g, Rett r, float raggio, juce::Colour dentro, float forza = 1.0f)
{
    g.setColour (juce::Colours::white.withAlpha (0.13f * forza));
    g.drawRoundedRectangle (r.translated (0.0f, 0.8f).expanded (0.4f), raggio + 0.4f, 1.0f);
    g.setColour (juce::Colour (0xff0b0c0f).withAlpha (0.92f));
    g.fillRoundedRectangle (r, raggio);
    g.setColour (dentro);
    g.fillRoundedRectangle (r.reduced (1.5f).withTrimmedTop (0.6f), raggio - 1.2f);
}

void etichetta (juce::Graphics& g, const char* t, float x, float y, float punti, bool forte, juce::Colour c, float largo = 160.0f)
{
    scrivi (g, juce::String::fromUTF8 (t), Rett (largo, 20.0f).withCentre ({ x, y }), carattere (punti, forte), c);
}
void titoloPannello (juce::Graphics& g, const char* t, Rett r, float spessore, juce::Colour c)
{
    const auto p = titolo (t, r, spessore);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillPath (p, juce::AffineTransform::translation (0.0f, 1.3f));
    g.setColour (c);
    g.fillPath (p);
}

void disegnaFermi (juce::Graphics& g)
{
    //--- barra
    titoloPannello (g, "HYPNOSIS CORE", { 33.0f, 14.0f, 287.0f, 19.4f }, 0.225f, juce::Colour (0xffdcdddf));
    {
        const juce::String t ("POLYRHYTHMIC TENSION & RUMBLE ENGINE");
        scrivi (g, t, { 32.0f, 38.5f, 292.0f, 16.0f }, carattere (carattereMinimo), tenue, juce::Justification::centredLeft);
    }
    vano (g, { 338.0f, 19.0f, 174.0f, 29.0f }, 6.0f, juce::Colour (0xff171a1d));
    vano (g, { 522.0f, 19.0f, 232.0f, 29.0f }, 6.0f, juce::Colour (0xff171a1d));
    g.setGradientFill ({ juce::Colour (0xff8d9094), 1092.0f, 20.0f, juce::Colour (0xff66696e), 1092.0f, 48.0f, false });
    g.fillPath (simboloVolt ({ 1079.8f, 20.2f, 25.2f, 26.6f }));
    vano (g, { 1115.6f, 19.0f, 83.6f, 13.6f }, 3.0f, juce::Colour (0xff15171a), 0.8f);
    vano (g, { 1115.6f, 35.8f, 83.6f, 11.4f }, 3.0f, juce::Colour (0xff15171a), 0.8f);

    //--- pannello sinistro
    titoloPannello (g, "HYPNOTIC ENGINE", { 106.0f, 105.0f, 201.0f, 14.4f }, 0.192f, juce::Colour (0xffc4c6c8));
    etichetta (g, "HYPNOSIS", 122.0f, 165.0f, 17.6f, true, bianco);
    etichetta (g, "RATE", 292.0f, 165.0f, 17.6f, true, bianco);
    const auto scale = [&g] (Punto c, float dxs, float dxd, float dy, const char* s, const char* d)
    {
        etichetta (g, s, c.x + dxs, c.y + dy, carattereMinimo, false, tenue, 60.0f);
        etichetta (g, d, c.x + dxd, c.y + dy, carattereMinimo, false, tenue, 60.0f);
    };
    scale (corpi[0].centro, -46.0f, 50.0f, 47.5f, "0", "100");
    scale (corpi[1].centro, -48.0f, 53.0f, 47.5f, "0.1", "5 Hz");
    corona (g, corpi[0].centro, media, 36, 6, 1.0f, true, true);
    corona (g, corpi[1].centro, media, 36, 6, 1.0f, false, true);
    binario (g, corpi[0].centro, media, 40.0f, juce::Colours::white.withAlpha (0.10f), 2.8f);
    {
        juce::Path p;
        const auto c = corpi[0].centro;
        p.addCentredArc (c.x, c.y, media.arco, media.arco, 0.0f, 78.0f * pi / 180.0f, corsa * pi / 180.0f, true);
        g.setGradientFill ({ rosso.withAlpha (0.0f), c.x + 50.0f, c.y - 8.0f, rosso.withAlpha (0.42f), c.x + 38.0f, c.y + 34.0f, false });
        g.strokePath (p, juce::PathStrokeType (2.8f));
    }

    //--- centro
    titoloPannello (g, "TENSION", { 549.0f, 103.5f, 133.0f, 19.6f }, 0.215f, juce::Colour (0xffe1e2e3));
    {
        const auto c = corpi[2].centro;
        for (int i = 0; i <= 96; ++i)
        {
            const float gr = -corsa + 2.0f * corsa * static_cast<float> (i) / 96.0f;
            const float caldo = sfuma (14.0f, 62.0f, gr);
            const bool m = i % 8 == 0, mi = i % 16 == 0;
            tacca (g, c, gr, grande.taccaDa, m ? grande.taccaMaggioreA : grande.taccaA, m ? 1.6f : 1.0f,
                   juce::Colours::white.withAlpha (m ? 0.62f : 0.30f).interpolatedWith (rosso.withAlpha (m ? 0.80f : 0.50f), caldo));
            tacca (g, c, gr, mi ? 115.3f : 116.0f, mi ? 124.2f : 122.5f, mi ? 2.1f : 0.95f,
                   juce::Colours::white.withAlpha (mi ? 0.80f : 0.24f).interpolatedWith (rosso.withAlpha (mi ? 0.95f : 0.42f), sfuma (50.0f, 88.0f, gr)));
        }
        juce::Path p;                                   // binario con le estremita' tonde
        p.addCentredArc (c.x, c.y, grande.arco, grande.arco, 0.0f, -corsa * pi / 180.0f, corsa * pi / 180.0f, true);
        g.setColour (juce::Colours::white.withAlpha (0.155f));
        g.strokePath (p, juce::PathStrokeType (grande.spessoreArco, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    etichetta (g, "OUTPUT", 481.2f, 492.0f, 16.0f, true, bianco);
    corona (g, corpi[3].centro, piccola, 36, 6, 1.0f, false, true);
    binario (g, corpi[3].centro, piccola, -corsa, juce::Colours::white.withAlpha (0.13f), 1.8f);
    scale (corpi[3].centro, -35.0f, 38.0f, 33.5f, "-24", "+12 dB");

    //--- correlazione
    vano (g, { 558.5f, 536.4f, 231.5f, 18.0f }, 9.0f, juce::Colour (0xff121317), 1.6f);
    for (int i = 0; i <= 20; ++i)
    {
        const float x = 566.9f + 10.74f * static_cast<float> (i);
        const bool m = i % 5 == 0;
        g.setColour (juce::Colours::white.withAlpha (m ? 0.40f : 0.22f));
        g.fillRect (Rett { x - 0.5f, m ? 525.0f : 527.4f, 1.0f, m ? 7.6f : 5.0f });
        g.fillRect (Rett { x - 0.5f, 558.6f, 1.0f, m ? 7.6f : 5.0f });
    }
    for (const float y : { 515.5f, 576.0f })
    {
        etichetta (g, "-1.0", 569.0f, y, carattereMinimo, false, tenue, 60.0f);
        etichetta (g, "+1.0", 778.5f, y, carattereMinimo, false, tenue, 60.0f);
    }
    etichetta (g, "0", 674.3f, 515.5f, carattereMinimo, false, tenue, 60.0f);

    //--- pannello destro
    titoloPannello (g, "RUMBLE SHAPER", { 929.0f, 105.0f, 191.0f, 14.4f }, 0.192f, juce::Colour (0xffc4c6c8));
    const char* nomi[] { "MIX", "CROSSOVER", "CUTOFF", "PHASE ALIGN", "DUCKING" };
    for (std::size_t i = 0; i < 5; ++i)
        etichetta (g, nomi[i], corpi[4 + i].centro.x, corpi[4 + i].centro.y - 53.0f, 16.0f, true, bianco);
    corona (g, corpi[4].centro, piccola, 30, 5, 1.0f, false, true);
    corona (g, corpi[5].centro, piccola, 54, 9, 1.0f, false, true);
    corona (g, corpi[6].centro, piccola, 54, 9, 1.0f, false, true);
    corona (g, corpi[7].centro, piccola, 12, 4, 1.0f, false, true);
    corona (g, corpi[8].centro, piccola, 36, 6, 1.0f, true, true);
    for (const std::size_t i : { std::size_t { 4 }, std::size_t { 5 }, std::size_t { 6 }, std::size_t { 8 } })
        binario (g, corpi[i].centro, piccola, -corsa, juce::Colours::white.withAlpha (0.13f), 1.8f);
    scale (corpi[4].centro, -32.0f, 37.0f, 33.5f, "0", "100");
    scale (corpi[5].centro, -35.0f, 42.0f, 33.5f, "120", "300 Hz");
    scale (corpi[6].centro, -34.0f, 43.0f, 33.5f, "60", "400 Hz");
    scale (corpi[7].centro, -32.0f, 35.0f, 33.5f, "0\xc2\xb0", "360\xc2\xb0");
    scale (corpi[8].centro, -32.0f, 37.0f, 33.5f, "0", "100");

    for (const float x : { 1076.6f, 1130.3f })
        etichetta (g, "/", x, 595.0f, carattereMinimo, false, juce::Colour (0xffaeb1b5), 10.0f);

    //--- vetro dell'attrattore
    vano (g, cornAttr, 7.0f, juce::Colour (0xff141519), 1.1f);
    g.setGradientFill ({ juce::Colour (0xff191b1f), 0.0f, grigliaAttr.getY(), juce::Colour (0xff131417), 0.0f, grigliaAttr.getBottom(), false });
    g.fillRect (grigliaAttr);
    for (int i = 0; i <= 12; ++i)
    {
        g.setColour (juce::Colour (0xffc8d8e0).withAlpha (i == 6 ? 0.30f : 0.135f));
        g.fillRect (Rett { grigliaAttr.getX() + grigliaAttr.getWidth() * static_cast<float> (i) / 12.0f - 0.5f, grigliaAttr.getY(), 1.0f, grigliaAttr.getHeight() });
        if (i > 6)
            continue;
        g.setColour (juce::Colour (0xffc8d8e0).withAlpha (i == 3 ? 0.30f : 0.135f));
        g.fillRect (Rett { grigliaAttr.getX(), grigliaAttr.getY() + grigliaAttr.getHeight() * static_cast<float> (i) / 6.0f - 0.5f, grigliaAttr.getWidth(), 1.0f });
    }

    //--- vetro dello spettro
    vano (g, cornSpettro, 7.0f, juce::Colour (0xff15171b), 1.1f);
    for (int decade = 10; decade <= 10000; decade *= 10)
        for (int n = 1; n < 10; ++n)
        {
            const double hz = static_cast<double> (decade * n);
            if (hz < 21.0 || hz > 19000.0)
                continue;
            g.setColour (juce::Colour (0xffc8d8e0).withAlpha (n == 1 ? 0.24f : 0.125f));
            g.fillRect (Rett { grigliaSp.getX() + spettro::xDi (hz) - 0.5f, graficoSp.getY(), 1.0f, graficoSp.getHeight() });
        }
    for (int db = 0; db >= -60; db -= 20)
    {
        const float y = grigliaSp.getY() + spettro::yDi (static_cast<double> (db));
        g.setColour (juce::Colour (0xffc8d8e0).withAlpha (db == 0 ? 0.24f : 0.15f));
        g.fillRect (Rett { graficoSp.getX(), y - 0.5f, graficoSp.getWidth(), 1.0f });
    }
    // Scale fuori dall'area delle curve (E020).
    const auto numeri = carattere (carattereMinimo, false);
    const std::pair<int, const char*> decibel[] { { 0, "0" }, { -20, "-20" }, { -40, "-40" }, { -60, "-60" } };
    for (const auto& [db, t] : decibel)
        scrivi (g, t, Rett (26.0f, 16.0f).withCentre ({ grigliaSp.getX() + 14.0f, grigliaSp.getY() + spettro::yDi (db) }), numeri, tenue.brighter (0.2f));
    const std::pair<double, const char*> frequenze[] { { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } };
    for (const auto& [hz, t] : frequenze)
        scrivi (g, t, Rett (29.0f, 16.0f).withCentre ({ grigliaSp.getX() + spettro::xDi (hz), grigliaSp.getY() + 105.2f }), numeri, tenue.brighter (0.2f));
    const auto leg = carattere (carattereMinimo, false);
    scrivi (g, "OUT",    { grigliaSp.getRight() - 160.0f, grigliaSp.getY() + 0.6f, 32.0f, 16.0f }, leg, luce, juce::Justification::centredLeft);
    scrivi (g, "RUMBLE", { grigliaSp.getRight() - 121.0f, grigliaSp.getY() + 0.6f, 58.0f, 16.0f }, leg, juce::Colour (0xffa3bccd), juce::Justification::centredLeft);
    scrivi (g, "FILTER", { grigliaSp.getRight() - 52.0f, grigliaSp.getY() + 0.6f, 48.0f, 16.0f }, leg, juce::Colour (0xffee928c), juce::Justification::centredLeft);
}
} // namespace

//--- caratteri ------------------------------------------------------------------------
Caratteri::Caratteri()
    : normale (juce::Typeface::createSystemTypefaceFor (BinaryData::RobotoCondensedRegular_ttf, BinaryData::RobotoCondensedRegular_ttfSize)),
      forte (juce::Typeface::createSystemTypefaceFor (BinaryData::RobotoCondensedBold_ttf, BinaryData::RobotoCondensedBold_ttfSize))
{
}
juce::Font carattere (float punti, bool forte)
{
    const juce::SharedResourcePointer<Caratteri> c;
    return juce::Font (juce::FontOptions (forte ? c->forte : c->normale).withPointHeight (punti));
}
float larghezzaTesto (const juce::Font& f, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

juce::String accorcia (const juce::Font& f, const juce::String& t, float spazio)
{
    if (larghezzaTesto (f, t) <= spazio)
        return t;
    int a = 0, b = t.length();
    while (a < b)
    {
        const int m = (a + b + 1) / 2;
        if (larghezzaTesto (f, t.substring (0, m).trimEnd() + "...") <= spazio) a = m;
        else b = m - 1;
    }
    return t.substring (0, a).trimEnd() + "...";
}

void scrivi (juce::Graphics& g, const juce::String& t, Rett area, const juce::Font& f, juce::Colour c, juce::Justification dove)
{
    if (t.isEmpty())
        return;
    // Impaginato una volta sola, da zero, e poi spostato: la composizione e' la parte piu' cara di una scritta.
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    const float punti = f.getHeightInPoints(), largo = ga.getBoundingBox (0, -1, true).getWidth(), maiuscola = 0.711f * punti;
    float x = area.getX();
    if (dove.testFlags (juce::Justification::horizontallyCentred)) x = area.getCentreX() - 0.5f * largo;
    else if (dove.testFlags (juce::Justification::right))          x = area.getRight() - largo;
    const float base = area.getCentreY() + 0.5f * maiuscola;
   #if HYPNOSIS_PROVE_GRAFICA
    if (registroTesti != nullptr)
    {
        // "Entra" = sta nello spazio previsto e il pezzo che lo disegna non lo ritaglia (le prove ridisegnano tutto).
        const Rett dove4 { x, base - 0.76f * punti, largo, 0.95f * punti };
        registroTesti->push_back ({ t, dove4, punti, c, largo <= area.getWidth() + 0.01f && g.getClipBounds().toFloat().expanded (0.5f).contains (dove4) });
    }
    if (nascondiTesti)
        return;
   #endif
    g.setColour (c);
    ga.moveRangeOfGlyphs (0, -1, x, base);
    ga.draw (g);
}

/** Ogni lettera e' un tracciato in un riquadro 1 x 1, ripassato con uno spessore costante. */
juce::Path titolo (const juce::String& testo, Rett area, float spessore)
{
    struct Tratto { std::vector<Punto> punti; bool chiuso = false; float raggio = 0.0f; };
    struct Lettera { float largo; std::vector<Tratto> tratti; };
    const auto disegno = [] (juce::juce_wchar c) -> Lettera
    {
        constexpr float q = 0.24f;
        switch (c)
        {
            case 'H': return { 0.78f, { { { { 0, 0 }, { 0, 1 } } }, { { { 1, 0 }, { 1, 1 } } }, { { { 0, 0.5f }, { 1, 0.5f } } } } };
            case 'Y': return { 0.86f, { { { { 0, 0 }, { 0.5f, 0.52f }, { 1, 0 } } }, { { { 0.5f, 0.52f }, { 0.5f, 1 } } } } };
            case 'P': return { 0.76f, { { { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 0.62f }, { 0, 0.62f } }, false, q } } };
            case 'N': return { 0.80f, { { { { 0, 0 }, { 0, 1 } } }, { { { 1, 0 }, { 1, 1 } } } } };       // la diagonale si aggiunge sotto
            case 'O': return { 0.80f, { { { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }, true, q } } };
            case 'S': return { 0.76f, { { { { 1, 0 }, { 0, 0 }, { 0, 0.5f }, { 1, 0.5f }, { 1, 1 }, { 0, 1 } }, false, 0.20f } } };
            case 'I': return { 0.0f,  { { { { 0, 0 }, { 0, 1 } } } } };
            case 'C': return { 0.76f, { { { { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } }, false, q } } };
            case 'R': return { 0.77f, { { { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 0.60f }, { 0, 0.60f } }, false, q }, { { { 0.52f, 0.60f }, { 1, 1 } } } } };
            case 'E': return { 0.70f, { { { { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } }, false, 0.06f }, { { { 0, 0.5f }, { 0.94f, 0.5f } } } } };
            case 'T': return { 0.78f, { { { { 0, 0 }, { 1, 0 } } }, { { { 0.5f, 0 }, { 0.5f, 1 } } } } };
            case 'G': return { 0.77f, { { { { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0.54f }, { 0.52f, 0.54f } }, false, 0.20f } } };
            case 'U': return { 0.78f, { { { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } }, false, q } } };
            case 'M': return { 0.94f, { { { { 0, 0 }, { 0, 1 } } }, { { { 1, 0 }, { 1, 1 } } } } };
            case 'B': return { 0.78f, { { { { 0, 0 }, { 0.86f, 0 }, { 0.97f, 0.12f }, { 0.97f, 0.40f }, { 0.89f, 0.5f }, { 1, 0.60f }, { 1, 0.88f }, { 0.89f, 1 }, { 0, 1 } }, true, 0.0f }, { { { 0, 0.5f }, { 0.87f, 0.5f } } } } };
            case 'L': return { 0.70f, { { { { 0, 0 }, { 0, 1 }, { 1, 1 } }, false, 0.06f } } };
            case 'A': return { 0.78f, { { { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } }, false, q }, { { { 0, 0.62f }, { 1, 0.62f } } } } };
            default:  return { 0.12f, {} };
        }
    };
    constexpr float aria = 0.15f;
    float totale = -aria;
    for (auto t = testo.getCharPointer(); ! t.isEmpty(); ++t)
        totale += disegno (*t).largo + spessore + aria;
    // Altezza fissa; la larghezza si adatta stirando le lettere, non lo spessore.
    const float h = area.getHeight(), s = spessore * h, kx = area.getWidth() / totale, hy = h - s;
    juce::Path tutto;
    float x = area.getX();
    for (auto t = testo.getCharPointer(); ! t.isEmpty(); ++t)
    {
        const auto l = disegno (*t);
        const float x0 = x + 0.5f * s, w = std::max (0.0f, (l.largo + spessore) * kx - s), y0 = area.getY() + 0.5f * s;
        for (const auto& tr : l.tratti)
        {
            juce::Path p;
            for (std::size_t i = 0; i < tr.punti.size(); ++i)
            {
                const Punto q { x0 + tr.punti[i].x * w, y0 + tr.punti[i].y * hy };
                if (i == 0) p.startNewSubPath (q);
                else        p.lineTo (q);
            }
            if (tr.chiuso) p.closeSubPath();
            if (tr.raggio > 0.0f) p = p.createPathWithRoundedCorners (tr.raggio * h);
            juce::Path contorno;
            juce::PathStrokeType (s, juce::PathStrokeType::mitered, juce::PathStrokeType::square).createStrokedPath (contorno, p, {}, 6.0f);
            tutto.addPath (contorno);
        }
        // Diagonali di N e M tagliate a filo della riga, senza punte.
        const float sx0 = x, dx = x + w + s, yA = area.getY(), yB = area.getBottom(), d = 1.32f * s;
        const auto pieno = [&tutto] (std::initializer_list<Punto> q)
        {
            juce::Path p;
            bool primo = true;
            for (const auto& v : q) { if (primo) p.startNewSubPath (v); else p.lineTo (v); primo = false; }
            p.closeSubPath();
            tutto.addPath (p);
        };
        if (*t == 'N')
            pieno ({ { sx0, yA }, { sx0 + d, yA }, { dx, yB }, { dx - d, yB } });
        if (*t == 'M')
        {
            const float c = 0.5f * (sx0 + dx), g1 = yA + 0.50f * h, g2 = yA + 0.78f * h;
            pieno ({ { sx0, yA }, { sx0 + d, yA }, { c, g1 }, { c, g2 } });
            pieno ({ { c, g2 }, { c, g1 }, { dx - d, yA }, { dx, yA } });
        }
        x += (l.largo + spessore + aria) * kx;
    }
    tutto.setUsingNonZeroWinding (true);
    return tutto;
}

juce::Path simboloVolt (Rett r)
{
    // Simbolo del disegno approvato (misure in 440 x 467).
    juce::Path p;
    const auto forma = [&p, r] (std::initializer_list<Punto> punti)
    {
        bool primo = true;
        for (const auto& q : punti)
        {
            const Punto v { r.getX() + r.getWidth() * (q.x - 105.0f) / 440.0f, r.getY() + r.getHeight() * (q.y - 118.0f) / 467.0f };
            if (primo) p.startNewSubPath (v); else p.lineTo (v);
            primo = false;
        }
        p.closeSubPath();
    };
    forma ({ { 335, 118 }, { 335, 222 }, { 207, 350 }, { 298, 410 }, { 237, 480 }, { 105, 346 } });
    forma ({ { 412, 218 }, { 545, 352 }, { 312, 585 }, { 312, 482 }, { 438, 356 }, { 361, 274 } });
    forma ({ { 330, 292 }, { 374, 345 }, { 326, 382 }, { 270, 362 } });
    return p;
}

//--- immagini allineate ai pixel ------------------------------------------------------------
void posa (juce::Graphics& g, const juce::Image& i, juce::Point<int> o, float s)
{
    g.setOpacity (1.0f);
    g.drawImageTransformed (i, juce::AffineTransform::translation (static_cast<float> (o.x), static_cast<float> (o.y)).scaled (1.0f / s));
}

void Arco::prepara (const Forma& f, Punto c, float s, bool colorato)
{
    if (std::abs (s - scala) < 1.0e-5f && immagine.isValid())
        return;
    scala = s;
    const float raggio = f.arco + f.spessoreArco + f.alone;
    origine = { static_cast<int> (std::floor ((c.x - raggio) * s)), static_cast<int> (std::floor ((c.y - raggio) * s)) };
    const int lato = static_cast<int> (std::ceil (2.0f * raggio * s)) + 2;
    immagine = juce::Image (juce::Image::ARGB, lato, lato, true, juce::SoftwareImageType());
    juce::Image::BitmapData dati (immagine, juce::Image::BitmapData::writeOnly);
    const float pixel = 1.0f / s, mezzo = 0.5f * f.spessoreArco;
    for (int y = 0; y < lato; ++y)
        for (int x = 0; x < lato; ++x)
        {
            const float dx = (static_cast<float> (origine.x + x) + 0.5f) * pixel - c.x, dy = (static_cast<float> (origine.y + y) + 0.5f) * pixel - c.y;
            const float r = std::sqrt (dx * dx + dy * dy), d = std::abs (r - f.arco);
            if (d > mezzo + f.alone)
                continue;
            const float gr = std::atan2 (dx, -dy) * 180.0f / pi;
            float a = 1.0f - sfuma (mezzo - 0.5f * pixel, mezzo + 0.5f * pixel, d);
            const float lontano = std::max (0.0f, d - mezzo) / f.alone, resto = 1.0f - lontano;
            const float caldo = colorato ? sfuma (6.0f, 44.0f, gr) : 0.0f;
            a = std::max (a, mescola (0.30f * resto, 0.80f, caldo) * resto * resto);
            auto col = colorato ? versoRosso (gr) : luce;
            if (d > mezzo && caldo > 0.0f)
                col = col.interpolatedWith (rosso, 0.7f * caldo);
            else if (d < mezzo)
                col = col.brighter (0.10f * (1.0f - d / mezzo));        // corpo leggermente bombato
            dati.setPixelColour (x, y, col.withAlpha (a));
        }
}

void Arco::disegna (juce::Graphics& g, Punto c, float raggio, float da, float a, float opacita) const
{
    if (a - da < 0.05f || ! immagine.isValid())
        return;
    const juce::Graphics::ScopedSaveState salva (g);
    juce::Path fetta;
    fetta.addPieSegment (c.x - raggio, c.y - raggio, 2.0f * raggio, 2.0f * raggio, da * pi / 180.0f, a * pi / 180.0f, 0.0f);
    g.reduceClipRegion (fetta);
    g.setOpacity (opacita);
    g.drawImageTransformed (immagine, juce::AffineTransform::translation (static_cast<float> (origine.x), static_cast<float> (origine.y)).scaled (1.0f / scala));
}

//--- sfondo -------------------------------------------------------------------------------------
bool Sfondo::prepara (int w, int h, float s)
{
    if (img.isValid() && img.getWidth() == w && img.getHeight() == h && std::abs (s - k) < 1.0e-5f)
        return false;
    k = s;
    img = juce::Image (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), false, juce::SoftwareImageType());
    const float pixel = 1.0f / s;
    {
        juce::Image::BitmapData dati (img, juce::Image::BitmapData::writeOnly);
        const auto metti = [&dati] (int x, int y, Rgb c)
        {
            const auto v = [] (float a) { return static_cast<juce::uint8> (juce::jlimit (0.0f, 255.0f, a + 0.5f)); };
            reinterpret_cast<juce::PixelRGB*> (dati.getPixelPointer (x, y))->setARGB (255, v (c.r), v (c.g), v (c.b));
        };
        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x)
                metti (x, y, metallo ((static_cast<float> (x) + 0.5f) * pixel, (static_cast<float> (y) + 0.5f) * pixel, pixel, x, y));
        for (std::size_t i = 0; i < corpi.size(); ++i)
        {
            const auto& m = corpi[i];
            const float raggio = m.forma->ghiera * 1.27f;
            const int x0 = juce::jmax (0, juce::roundToInt ((m.centro.x - raggio) * s)), x1 = juce::jmin (img.getWidth(), juce::roundToInt ((m.centro.x + raggio) * s));
            const int y0 = juce::jmax (0, juce::roundToInt ((m.centro.y - raggio) * s)), y1 = juce::jmin (img.getHeight(), juce::roundToInt ((m.centro.y + raggio) * s));
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                {
                    Rgb c {};
                    float copre = 0.0f;
                    corpo (*m.forma, (static_cast<float> (x) + 0.5f) * pixel - m.centro.x, (static_cast<float> (y) + 0.5f) * pixel - m.centro.y, pixel, static_cast<int> (i) * 31, c, copre);
                    if (copre <= 0.0f)
                        continue;
                    const auto sotto = reinterpret_cast<const juce::PixelRGB*> (dati.getPixelPointer (x, y));
                    metti (x, y, mescola ({ static_cast<float> (sotto->getRed()), static_cast<float> (sotto->getGreen()), static_cast<float> (sotto->getBlue()) }, c, copre));
                }
        }
    }
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (s));
        disegnaFermi (g);
    }
   #if JUCE_MAC
    nativa = juce::NativeImageType().convert (img);      // evita una copia intera a ogni quadro
   #endif
    return true;
}

//--- menu, suggerimenti, campi --------------------------------------------------------------------
Aspetto::Aspetto()
{
    setDefaultSansSerifTypeface (caratteri->normale);
    setColour (juce::PopupMenu::backgroundColourId, fondoMenu);
    setColour (juce::PopupMenu::textColourId, chiaro);
    setColour (juce::TextEditor::textColourId, juce::Colours::white);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0e0f12));
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff5b6670));
    setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
    setColour (juce::CaretComponent::caretColourId, rosso);
}
juce::Font Aspetto::getPopupMenuFont() { return carattere (carattereMinimo * scala); }

void Aspetto::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&)
{
    g.fillAll (fondoMenu);
    g.setColour (juce::Colour (0xff4a4d53));
    g.drawRect (0, 0, w, h, juce::jmax (1, juce::roundToInt (scala)));
}

void Aspetto::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool evidenziata, const juce::PopupMenu::Item& voce, const juce::PopupMenu::Options&)
{
    const float k = scala;
    const auto r = area.toFloat();
    if (voce.isSeparator)
    {
        g.setColour (juce::Colour (0xff3b3e44));
        g.fillRect (r.withSizeKeepingCentre (r.getWidth() - 16.0f * k, std::max (1.0f, k)));
        return;
    }
    const bool viva = evidenziata && voce.isEnabled;
    if (viva)
    {
        g.setColour (juce::Colour (0xff3a3f46));
        g.fillRoundedRectangle (r.reduced (5.0f * k, 1.0f * k), 4.0f * k);
    }
    if (voce.isTicked)
    {
        g.setColour (rosso);
        g.fillEllipse (Rett (6.0f * k, 6.0f * k).withCentre ({ r.getX() + 15.0f * k, r.getCentreY() }));
    }
    const auto colore = ! voce.isEnabled ? juce::Colour (0xff9a9da2) : viva || voce.isTicked ? juce::Colours::white : chiaro;
    auto testo = r.withTrimmedLeft (27.0f * k).withTrimmedRight (24.0f * k);
    const auto f = getPopupMenuFont();
    scrivi (g, accorcia (f, voce.text, testo.getWidth()), testo, f, colore, juce::Justification::centredLeft);
    if (voce.subMenu != nullptr)
    {
        juce::Path p;
        const Punto c { r.getRight() - 14.0f * k, r.getCentreY() };
        p.startNewSubPath (c.x - 2.5f * k, c.y - 4.5f * k);
        p.lineTo (c.x + 2.0f * k, c.y);
        p.lineTo (c.x - 2.5f * k, c.y + 4.5f * k);
        g.setColour (colore);
        g.strokePath (p, juce::PathStrokeType (1.4f * k));
    }
}

void Aspetto::drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& t, const juce::PopupMenu::Options&)
{
    scrivi (g, t, area.toFloat().withTrimmedLeft (12.0f * scala), carattere (carattereMinimo * scala, true), tenue, juce::Justification::centredLeft);
}
void Aspetto::getIdealPopupMenuItemSizeWithOptions (const juce::String& t, bool separatore, int, int& w, int& h, const juce::PopupMenu::Options&)
{
    w = separatore ? 40 : juce::roundToInt (larghezzaTesto (getPopupMenuFont(), t) + 56.0f * scala);
    h = juce::roundToInt ((separatore ? 9.0f : 27.0f) * scala);
}

juce::TextLayout Aspetto::impagina (const juce::String& t) const
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::centredLeft);
    s.append (t, carattere (carattereMinimo * scala), juce::Colour (0xffe4e6e9));
    juce::TextLayout l;
    l.createLayout (s, 360.0f * scala);
    return l;
}
juce::Rectangle<int> Aspetto::getTooltipBounds (const juce::String& t, juce::Point<int> dove, juce::Rectangle<int> dentro)
{
    const auto l = impagina (t);
    const int w = juce::roundToInt (l.getWidth() + 18.0f * scala), h = juce::roundToInt (l.getHeight() + 12.0f * scala);
    return juce::Rectangle<int> (dove.x > dentro.getCentreX() ? dove.x - w - 8 : dove.x + 14, dove.y > dentro.getCentreY() ? dove.y - h - 8 : dove.y + 18, w, h).constrainedWithin (dentro);
}
void Aspetto::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    g.fillAll (fondoMenu);
    g.setColour (juce::Colour (0xff4a4d53));
    g.drawRect (0, 0, w, h);
   #if HYPNOSIS_PROVE_GRAFICA
    if (registroTesti != nullptr)
        registroTesti->push_back ({ t, Rett (static_cast<float> (w), static_cast<float> (h)), carattereMinimo * scala, juce::Colour (0xffe4e6e9), impagina (t).getHeight() <= static_cast<float> (h) });
   #endif
    impagina (t).draw (g, juce::Rectangle<int> (w, h).toFloat().reduced (9.0f * scala, 5.0f * scala));
}
void Aspetto::drawCornerResizer (juce::Graphics& g, int w, int h, bool sopra, bool trascina)
{
    g.setColour (juce::Colours::white.withAlpha (sopra || trascina ? 0.65f : 0.22f));
    for (const float f : { 0.35f, 0.62f })
        g.drawLine (static_cast<float> (w) * f, static_cast<float> (h) - 3.0f, static_cast<float> (w) - 3.0f, static_cast<float> (h) * f, 1.0f);
}
void Aspetto::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (0.0f, 0.0f, static_cast<float> (w), static_cast<float> (h), 3.0f * scala);
}
void Aspetto::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (juce::Colour (0xff8a9096));
    g.drawRoundedRectangle (Rett (static_cast<float> (w), static_cast<float> (h)).reduced (0.5f), 3.0f * scala, 1.0f);
}
} // namespace tema
} // namespace hypnosis
