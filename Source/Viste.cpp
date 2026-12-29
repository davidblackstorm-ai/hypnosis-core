//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Viste.cpp
//==============================================================================
#include "Viste.h"

#include <cmath>
#include <cstring>

#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
 #define HYPNOSIS_SSE 1
#else
 #define HYPNOSIS_SSE 0
#endif

namespace hypnosis
{
using tema::Rett;
using tema::Punto;

namespace
{
/** Quota di avvicinamento in "secondi": uguale a qualsiasi numero di quadri al secondo. */
float verso (float secondi, float tempo) noexcept { return 1.0f - std::exp (-secondi / tempo); }

/** Copia in "uscita" il pezzo di sfondo corrispondente e restituisce la sua origine in pixel veri. */
juce::Point<int> ritaglia (const tema::Sfondo& s, Rett r, juce::Image& uscita)
{
    const auto z = (r * s.scala()).getSmallestIntegerContainer().getIntersection (s.immagine().getBounds());
    if (uscita.getWidth() != z.getWidth() || uscita.getHeight() != z.getHeight())
        uscita = juce::Image (juce::Image::RGB, juce::jmax (1, z.getWidth()), juce::jmax (1, z.getHeight()), false, juce::SoftwareImageType());
    return z.getPosition();
}
inline void accendi (juce::PixelRGB* p, int r, int g, int b, int a) noexcept     // a: 0..256
{
    const int q = 256 - a;
    p->setARGB (255, static_cast<juce::uint8> ((p->getRed() * q + r * a) >> 8),
                     static_cast<juce::uint8> ((p->getGreen() * q + g * a) >> 8),
                     static_cast<juce::uint8> ((p->getBlue() * q + b * a) >> 8));
}
} // namespace

//--- Tela -----------------------------------------------------------------------------------
void Tela::prepara (int nw, int nh, float ns)
{
    w = nw;
    h = nh;
    s = ns;
    wa = static_cast<int> (std::ceil (static_cast<float> (w) / (cella * s))) + 2;
    ha = static_cast<int> (std::ceil (static_cast<float> (h) / (cella * s))) + 2;
    fine.assign (static_cast<std::size_t> (w * h), 0.0f);
    alone.assign (static_cast<std::size_t> (wa * ha), 0.0f);
}
void Tela::pulisci()
{
    std::fill (fine.begin(), fine.end(), 0.0f);
    std::fill (alone.begin(), alone.end(), 0.0f);
}
void Tela::goccia (float x, float y, float quanta)
{
    const auto deposita = [quanta] (std::vector<float>& v, int larga, int alta, float px, float py, float sigma, float peso)
    {
        const int raggio = static_cast<int> (std::ceil (2.6f * sigma));
        const int cx = static_cast<int> (std::floor (px)), cy = static_cast<int> (std::floor (py));
        std::array<float, 24> gx {};
        const int quanti = std::min (2 * raggio + 1, static_cast<int> (gx.size()));
        const float k = -0.5f / (sigma * sigma);
        for (int i = 0; i < quanti; ++i)
        {
            const float d = static_cast<float> (cx - raggio + i) + 0.5f - px;
            gx[static_cast<std::size_t> (i)] = std::exp (k * d * d) * quanta * peso;
        }
        for (int j = 0; j < quanti; ++j)
        {
            const int yy = cy - raggio + j;
            if (yy < 0 || yy >= alta)
                continue;
            const float d = static_cast<float> (yy) + 0.5f - py, gy = std::exp (k * d * d);
            float* riga = v.data() + yy * larga;
            for (int i = 0; i < quanti; ++i)
                if (const int xx = cx - raggio + i; xx >= 0 && xx < larga)
                    riga[xx] += gy * gx[static_cast<std::size_t> (i)];
        }
    };
    const float sigma = std::max (0.55f, 0.52f * s);
    deposita (fine, w, h, x, y, sigma, 1.0f / (sigma * 2.507f));
    deposita (alone, wa, ha, x / (cella * s) + 0.5f, y / (cella * s) + 0.5f, 1.5f, 1.0f / (cella * s * 1.5f * 2.507f));
}
float Tela::tratto (Punto a, Punto b, Punto c, Punto d, float forza)
{
    const float lungo = b.getDistanceFrom (c) * s;
    const int passi = juce::jlimit (1, 4000, static_cast<int> (std::ceil (lungo / 0.6f)));
    Punto prima = b;
    float totale = 0.0f;
    for (int i = 1; i <= passi; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (passi), t2 = t * t, t3 = t2 * t;
        const Punto q = (b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * t2 + (b * 3.0f - a - c * 3.0f + d) * t3) * 0.5f;
        const float passo = q.getDistanceFrom (prima) * s;
        totale += passo;
        goccia ((q.x - tema::grigliaAttr.getX()) * s, (q.y - tema::grigliaAttr.getY()) * s, forza * passo);
        prima = q;
    }
    return totale / s;
}

//--- VistaAttrattore ---------------------------------------------------------------------------
VistaAttrattore::VistaAttrattore (Finestra& f) : Pezzo (f, tema::grigliaAttr)
{
    storia.resize (static_cast<std::size_t> (storiaMassima));
    coda.reserve (1024);
    tabella.resize (1025);
    for (std::size_t i = 0; i < tabella.size(); ++i)
    {
        const auto a = static_cast<std::uint32_t> (std::min (246, static_cast<int> (256.0f * (1.0f - std::exp (-static_cast<float> (i) / 128.0f)))));        // 0 .. 8
        const juce::PixelRGB colore = [] { juce::PixelRGB c; c.setARGB (255, 214, 226, 234); return c; }();
        std::array<juce::uint8, 4> byte {};
        std::memcpy (byte.data(), &colore, 3);                // ordine dei canali del sistema
        tabella[i] = { 256u - a, (static_cast<std::uint32_t> (byte[0]) | static_cast<std::uint32_t> (byte[2]) << 16) * a, static_cast<std::uint32_t> (byte[1]) * a };
    }
    setTitle ("Attractor");
    setTooltip ("The chaotic orbit that moves the sound right now. It freezes when Hypnosis is at zero or in B.");
}

Punto VistaAttrattore::proietta (HypnosisCoreProcessor::PuntoAttrattore p)
{
    // Vista di tre quarti della farfalla: i coefficienti danno l'inclinazione del disegno approvato.
    return { 205.0f + 112.0f * p.x + 36.0f * p.y + 9.0f * p.z, 447.0f - 113.0f * p.x + 79.0f * p.y - 7.0f * p.z };
}

void VistaAttrattore::preparaFantasma()
{
    fantasmaCaos = finestra.motore().apvts.getRawParameterValue (par::voci[par::chaosMode].id)->load() > 0.5f;
    fantasma.pulisci();
    // Le stesse equazioni e, con Chaos Mode, la stessa miscela di HypnoticEngine: 17 orbite.
    LorenzAttractor a { { -1.4760488780790866, -2.6260793157223246, 17.382690767446068 } };
    LorenzAttractor b { { -0.17818200304260387, -0.3486558391531517, 6.5804726646860905 } };
    std::array<Punto, 4> q {};
    const int passi = 1300;
    for (int i = 0; i < passi; ++i)
    {
        a.avanza (0.01);
        b.avanza (0.023);
        const auto p = a.leggi(), r = b.leggi();
        const double k = fantasmaCaos ? 0.45 : 0.0;
        q = { q[1], q[2], q[3], proietta ({ static_cast<float> (p.x + k * (r.x - p.x)), static_cast<float> (p.y + k * (r.y - p.y)), static_cast<float> (p.z + k * (r.z - p.z)) }) };
        if (i >= 3)
            fantasma.tratto (q[0], q[1], q[2], q[3], 0.17f);
    }
    sommaFantasma();
}

/** Il fantasma non si muove: velo e alone si uniscono una volta sola. */
void VistaAttrattore::sommaFantasma()
{
    const auto& f = fantasma;
    forma.resize (f.fine.size());
    const float passo = 1.0f / (Tela::cella * f.s);
    for (int y = 0; y < f.h; ++y)
        for (int x = 0; x < f.w; ++x)
        {
            const float u = (static_cast<float> (x) + 0.5f) * passo, v = (static_cast<float> (y) + 0.5f) * passo;
            const int i = juce::jlimit (0, f.wa - 2, static_cast<int> (u)), j = juce::jlimit (0, f.ha - 2, static_cast<int> (v));
            const float fx = u - static_cast<float> (i), fy = v - static_cast<float> (j);
            const float *a = f.alone.data() + j * f.wa + i, *b = a + f.wa;
            const float su = a[0] + fx * (a[1] - a[0]), giu = b[0] + fx * (b[1] - b[0]);
            const auto k = static_cast<std::size_t> (y * f.w + x);
            forma[k] = f.fine[k] + 0.15f * (su + fy * (giu - su));
        }
}

void VistaAttrattore::ricostruisci (int w, int h, float s)
{
    scia.prepara (w, h, s);
    fantasma.prepara (w, h, s);
    alone.resize (static_cast<std::size_t> (scia.wa));
    riga.resize (static_cast<std::size_t> (w));
    preparaFantasma();
    guadagno = 1.0f;
    const int n = quantiStoria, da = inizioStoria;
    quantiStoria = 0;
    for (int i = 0; i < n; ++i)
        aggiungi (storia[static_cast<std::size_t> ((da + i) % storiaMassima)]);
}

void VistaAttrattore::aggiungi (HypnosisCoreProcessor::PuntoAttrattore p)
{
    const auto dove = [this] (int i) { return static_cast<std::size_t> ((inizioStoria + i) % storiaMassima); };
    if (quantiStoria == storiaMassima)
    {
        inizioStoria = (inizioStoria + 1) % storiaMassima;
        --quantiStoria;
    }
    storia[dove (quantiStoria)] = p;
    ++quantiStoria;
    if (quantiStoria < 4 || scia.w == 0)
        return;
    std::array<Punto, 4> q {};
    for (int i = 0; i < 4; ++i)
        q[static_cast<std::size_t> (i)] = proietta (storia[dove (quantiStoria - 4 + i)]);
    if (q[1].getDistanceFrom (q[2]) > 90.0f)          // il motore e' ripartito da capo: nessuna riga che attraversa il vetro
        return;
    const float lungo = scia.tratto (q[0], q[1], q[2], q[3], 0.80f / guadagno);
    // La scia svanisce secondo la strada percorsa: circa otto orbite a qualsiasi velocita'.
    guadagno *= std::exp (-lungo / 2600.0f);
    if (guadagno < 1.0e-3f)
    {
        for (auto* v : { &scia.fine, &scia.alone })
            for (auto& x : *v)
                x *= guadagno;
        guadagno = 1.0f;
    }
}

void VistaAttrattore::avanza (float secondi, bool datiVivi)
{
    std::array<HypnosisCoreProcessor::PuntoAttrattore, 256> nuovi {};
    const bool acceso = finestra.attivo() && finestra.motore().apvts.getRawParameterValue (par::voci[par::hypnosis].id)->load() > 0.0f;
    for (int n = 256; n == 256;)
    {
        n = finestra.motore().readAttractorPath (nuovi.data(), 256);
        ricevuti += n;
        if (acceso)
            coda.insert (coda.end(), nuovi.begin(), nuovi.begin() + n);
    }
    if (! acceso)
        coda.clear();

    bool cambia = false;
    // I punti arrivano a gruppi, un gruppo per blocco dell'host: si consumano a ritmo costante.
    if (! coda.empty())
    {
        const int quanti = juce::jlimit (1, static_cast<int> (coda.size()), static_cast<int> (std::ceil (static_cast<float> (coda.size()) * verso (secondi, 0.030f))));
        for (int i = 0; i < quanti; ++i)
            aggiungi (coda[static_cast<std::size_t> (i)]);
        testa = coda[static_cast<std::size_t> (quanti - 1)];
        coda.erase (coda.begin(), coda.begin() + quanti);
        cambia = true;
    }
    const float meta = acceso && datiVivi ? 1.0f : 0.0f;
    if (std::abs (meta - vita) > 0.004f)
    {
        vita += (meta - vita) * verso (secondi, 0.18f);
        cambia = true;
    }
    else if (std::abs (meta - vita) > 0.0f)
    {
        vita = meta;
        cambia = true;
    }
    if (scia.w > 0 && fantasmaCaos != (finestra.motore().apvts.getRawParameterValue (par::voci[par::chaosMode].id)->load() > 0.5f))
    {
        preparaFantasma();
        cambia = true;
    }
    if (cambia)
        repaint();
}

void VistaAttrattore::disegna (juce::Graphics& g, float)
{
    const auto& sf = finestra.sfondo();
    if (! sf.immagine().isValid())
        return;
    origine = ritaglia (sf, tema::grigliaAttr, uscita);
    const int w = uscita.getWidth(), h = uscita.getHeight();
    const float s = sf.scala();
    if (scia.w != w || scia.h != h || std::abs (scia.s - s) > 1.0e-5f)
        ricostruisci (w, h, s);

    const float kScia = guadagno * (0.30f + 0.70f * vita), kFant = 0.55f + 0.45f * vita;
    const float passo = 1.0f / (Tela::cella * s);
    {
        const juce::Image::BitmapData da (sf.immagine(), origine.x, origine.y, w, h), a (uscita, juce::Image::BitmapData::writeOnly);
        const int wa = scia.wa;
        for (int y = 0; y < h; ++y)
        {
            const float v = (static_cast<float> (y) + 0.5f) * passo;
            const int ja = juce::jlimit (0, scia.ha - 2, static_cast<int> (v));
            const float fy = juce::jlimit (0.0f, 1.0f, v - static_cast<float> (ja));
            const float *s0 = scia.alone.data() + ja * wa, *s1 = s0 + wa, *ps = scia.fine.data() + y * w, *pf = forma.data() + y * w;
            float *al = alone.data(), *lu = riga.data();
            // L'alone varia piano: si calcola ai bordi di ogni cella e si interpola in mezzo.
            for (int i = 0; i < wa; ++i)
                al[i] = 0.15f * (s0[i] + fy * (s1[i] - s0[i]));
            for (int ia = 0, i = 0; i < w && ia < wa - 1; ++ia)
            {
                const int fine = std::min (w, static_cast<int> (std::ceil (static_cast<float> (ia + 1) / passo - 0.5f)));
                const float d = (al[ia + 1] - al[ia]) * passo;
                float q = al[ia] + ((static_cast<float> (i) + 0.5f) * passo - static_cast<float> (ia)) * (al[ia + 1] - al[ia]);
                for (; i < fine; ++i, q += d)
                    lu[i] = q;
            }
            for (int i = 0; i < w; ++i)
                lu[i] = 128.0f * (kScia * (ps[i] + lu[i]) + kFant * pf[i]);
            // Fondo -> uscita in un solo passaggio: due canali per moltiplicazione, stessi arrotondamenti di "accendi".
            const juce::uint8* sotto = da.getLinePointer (y);
            juce::uint8* sopra = a.getLinePointer (y);
            const Velo* velo = tabella.data();
            for (int i = 0; i < w; ++i, sotto += 3, sopra += 3)
            {
                const Velo& t = velo[static_cast<int> (std::min (1024.0f, lu[i]))];
                const std::uint32_t estremi = ((static_cast<std::uint32_t> (sotto[0]) | static_cast<std::uint32_t> (sotto[2]) << 16) * t.resto + t.estremi) >> 8;
                sopra[0] = static_cast<juce::uint8> (estremi);
                sopra[1] = static_cast<juce::uint8> ((sotto[1] * t.resto + t.mezzo) >> 8);
                sopra[2] = static_cast<juce::uint8> (estremi >> 16);
            }
        }
    }
    tema::posa (g, uscita, origine, s);

    if (vita > 0.02f && quantiStoria >= 4)            // punto luminoso: dove si trova adesso il motore
    {
        const auto& t = storia[static_cast<std::size_t> ((inizioStoria + quantiStoria - 2) % storiaMassima)];
        const auto c = proietta (t);
        for (const auto& [r, a] : { std::pair<float, float> { 7.0f, 0.10f }, { 4.4f, 0.20f }, { 2.0f, 1.0f } })
        {
            g.setColour (juce::Colours::white.withAlpha (a * vita));
            g.fillEllipse (Rett (2.0f * r, 2.0f * r).withCentre (c));
        }
    }
}

//--- Trasformata ------------------------------------------------------------------------------------
void Trasformata::prepara (int quanti)
{
    n = quanti;
    const auto nn = static_cast<std::size_t> (n);
    for (auto* v : { &re, &im, &re2, &im2 })
        v->assign (nn, 0.0f);
    giri.clear();
    for (int l = n; l >= 4; l /= 4)
        for (int p = 0; p < l / 4; ++p)
        {
            Giro g {};
            for (std::size_t k = 0; k < 3; ++k)
            {
                const double a = -juce::MathConstants<double>::twoPi * static_cast<double> (p) * static_cast<double> (k + 1) / static_cast<double> (l);
                g.c[k] = static_cast<float> (std::cos (a));
                g.s[k] = static_cast<float> (std::sin (a));
            }
            giri.push_back (g);
        }
}
namespace
{
/** Una farfalla a quattro ripetuta "s" volte. Quattro vettori in fila: il compilatore usa da solo i registri larghi. */
void farfalla (const float* xr, const float* xi, float* yr, float* yi, int salto, int s, const std::array<float, 3>& c, const std::array<float, 3>& d) noexcept
{
    const float c1 = c[0], c2 = c[1], c3 = c[2], d1 = d[0], d2 = d[1], d3 = d[2];
    const float *ar = xr, *br = xr + salto, *cr = xr + 2 * salto, *er = xr + 3 * salto, *ai = xi, *bi = xi + salto, *ci = xi + 2 * salto, *ei = xi + 3 * salto;
    float *pr = yr, *qr = yr + s, *rr = yr + 2 * s, *tr = yr + 3 * s, *pi = yi, *qi = yi + s, *ri = yi + 2 * s, *ti = yi + 3 * s;
    const auto una = [&] (int i)
    {
        const float acr = ar[i] + cr[i], aci = ai[i] + ci[i], amr = ar[i] - cr[i], ami = ai[i] - ci[i];
        const float ber = br[i] + er[i], bei = bi[i] + ei[i], bmr = bi[i] - ei[i], bmi = er[i] - br[i];       // -i (b - e)
        const float ur = amr + bmr, ui = ami + bmi, vr = acr - ber, vi = aci - bei, wr = amr - bmr, wi = ami - bmi;
        pr[i] = acr + ber;          pi[i] = aci + bei;
        qr[i] = ur * c1 - ui * d1;  qi[i] = ur * d1 + ui * c1;
        rr[i] = vr * c2 - vi * d2;  ri[i] = vr * d2 + vi * c2;
        tr[i] = wr * c3 - wi * d3;  ti[i] = wr * d3 + wi * c3;
    };
    int i = 0;
   #if HYPNOSIS_SSE
    const __m128 C1 = _mm_set1_ps (c1), C2 = _mm_set1_ps (c2), C3 = _mm_set1_ps (c3), D1 = _mm_set1_ps (d1), D2 = _mm_set1_ps (d2), D3 = _mm_set1_ps (d3);
    for (; i + 4 <= s; i += 4)
    {
        const __m128 Ar = _mm_loadu_ps (ar + i), Ai = _mm_loadu_ps (ai + i), Br = _mm_loadu_ps (br + i), Bi = _mm_loadu_ps (bi + i);
        const __m128 Cr = _mm_loadu_ps (cr + i), Ci = _mm_loadu_ps (ci + i), Er = _mm_loadu_ps (er + i), Ei = _mm_loadu_ps (ei + i);
        const __m128 acr = _mm_add_ps (Ar, Cr), aci = _mm_add_ps (Ai, Ci), amr = _mm_sub_ps (Ar, Cr), ami = _mm_sub_ps (Ai, Ci);
        const __m128 ber = _mm_add_ps (Br, Er), bei = _mm_add_ps (Bi, Ei), bmr = _mm_sub_ps (Bi, Ei), bmi = _mm_sub_ps (Er, Br);
        const __m128 ur = _mm_add_ps (amr, bmr), ui = _mm_add_ps (ami, bmi), vr = _mm_sub_ps (acr, ber), vi = _mm_sub_ps (aci, bei), wr = _mm_sub_ps (amr, bmr), wi = _mm_sub_ps (ami, bmi);
        _mm_storeu_ps (pr + i, _mm_add_ps (acr, ber));
        _mm_storeu_ps (pi + i, _mm_add_ps (aci, bei));
        _mm_storeu_ps (qr + i, _mm_sub_ps (_mm_mul_ps (ur, C1), _mm_mul_ps (ui, D1)));
        _mm_storeu_ps (qi + i, _mm_add_ps (_mm_mul_ps (ur, D1), _mm_mul_ps (ui, C1)));
        _mm_storeu_ps (rr + i, _mm_sub_ps (_mm_mul_ps (vr, C2), _mm_mul_ps (vi, D2)));
        _mm_storeu_ps (ri + i, _mm_add_ps (_mm_mul_ps (vr, D2), _mm_mul_ps (vi, C2)));
        _mm_storeu_ps (tr + i, _mm_sub_ps (_mm_mul_ps (wr, C3), _mm_mul_ps (wi, D3)));
        _mm_storeu_ps (ti + i, _mm_add_ps (_mm_mul_ps (wr, D3), _mm_mul_ps (wi, C3)));
    }
   #endif
    for (; i < s; ++i)
        una (i);
}
} // namespace

/** Algoritmo di Stockham a passi di quattro: nessun riordino finale, memoria percorsa in fila. */
void Trasformata::esegui()
{
    std::size_t g = 0;
    int l = n, s = 1;
    for (; l >= 4; l /= 4, s *= 4)
    {
        const int m = l / 4;
        for (int p = 0; p < m; ++p, ++g)
            farfalla (re.data() + s * p, im.data() + s * p, re2.data() + 4 * s * p, im2.data() + 4 * s * p, s * m, s, giri[g].c, giri[g].s);
        re.swap (re2);
        im.swap (im2);
    }
    if (l == 2)
    {
        for (int i = 0; i < s; ++i)
        {
            const auto a = static_cast<std::size_t> (i), b = static_cast<std::size_t> (i + s);
            re2[a] = re[a] + re[b];  im2[a] = im[a] + im[b];
            re2[b] = re[a] - re[b];  im2[b] = im[a] - im[b];
        }
        re.swap (re2);
        im.swap (im2);
    }
}

//--- Analisi --------------------------------------------------------------------------------------
void Analisi::prepara (double sampleRate)
{
    if (! (sampleRate > 0.0) || std::abs (sampleRate - fs) < 0.5)
        return;
    fs = sampleRate;
    const int ordine = fs <= 50000.0 ? 14 : fs <= 100000.0 ? 15 : 16;      // sempre circa un terzo di secondo
    n = 1 << ordine;
    fft.prepara (n);
    const auto nn = static_cast<std::size_t> (n);
    finestra.resize (nn);
    for (std::size_t i = 0; i < nn; ++i)
        finestra[i] = static_cast<float> (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * static_cast<double> (i) / n));
    for (auto& a : anello) a.assign (nn, 0.0f);
    for (auto& p : potenza) p.assign (nn / 2 + 1, 0.0f);
    // Oltre questa riga ogni colonna dello spettro copre almeno due righe: li' basta la cima piu' alta.
    for (auto& b : bassi) b.assign (static_cast<std::size_t> (std::min (n / 2, 400)) + 1, {});
    scrittura = nuovi = 0;
}
void Analisi::aggiungi (const float* u, const float* r, int quanti)
{
    for (int i = 0; i < quanti && n > 0; ++i)
    {
        anello[0][static_cast<std::size_t> (scrittura)] = u[i];
        anello[1][static_cast<std::size_t> (scrittura)] = r[i];
        scrittura = (scrittura + 1) & (n - 1);
    }
    nuovi += quanti;
}
bool Analisi::calcola (bool subito)
{
    if (n == 0 || (nuovi == 0 && ! subito))
        return false;
    nuovi = 0;
    // Una sola trasformata per due segnali: uscita nella parte reale, rumble in quella immaginaria.
    const auto copia = [this] (const std::vector<float>& da, float* a)
    {
        const int coda = n - scrittura;                       // l'anello si legge in due pezzi, senza maschere
        const float *x = da.data() + scrittura, *y = da.data(), *f = finestra.data();
        for (int i = 0; i < coda; ++i)      a[i] = x[i] * f[i];
        for (int i = 0; i < scrittura; ++i) a[coda + i] = y[i] * f[coda + i];
    };
    copia (anello[0], fft.reale());
    copia (anello[1], fft.immaginaria());
    fft.esegui();
    const float *xr = fft.reale(), *xi = fft.immaginaria();
    const float norma = 4.0f / static_cast<float> (n);          // Hann: un seno di ampiezza 1 vale 1
    for (int k = 0; k <= n / 2; ++k)
    {
        const int j = (n - k) & (n - 1);
        const float re = xr[k] + xr[j], im = xi[k] - xi[j], rd = xr[k] - xr[j], id = xi[k] + xi[j], p = 0.25f * norma * norma;
        potenza[0][static_cast<std::size_t> (k)] = p * (re * re + im * im);
        potenza[1][static_cast<std::size_t> (k)] = p * (rd * rd + id * id);
    }
    // Decibel e cime delle righe basse servono a molte colonne: si calcolano una volta sola.
    for (std::size_t q = 0; q < 2; ++q)
        for (std::size_t k = 0; k < bassi[q].size(); ++k)
        {
            const auto c = cima (static_cast<int> (q), static_cast<int> (k));
            bassi[q][k] = { inDb (potenza[q][k]), inDb (c.potenza), c };
        }
    return true;
}
float Analisi::inDb (float p) { return 10.0f * std::log10 (p + 1.0e-13f); }

/** Un seno fra due righe: dal rapporto con la riga vicina piu' alta si ricava la posizione vera e, con la
    forma esatta della finestra di Hann, la sua altezza (errore sotto 0,01 dB). */
Analisi::Cima Analisi::cima (int quale, int k) const
{
    const auto& d = potenza[static_cast<std::size_t> (quale)];
    const auto in = [&d, this] (int i) { return d[static_cast<std::size_t> (juce::jlimit (0, n / 2, i))]; };
    const float prima = in (k - 1), b = in (k), dopo = in (k + 1), v = std::max (prima, dopo);
    if (b <= 1.0e-13f || v > b)
        return { b, static_cast<double> (k), false };
    const float a = std::sqrt (v / b), s = std::max (0.0f, (2.0f * a - 1.0f) / (a + 1.0f)), s2 = s * s;
    return { b * std::exp (s2 * (1.28987f + 0.0824f * s2)), k + static_cast<double> (dopo > prima ? s : -s), true };
}
float Analisi::livello (int quale, double f0, double f1) const
{
    if (n == 0)
        return fondo;
    const auto& d = potenza[static_cast<std::size_t> (quale)];
    const auto& pronte = bassi[static_cast<std::size_t> (quale)];
    const int ultimo = n / 2;
    const double p0 = f0 * n / fs, p1 = f1 * n / fs;
    if (p0 > ultimo)
        return fondo;
    float m = 0.0f;
    for (int k = static_cast<int> (std::ceil (p0)); k <= std::min (ultimo, static_cast<int> (std::floor (p1))); ++k)
        m = std::max (m, d[static_cast<std::size_t> (k)] > m ? cima (quale, k).potenza : 0.0f);
    if (p1 - p0 >= 2.0)
        return std::max (fondo, inDb (m));
    // Nei bassi una colonna e' piu' stretta di una riga: curva morbida fra le righe e, vicino a una
    // cima, la forma vera della finestra: un seno ha una punta sola, nel punto giusto.
    const auto riga = [&] (int k) -> Riga
    {
        k = juce::jlimit (0, ultimo, k);
        if (k < static_cast<int> (pronte.size()))
            return pronte[static_cast<std::size_t> (k)];
        const auto c = cima (quale, k);
        return { inDb (d[static_cast<std::size_t> (k)]), inDb (c.potenza), c };
    };
    const auto fra = [&] (double p)
    {
        p = juce::jlimit (0.0, static_cast<double> (ultimo), p);
        const int k = static_cast<int> (p);
        const auto r0 = riga (k), r1 = riga (k + 1);
        const float t = static_cast<float> (p - k), a = riga (k - 1).db, b = r0.db, c = r1.db, e = riga (k + 2).db;
        float v = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - e + t * (3.0f * (b - c) + e - a)));
        v = std::min (v, std::max (r0.cimaDb, r1.cimaDb));
        for (const auto* q : { &r0, &r1 })
            if (const float d2 = static_cast<float> ((p - q->cima.dove) * (p - q->cima.dove)); q->cima.vera && d2 < 1.0f)
            {
                const float lobo = q->cimaDb - d2 * (5.602f + 0.357f * d2);
                v = lobo + d2 * (v - lobo);
            }
        return v;
    };
    const float v = std::max (fra (p0), fra (p1));
    return std::max (fondo, m > 0.0f ? std::max (v, inDb (m)) : v);
}

//--- VistaSpettro ------------------------------------------------------------------------------------
VistaSpettro::VistaSpettro (Finestra& f) : Pezzo (f, tema::graficoSp)
{
    for (auto* v : { &bersaglio, &mostrato })
        for (auto& c : *v)
            c.assign (static_cast<std::size_t> (colonne), Analisi::fondo);
    filtro.assign (static_cast<std::size_t> (colonne), Analisi::fondo);
    for (int i = 0; i < colonne; ++i)
        hzColonna.push_back (tema::spettro::hzDi ((static_cast<float> (i) + 0.5f) * 0.5f));
    for (int i = 0; i <= colonne; ++i)
        hzBordo.push_back (tema::spettro::hzDi (0.5f * static_cast<float> (i)));
    for (auto& l : letti)
        l.resize (4096);
    setTitle ("Spectrum");
    setTooltip ("Output and rumble-only spectrum, 20 Hz to 20 kHz. A full scale sine reads 0 dB. Red: response of the rumble filter.");
}
float VistaSpettro::filtroDb (double hz, double crossover, double cutoff, float tension)
{
    return CurvaFiltro (crossover, cutoff, tension).inDb (hz);
}
VistaSpettro::CurvaFiltro::CurvaFiltro (double crossover, double cutoff, float tension)
{
    const double Q = static_cast<double> (TensionMacro::rumbleResonance (tension)), oct = static_cast<double> (TensionMacro::rumbleClosureOctaves (tension));
    const double c = juce::jlimit (20.0, 800.0, cutoff * std::exp2 (-oct)), g = base::livelloFiltroRumble (Q, oct);
    ix = 1.0 / (crossover * crossover);
    ic = 1.0 / (c * c);
    iq = 1.0 / (Q * Q);
    g2 = g * g;
}
float VistaSpettro::CurvaFiltro::inDb (double hz) const
{
    // Tutto in potenza: una divisione e un logaritmo per punto, perche' con la Tension automatizzata si rifa' a ogni quadro.
    const double h2 = hz * hz, x = h2 * ix, l = 1.0 + x * x, v2 = h2 * ic, a = 1.0 - v2;
    return static_cast<float> (10.0 * std::log10 (g2 / (l * l * (a * a + v2 * iq)) + 1.0e-18));
}
void VistaSpettro::aggiornaFiltro()
{
    const auto v = [this] (std::size_t i) { return finestra.motore().apvts.getRawParameterValue (par::voci[i].id)->load(); };
    const std::array<float, 3> ora { v (par::rumbleCrossover), v (par::rumbleCutoff), v (par::tension) };
    bool uguale = true;
    for (std::size_t i = 0; i < 3; ++i)
        uguale = uguale && std::abs (ora[i] - ultimiFiltro[i]) < 1.0e-6f;
    if (uguale)
        return;
    ultimiFiltro = ora;
    const CurvaFiltro curva (static_cast<double> (ora[0]), static_cast<double> (ora[1]), ora[2]);
    for (std::size_t i = 0; i < filtro.size(); ++i)
        filtro[i] = curva.inDb (hzColonna[i]);
    repaint();
}
int VistaSpettro::leggiDati()
{
    analisi.prepara (finestra.motore().getSampleRate());
    int totale = 0;
    for (int n = static_cast<int> (letti[0].size()); n == static_cast<int> (letti[0].size());)
    {
        n = finestra.motore().readSpectrumTap (letti[0].data(), letti[1].data(), n);
        analisi.aggiungi (letti[0].data(), letti[1].data(), n);
        totale += n;
    }
    return totale;
}
void VistaSpettro::avanza (float secondi, bool datiVivi)
{
    aggiornaFiltro();
    daUltimoCalcolo += secondi;
    if (datiVivi && daUltimoCalcolo >= 0.032f)
    {
        daUltimoCalcolo = 0.0f;
        if (analisi.calcola())
            for (int i = 0; i < colonne; ++i)
            {
                const double f0 = hzBordo[static_cast<std::size_t> (i)], f1 = hzBordo[static_cast<std::size_t> (i + 1)];
                for (int q = 0; q < 2; ++q)
                    bersaglio[static_cast<std::size_t> (q)][static_cast<std::size_t> (i)] = analisi.livello (q, f0, f1);
            }
    }
    else if (! datiVivi)
    {
        for (auto& b : bersaglio)
            std::fill (b.begin(), b.end(), Analisi::fondo);
    }
    // Salita quasi immediata, discesa costante di 30 dB al secondo: identica a ogni velocita' dello schermo.
    const float su = verso (secondi, 0.020f), giu = 30.0f * secondi;
    float mossa = 0.0f;
    for (std::size_t q = 0; q < 2; ++q)
        for (std::size_t i = 0; i < static_cast<std::size_t> (colonne); ++i)
        {
            const float b = bersaglio[q][i], m = mostrato[q][i];
            const float nuovo = b > m ? m + (b - m) * su : std::max (b, m - giu);
            if (std::max (m, nuovo) > tema::spettro::dbFondo - 2.0f)
                mossa = std::max (mossa, std::abs (nuovo - m));
            mostrato[q][i] = nuovo;
        }
    if (mossa > 0.02f)
        repaint();
}
float VistaSpettro::getMostrato (int quale, double hz) const
{
    const int i = juce::jlimit (0, colonne - 1, static_cast<int> (tema::spettro::xDi (hz) * 2.0f));
    return mostrato[static_cast<std::size_t> (quale)][static_cast<std::size_t> (i)];
}
void VistaSpettro::disegna (juce::Graphics& g, float)
{
    const auto& sf = finestra.sfondo();
    if (! sf.immagine().isValid())
        return;
    const auto origine = ritaglia (sf, tema::graficoSp, uscita);
    const int w = uscita.getWidth(), h = uscita.getHeight();
    const float s = sf.scala(), scarto = static_cast<float> (origine.x) - tema::grigliaSp.getX() * s, scartoY = static_cast<float> (origine.y) - tema::grigliaSp.getY() * s;
    const float vita = finestra.attivo() ? 1.0f : 0.45f;
    {
        const juce::Image::BitmapData da (sf.immagine(), origine.x, origine.y, w, h), a (uscita, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            std::memcpy (a.getLinePointer (y), da.getLinePointer (y), static_cast<std::size_t> (w * 3));

        struct Curva { const std::vector<float>* v; int r, g, b; float riempi, linea, spessore; };
        const std::array<Curva, 3> curve {{ { &mostrato[1], 128, 158, 178, 0.34f, 0.92f, 1.25f },
                                            { &filtro,      226, 120, 113, 0.0f,  0.80f * vita, 1.15f },
                                            { &mostrato[0], 232, 238, 243, 0.17f, 0.96f, 1.45f } }};
        const float suolo = static_cast<float> (h);
        for (const auto& c : curve)
        {
            const auto yDi = [&] (int x)
            {
                const float p = juce::jlimit (0.0f, static_cast<float> (colonne - 1), ((static_cast<float> (x) + 0.5f + scarto) / s) * 2.0f - 0.5f);
                const auto i = static_cast<std::size_t> (p);
                const float t = p - static_cast<float> (i), v0 = (*c.v)[i], v1 = (*c.v)[std::min (i + 1, static_cast<std::size_t> (colonne - 1))];
                return juce::jlimit (-20.0f, suolo + 20.0f, tema::spettro::yDi (static_cast<double> (v0 + t * (v1 - v0))) * s - scartoY);
            };
            float prima = yDi (-1), ora = yDi (0);
            const float mezzo = 0.5f * c.spessore * std::max (1.0f, s);
            for (int x = 0; x < w; ++x)
            {
                const float dopo = yDi (x + 1), m0 = 0.5f * (prima + ora), m1 = 0.5f * (ora + dopo);
                const float alto = std::min (ora, std::min (m0, m1)) - mezzo, basso = std::max (ora, std::max (m0, m1)) + mezzo;
                const int y0 = juce::jmax (0, static_cast<int> (std::floor (alto)));
                const float scende = 0.75f / std::max (1.0f, suolo - ora);
                for (int y = y0; y < h; ++y)
                {
                    const float fy = static_cast<float> (y), sopra = std::min (fy + 1.0f, basso) - std::max (fy, alto);
                    float forza = 0.0f;
                    if (c.riempi > 0.0f && fy >= ora)
                        forza = c.riempi * (1.0f - scende * (fy - ora));
                    if (sopra > 0.0f)
                        forza = std::max (forza, c.linea * std::min (1.0f, sopra));
                    else if (c.riempi <= 0.0f)
                        break;
                    if (forza > 0.002f)
                        accendi (reinterpret_cast<juce::PixelRGB*> (a.getPixelPointer (x, y)), c.r, c.g, c.b, static_cast<int> (256.0f * forza));
                }
                prima = ora;
                ora = dopo;
            }
        }
    }
    tema::posa (g, uscita, origine, s);
}

//--- Livelli ---------------------------------------------------------------------------------------------
namespace
{
const Rett vanoPicco { 1118.0f, 21.4f, 78.8f, 8.8f }, vanoRms { 1118.2f, 38.2f, 78.4f, 6.8f };
constexpr int tacche = 32;
}
Livelli::Livelli (Finestra& f) : Pezzo (f, { 1115.0f, 18.0f, 85.0f, 31.0f }) { setTitle ("Output level"); }

juce::String Livelli::getTooltip()
{
    const auto t = [] (float db) { return db < -90.0f ? juce::String ("-inf") : juce::String (db, 1); };
    return "Output level. Peak " + t (piccoDb) + " dBFS (top), RMS " + t (rmsDb) + " dBFS (bottom).";
}
void Livelli::avanza (float secondi, bool datiVivi)
{
    auto& m = finestra.motore();
    const auto db = [] (float v) { return v > 1.0e-5f ? 20.0f * std::log10 (v) : -100.0f; };
    const float p = datiVivi ? db (std::max (m.getOutputPeak (0), m.getOutputPeak (1))) : -100.0f, r = datiVivi ? db (std::max (m.getOutputRms (0), m.getOutputRms (1))) : -100.0f;
    // Il motore da' gia' discese morbide: qui si uniscono solo i gradini fra un blocco e l'altro.
    piccoDb = p > piccoDb ? p : piccoDb + (p - piccoDb) * verso (secondi, 0.035f);
    rmsDb += (r - rmsDb) * verso (secondi, 0.035f);
    tenuta = p > 0.0f ? 1.2f : std::max (0.0f, tenuta - secondi);      // spia rossa oltre 0 dBFS
    const int t = juce::roundToInt (posizione (piccoDb) * tacche), l = juce::roundToInt (posizione (rmsDb) * vanoRms.getWidth() * finestra.scala() * 2.0f);
    if (t != tacchePrima || l != larghezzaPrima || rossoPrima != (tenuta > 0.0f))
    {
        tacchePrima = t;
        larghezzaPrima = l;
        rossoPrima = tenuta > 0.0f;
        repaint();
    }
}
void Livelli::disegna (juce::Graphics& g, float)
{
    const float passo = vanoPicco.getWidth() / tacche;
    for (int i = 0; i < tacche; ++i)
    {
        const bool oltre = i >= juce::roundToInt (posizione (0.0f) * tacche), su = i < tacchePrima || (oltre && rossoPrima && i == tacche - 1);
        g.setColour (oltre ? (su ? tema::rosso : juce::Colour (0xff45262a)) : su ? juce::Colour (0xffb9bdc1).interpolatedWith (juce::Colour (0xffe8ebee), static_cast<float> (i) / tacche) : juce::Colour (0xff34373c));
        g.fillRect (Rett { vanoPicco.getX() + passo * static_cast<float> (i), vanoPicco.getY(), passo * 0.58f, vanoPicco.getHeight() });
    }
    const float l = posizione (rmsDb) * vanoRms.getWidth();
    if (l > 0.3f)
    {
        g.setGradientFill ({ juce::Colour (0xffc3c6c9), 0.0f, vanoRms.getY(), juce::Colour (0xff999ca0), 0.0f, vanoRms.getBottom(), false });
        g.fillRect (vanoRms.withWidth (l));
    }
}

//--- Correlazione ---------------------------------------------------------------------------------------------
Correlazione::Correlazione (Finestra& f) : Pezzo (f, { 558.0f, 535.0f, 232.5f, 21.0f })
{
    setTitle ("Kick and rumble correlation");
    setTooltip ("Kick and rumble below 110 Hz. +1.0: they add up. -1.0: they cancel each other.");
}
void Correlazione::avanza (float secondi, bool datiVivi)
{
    const float meta = datiVivi && finestra.attivo() ? juce::jlimit (-1.0f, 1.0f, finestra.motore().getSubCorrelation()) : 0.0f;
    valore += (meta - valore) * verso (secondi, 0.09f);
    if (std::abs (valore - disegnato) > 0.002f)
    {
        disegnato = valore;
        repaint();
    }
}
void Correlazione::disegna (juce::Graphics& g, float)
{
    constexpr float y = 545.4f, alto = 6.8f;
    const Rett tutto { xDi (-1.0f), y - 0.5f * alto, xDi (1.0f) - xDi (-1.0f), alto };
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRoundedRectangle (tutto, 2.4f);
    const float x = xDi (disegnato), zero = xDi (0.0f);
    if (std::abs (x - zero) > 0.4f)
    {
        const auto r = Rett::leftTopRightBottom (std::min (x, zero), tutto.getY(), std::max (x, zero), tutto.getBottom());
        const auto c = disegnato < 0.0f ? tema::rosso : tema::luce;
        for (const auto& [e, a] : { std::pair<float, float> { 4.6f, 0.07f }, { 3.0f, 0.11f }, { 1.5f, 0.18f } })
        {
            g.setColour (c.withAlpha (a));
            g.fillRoundedRectangle (r.expanded (e * 0.7f, e), 2.4f + e);
        }
        g.setGradientFill ({ c.brighter (0.25f), 0.0f, r.getY(), c.darker (0.06f), 0.0f, r.getBottom(), false });
        g.fillRoundedRectangle (r, 2.2f);
    }
    g.setColour (juce::Colours::white);
    g.fillRect (Rett (1.5f, 11.0f).withCentre ({ zero, y }));
}
} // namespace hypnosis
