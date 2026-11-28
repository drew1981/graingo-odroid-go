// boot_anim.h — animazione d'avvio di GrainGo
//
// Lo stesso codice disegna i fotogrammi sulla console (LovyanGFX) e sul PC
// (anteprima): cambia solo la "tela" C, che deve offrire
//   void clear(uint16_t c);
//   void hline(int x, int y, int w, uint16_t c);
//   void vline(int x, int y, int h, uint16_t c);
//   void circle(int x, int y, int r, uint16_t c);   // pieno
//   void line(int x0, int y0, int x1, int y1, uint16_t c);
// I font sono GFXfont (stesso formato su console e PC).

#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "aafont.h"

namespace boot
{

static const float kDuration = 3.0f; // secondi
static const int   kW = 320, kH = 240;
static const int   kWaveX0 = 20, kWaveX1 = 300, kWaveY = 150;
static const int   kNumIn = 110; // grani che arrivano a formare l'onda
static const int   kNumBurst = 80; // grani sparati dalla testina
static const int   kNumIdle  = 18; // scintille finali sull'onda

// --- colori (RGB565), uguali all'interfaccia ---
static inline uint16_t Rgb(int r, int g, int b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static inline uint16_t Lerp(uint16_t a, uint16_t b, float t)
{
    if(t <= 0.f)
        return a;
    if(t >= 1.f)
        return b;
    const int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
    const int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
    const int r = ar + (int)((br - ar) * t), g = ag + (int)((bg - ag) * t), bl = ab + (int)((bb - ab) * t);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static const uint16_t BG       = Rgb(8, 10, 14);
static const uint16_t WAVE     = Rgb(70, 210, 190);
static const uint16_t WAVE_DIM = Rgb(30, 85, 80);
static const uint16_t REGION   = Rgb(30, 40, 58);
static const uint16_t ORANGE   = Rgb(255, 120, 30);  // arancio caldo
static const uint16_t GRAIN    = Rgb(255, 205, 160); // pesca chiaro
static const uint16_t DIM      = Rgb(120, 128, 142);
static const uint16_t TRAIL    = Rgb(120, 56, 20);

static inline float Clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
static inline float EaseOut(float x) { x = Clamp01(x); return 1.f - (1.f - x) * (1.f - x) * (1.f - x); }
static inline float EaseInOut(float x)
{
    x = Clamp01(x);
    return x < 0.5f ? 4.f * x * x * x : 1.f - powf(-2.f * x + 2.f, 3.f) * 0.5f;
}

// --- dati precalcolati (deterministici: stesso risultato su PC e console) ---
struct Data
{
    int8_t amp_hi[kWaveX1 - kWaveX0], amp_lo[kWaveX1 - kWaveX0];
    float  in_sx[kNumIn], in_sy[kNumIn], in_tx[kNumIn], in_ty[kNumIn], in_d[kNumIn], in_sw[kNumIn];
    float  b_t[kNumBurst], b_y[kNumBurst], b_vx[kNumBurst], b_vy[kNumBurst];
    float  s_t[kNumIdle], s_x[kNumIdle], s_y[kNumIdle];
    bool   ready = false;
};

static inline uint32_t Xs(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
static inline float Uni(uint32_t& s) { return (Xs(s) >> 8) * (1.f / 16777216.f); }

static inline void Prepare(Data& d)
{
    uint32_t s = 0x9E3779B9u;
    for(int i = 0; i < kWaveX1 - kWaveX0; i++)
    {
        const float x   = (float)i;
        const float env = 0.30f + 0.70f * fabsf(sinf(x * 0.021f + 0.6f)) * (0.55f + 0.45f * sinf(x * 0.067f + 1.3f));
        const float a   = 36.f * env * (0.8f + 0.2f * Uni(s));
        d.amp_hi[i]     = (int8_t)a;
        d.amp_lo[i]     = (int8_t)(a * (0.75f + 0.25f * Uni(s)));
    }
    for(int i = 0; i < kNumIn; i++)
    {
        d.in_sx[i]   = -40.f + 400.f * Uni(s);
        d.in_sy[i]   = -40.f + 320.f * Uni(s);
        const int c  = (int)(Uni(s) * (kWaveX1 - kWaveX0 - 1));
        d.in_tx[i]   = (float)(kWaveX0 + c);
        d.in_ty[i]   = kWaveY + (Uni(s) * 2.f - 1.f) * d.amp_hi[c] * 0.85f;
        d.in_d[i]    = 0.35f * Uni(s);
        d.in_sw[i]   = (Uni(s) * 2.f - 1.f) * 40.f;
    }
    for(int i = 0; i < kNumBurst; i++)
    {
        d.b_t[i]  = 1.20f + 1.0f * (i + Uni(s)) / kNumBurst; // nascono al passaggio della testina
        d.b_y[i]  = (Uni(s) * 2.f - 1.f) * 0.9f;              // frazione dell'ampiezza
        d.b_vx[i] = (Uni(s) * 2.f - 1.f) * 28.f;
        d.b_vy[i] = (Uni(s) * 2.f - 1.f) * 45.f;
    }
    for(int i = 0; i < kNumIdle; i++)
    {
        d.s_t[i] = 2.20f + 0.75f * Uni(s);
        d.s_x[i] = kWaveX0 + 4.f + Uni(s) * (kWaveX1 - kWaveX0 - 8);
        d.s_y[i] = (Uni(s) * 2.f - 1.f) * 0.8f;
    }
    d.ready = true;
}

// posizione di un grano in arrivo al tempo t
static inline bool InPos(const Data& d, int i, float t, float& x, float& y)
{
    const float p = Clamp01((t - d.in_d[i]) / 0.6f);
    if(p <= 0.f)
        return false;
    const float e  = EaseOut(p);
    const float dx = d.in_tx[i] - d.in_sx[i], dy = d.in_ty[i] - d.in_sy[i];
    const float len = sqrtf(dx * dx + dy * dy) + 1e-3f;
    const float sw  = sinf(e * 3.14159f) * d.in_sw[i]; // percorso curvo
    x               = d.in_sx[i] + dx * e - dy / len * sw;
    y               = d.in_sy[i] + dy * e + dx / len * sw;
    return true;
}

// la testina scorre a velocità costante, come quando suoni
static inline float PlayheadX(float t)
{
    return kWaveX0 + Clamp01((t - 1.2f) / 1.0f) * (kWaveX1 - kWaveX0 - 1);
}

// --- testo con GFXfont, disegnato a mano (identico su PC e console) ---
template <class C, class F>
static int TextWidth(const F* f, const char* s)
{
    int w = 0;
    for(; *s; s++)
        if((uint8_t)*s >= f->first && (uint8_t)*s <= f->last)
            w += f->glyph[(uint8_t)*s - f->first].xAdvance;
    return w;
}

template <class C, class F>
static int DrawChar(C& c, const F* f, char ch, int x, int y, uint16_t col)
{
    if((uint8_t)ch < f->first || (uint8_t)ch > f->last)
        return 0;
    const auto&    g    = f->glyph[(uint8_t)ch - f->first];
    const uint8_t* bm   = f->bitmap + g.bitmapOffset;
    int            bit  = 0;
    uint8_t        bits = 0;
    for(int yy = 0; yy < g.height; yy++)
    {
        int run = -1;
        for(int xx = 0; xx < g.width; xx++)
        {
            if(!(bit++ & 7))
                bits = *bm++;
            const bool on = bits & 0x80;
            bits <<= 1;
            if(on && run < 0)
                run = xx;
            if((!on || xx == g.width - 1) && run >= 0)
            {
                const int end = on ? xx + 1 : xx;
                c.hline(x + g.xOffset + run, y + g.yOffset + yy, end - run, col);
                run = -1;
            }
        }
    }
    return g.xAdvance;
}

// --- un fotogramma ---
// title_font: GFXfont (Orbitron) — sub_font: AAFont con bordi sfumati (Exo 2)
template <class C, class F1>
static void Frame(C& c, const Data& d, float t, const F1* title_font, const AAFont* sub_font)
{
    c.clear(BG);
    const int   n    = kWaveX1 - kWaveX0;
    const float wrev = EaseOut((t - 0.75f) / 0.5f); // comparsa dell'onda
    const bool  sweeping = t >= 1.2f;
    const float phx  = PlayheadX(t);
    const int   rw   = 14;
    const float ph_fade = 1.f - Clamp01((t - 2.25f) / 0.25f); // la testina si spegne alla fine

    // zona intorno alla testina
    if(sweeping && ph_fade > 0.f)
        for(int x = (int)phx - rw; x <= (int)phx + rw; x++)
            if(x >= kWaveX0 && x < kWaveX1)
                c.vline(x, kWaveY - 44, 89, Lerp(BG, REGION, ph_fade));

    // forma d'onda che cresce dal centro
    if(wrev > 0.f)
        for(int i = 0; i < n; i++)
        {
            const int x  = kWaveX0 + i;
            const int hi = (int)(d.amp_hi[i] * wrev), lo = (int)(d.amp_lo[i] * wrev);
            uint16_t  col = Lerp(BG, WAVE_DIM, wrev);
            if(sweeping && ph_fade > 0.f && fabsf(x - phx) <= rw)
                col = Lerp(col, WAVE, ph_fade);
            c.vline(x, kWaveY - hi, hi + lo + 1, col);
        }

    // grani in arrivo: scia + punto; si fondono nell'onda quando compare
    const float merge = Clamp01((t - 0.85f) / 0.45f);
    if(merge < 1.f)
        for(int i = 0; i < kNumIn; i++)
        {
            float x, y;
            if(!InPos(d, i, t, x, y))
                continue;
            float px, py;
            if(InPos(d, i, t - 0.035f, px, py) && (fabsf(px - x) + fabsf(py - y)) > 1.5f)
                c.line((int)px, (int)py, (int)x, (int)y, Lerp(TRAIL, BG, merge));
            const uint16_t col = Lerp(GRAIN, WAVE, merge);
            c.circle((int)x, (int)y, merge < 0.5f ? 2 : 1, col);
        }

    // grani sparati dalla testina (come quando suoni)
    for(int i = 0; i < kNumBurst; i++)
    {
        const float age = t - d.b_t[i];
        const float life = 0.5f;
        if(age < 0.f || age > life)
            continue;
        const float bx  = PlayheadX(d.b_t[i]);
        const int   ci  = (int)bx - kWaveX0;
        const float a   = d.amp_hi[ci < 0 ? 0 : (ci >= n ? n - 1 : ci)];
        const float x   = bx + d.b_vx[i] * age;
        const float y   = kWaveY + d.b_y[i] * a + d.b_vy[i] * age;
        const float w   = 0.5f - 0.5f * cosf(2.f * 3.14159f * age / life); // finestra di Hann
        c.circle((int)x, (int)y, 1 + (int)(w * 3.f), w > 0.5f ? GRAIN : ORANGE);
    }

    // scintille finali: qualche grano che si accende qua e là sull'onda
    for(int i = 0; i < kNumIdle; i++)
    {
        const float age = t - d.s_t[i];
        if(age < 0.f || age > 0.45f)
            continue;
        const int   ci = (int)d.s_x[i] - kWaveX0;
        const float w  = 0.5f - 0.5f * cosf(2.f * 3.14159f * age / 0.45f);
        c.circle((int)d.s_x[i], kWaveY + (int)(d.s_y[i] * d.amp_hi[ci]), 1 + (int)(w * 2.f),
                 w > 0.5f ? GRAIN : ORANGE);
    }

    // testina
    if(sweeping && ph_fade > 0.f)
        c.vline((int)phx, kWaveY - 46, 93, Lerp(BG, ORANGE, ph_fade));

    // titolo: lettere che cadono una alla volta
    const char* title = "GrainGo";
    const int   tw    = TextWidth<C>(title_font, title);
    int         x     = (kW - tw) / 2;
    for(int i = 0; title[i]; i++)
    {
        const float lt = (t - 1.55f - i * 0.07f) / 0.3f;
        if(lt > 0.f)
        {
            const int dy = (int)((1.f - EaseOut(lt)) * -14.f);
            DrawChar(c, title_font, title[i], x, 78 + dy, Lerp(BG, ORANGE, Clamp01(lt)));
        }
        x += title_font->glyph[(uint8_t)title[i] - title_font->first].xAdvance;
    }

    // sottotitolo
    const float st = Clamp01((t - 2.1f) / 0.4f);
    if(st > 0.f)
    {
        const char*    sub = "player granulare";
        const uint16_t col = Lerp(BG, DIM, st);
        aa::Text(c, sub_font, sub, (kW - aa::Width(sub_font, sub)) / 2, 102, col, BG);
    }
}

} // namespace boot
