#pragma once
//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Ritmo.h : quanti quadri al secondo disegnare. Computer in difficolta': 60, poi 30, poi 20.
//  Riceve solo i costi dei quadri: si prova con costi simulati, senza dipendere dal computer. Il suono non cambia mai.
//==============================================================================
namespace hypnosis
{
class Ritmo
{
public:
    int getQuadri() const noexcept { return quadri; }

    /** Costo di un quadro in millisecondi di processore: dati, animazione e disegno. */
    void aggiungi (double ms) noexcept
    {
        // Un quadro vale al massimo tutto il proprio tempo: un intoppo isolato di mezzo secondo non si trascina nella media (E031).
        const double periodo = 1000.0 / quadri;
        costoMedio += 0.05 * ((ms < periodo ? ms : periodo) - costoMedio);
        const double quota = costoMedio * quadri / 1000.0;      // parte di un processore usata dalla finestra
        lenti = quota > 0.30 ? lenti + 1 : 0;
        leggeri = quota * 60.0 / quadri < 0.20 ? leggeri + 1 : 0;
        if (lenti > 45 && quadri > 20)
        {
            quadri = quadri > 30 ? 30 : 20;
            lenti = 0;
        }
        else if (leggeri > 5 * quadri && quadri < 60)
        {
            quadri = quadri < 30 ? 30 : 60;
            leggeri = 0;
        }
    }

private:
    double costoMedio = 0.0;
    int quadri = 60, lenti = 0, leggeri = 0;
};
} // namespace hypnosis
