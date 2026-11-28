// aafont.h — font con bordi sfumati (anti-aliasing a 16 livelli) per GrainGo
//
// I font sono generati da file TTF con tools/make_aafont.py: ogni glifo è una
// mappa di opacità a 4 bit. Il testo viene fuso col colore di sfondo indicato,
// quindi non serve leggere i pixel dello schermo. Stesso codice su console e PC.

#pragma once
#include <stdint.h>

struct AAGlyph
{
    uint32_t off;    // posizione nella bitmap (byte)
    uint8_t  w, h;   // dimensioni
    uint16_t adv16;  // avanzamento orizzontale in 1/16 di pixel
    int8_t   xo, yo; // spostamento dal punto di partenza sulla linea di base
};

struct AAFont
{
    const uint8_t* bitmap; // 2 pixel per byte (4 bit ciascuno), righe allineate al byte
    const AAGlyph* glyph;
    uint16_t       first, last;
    uint8_t        yAdvance;
    uint8_t        ascent;
};

namespace aa
{

static inline uint16_t Mix(uint16_t bg, uint16_t fg, int a) // a = 0..15
{
    if(a <= 0)
        return bg;
    if(a >= 15)
        return fg;
    const int br = (bg >> 11) & 31, bgg = (bg >> 5) & 63, bb = bg & 31;
    const int fr = (fg >> 11) & 31, fgg = (fg >> 5) & 63, fb = fg & 31;
    const int r = br + (fr - br) * a / 15, g = bgg + (fgg - bgg) * a / 15, b = bb + (fb - bb) * a / 15;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline int Width(const AAFont* f, const char* s)
{
    int w16 = 0;
    for(; *s; s++)
        if((uint8_t)*s >= f->first && (uint8_t)*s <= f->last)
            w16 += f->glyph[(uint8_t)*s - f->first].adv16;
    return (w16 + 8) >> 4;
}

// Disegna un carattere con la linea di base in y; restituisce l'avanzamento in 1/16 px
template <class C>
static inline int DrawChar16(C& c, const AAFont* f, char ch, int x, int y, uint16_t fg, uint16_t bg)
{
    if((uint8_t)ch < f->first || (uint8_t)ch > f->last)
        return 0;
    const AAGlyph& g   = f->glyph[(uint8_t)ch - f->first];
    const uint8_t* row = f->bitmap + g.off;
    const int      rb  = (g.w + 1) / 2;
    for(int yy = 0; yy < g.h; yy++, row += rb)
    {
        int run_a = 0, run_x = 0;
        for(int xx = 0; xx <= g.w; xx++)
        {
            int a = 0;
            if(xx < g.w)
                a = (xx & 1) ? (row[xx >> 1] & 15) : (row[xx >> 1] >> 4);
            if(xx == g.w || a != run_a)
            {
                if(run_a > 0)
                    c.hline(x + g.xo + run_x, y + g.yo + yy, xx - run_x, Mix(bg, fg, run_a));
                run_a = a;
                run_x = xx;
            }
        }
    }
    return g.adv16;
}

// Scrive una riga di testo; restituisce la x finale
template <class C>
static inline int Text(C& c, const AAFont* f, const char* s, int x, int y, uint16_t fg, uint16_t bg)
{
    int x16 = x << 4;
    for(; *s; s++)
        x16 += DrawChar16(c, f, *s, (x16 + 8) >> 4, y, fg, bg);
    return (x16 + 8) >> 4;
}

} // namespace aa
