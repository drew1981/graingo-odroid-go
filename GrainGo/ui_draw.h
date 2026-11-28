// ui_draw.h — disegno dell'interfaccia di GrainGo
//
// Come boot_anim.h, lo stesso codice disegna sulla console (sprite LovyanGFX)
// e sul PC (anteprime). La tela C deve offrire:
//   clear(c) hline(x,y,w,c) vline(x,y,h,c) rect(x,y,w,h,c) circle(x,y,r,c)
//   ring(x,y,r,c) line(x0,y0,x1,y1,c) pixel(x,y,c)
// Ogni zona (barra in alto, onda, caselle, barra in basso) ha la sua tela con
// origine (0,0).

#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "aafont.h"
#include "boot_anim.h"
#include "engine.h"

namespace ui
{

using boot::Lerp;
using boot::Rgb;

// --- disposizione (320 x 240) ---
static const int kTopH    = 18;
static const int kWaveY   = 18, kWaveW = 320, kWaveH = 88;
static const int kCellY   = 108, kCellW = 160, kCellH = 14, kRows = 8;
static const int kBottomY = 220, kBottomH = 20;

// --- colori ---
static const uint16_t BG       = boot::BG;
static const uint16_t PANEL    = Rgb(20, 24, 32);
static const uint16_t WAVE     = boot::WAVE;
static const uint16_t WAVE_DIM = boot::WAVE_DIM;
static const uint16_t WAVE_LID = Rgb(18, 44, 44); // parte "tagliata" dal filtro
static const uint16_t REGION   = boot::REGION;
static const uint16_t ORANGE   = boot::ORANGE;
static const uint16_t TEXT     = Rgb(222, 226, 232);
static const uint16_t DIM      = boot::DIM;
static const uint16_t RED      = Rgb(240, 64, 64);
static const uint16_t GRAIN    = boot::GRAIN;
static const uint16_t SEL_TEXT = Rgb(16, 16, 16);
static const uint16_t BLUE     = Rgb(110, 160, 255);
static const uint16_t ECHO     = Rgb(120, 170, 255);
static const uint16_t LFO      = Rgb(190, 120, 255);
static const uint16_t ICE      = Rgb(190, 240, 255);
static const uint16_t GLOW     = Rgb(40, 62, 86);
static const uint16_t WHITE    = Rgb(255, 255, 255);

// colori degli esagoni del riverbero
static const uint16_t kHexColors[6] = {Rgb(70, 210, 190), Rgb(255, 120, 30), Rgb(190, 120, 255),
                                       Rgb(255, 110, 170), Rgb(110, 190, 255), Rgb(170, 230, 90)};

struct Fonts
{
    const AAFont* bold;  // titolo
    const AAFont* text;  // testi normali
    const AAFont* small; // indicazioni piccole
};

template <class C>
static inline int Text(C& c, const AAFont* f, const char* s, int x, int y_base, uint16_t col, uint16_t bg)
{
    return aa::Text(c, f, s, x, y_base, col, bg);
}
static inline int Width(const AAFont* f, const char* s) { return aa::Width(f, s); }
template <class C>
static inline void TextRight(C& c, const AAFont* f, const char* s, int x_right, int y_base, uint16_t col, uint16_t bg)
{
    aa::Text(c, f, s, x_right - aa::Width(f, s), y_base, col, bg);
}
template <class C>
static inline void TextCenter(C& c, const AAFont* f, const char* s, int xc, int y_base, uint16_t col, uint16_t bg)
{
    aa::Text(c, f, s, xc - aa::Width(f, s) / 2, y_base, col, bg);
}

// "pillola" colorata con testo (HOLD, FREEZE, LFO)
template <class C>
static inline int Chip(C& c, const AAFont* f, const char* s, int x, int y, int h, uint16_t col, uint16_t bg)
{
    const int w = Width(f, s) + 10;
    c.rect(x, y, w, h, col);
    c.pixel(x, y, bg);
    c.pixel(x + w - 1, y, bg);
    c.pixel(x, y + h - 1, bg);
    c.pixel(x + w - 1, y + h - 1, bg);
    Text(c, f, s, x + 5, y + h - 4, SEL_TEXT, col);
    return x + w + 5;
}

// ===========================================================================
// Barra in alto
// ===========================================================================
template <class C>
static void DrawTopBar(C& c, const Fonts& f, const char* name, bool headphones, int volume,
                       int battery)
{
    c.clear(PANEL);
    Text(c, f.bold, "GRAINGO", 4, 14, ORANGE, PANEL);

    // a destra: uscita, volume e batteria in testo (come nelle versioni precedenti)
    char out[8], vol[8], bat[8];
    snprintf(out, sizeof(out), "%s", headphones ? "CUFFIE" : "SPK");
    snprintf(vol, sizeof(vol), "VOL%d", volume);
    snprintf(bat, sizeof(bat), "%d%%", battery);
    const int      gap = 6;
    const int      rw  = Width(f.small, out) + gap + Width(f.small, vol) + (battery >= 0 ? gap + Width(f.small, bat) : 0);
    const uint16_t rc  = volume == 0 ? RED : (headphones ? BLUE : DIM);
    int            rx  = 316 - rw;
    rx                 = Text(c, f.small, out, rx, 12, rc, PANEL) + gap;
    rx                 = Text(c, f.small, vol, rx, 12, rc, PANEL) + gap;
    if(battery >= 0)
        Text(c, f.small, bat, rx, 12, rc, PANEL);

    // nome del campione nello spazio che resta
    const int max_w = 316 - rw - 96 - 6;
    char      n[40];
    strncpy(n, name, sizeof(n) - 1);
    n[sizeof(n) - 1] = 0;
    while(strlen(n) > 1 && Width(f.text, n) > max_w)
        n[strlen(n) - 1] = 0;
    Text(c, f.text, n, 96, 13, TEXT, PANEL);
}

// ===========================================================================
// Casella di un parametro (160 x 14)
// ===========================================================================
template <class C>
static void DrawCell(C& c, const Fonts& f, const char* name, const char* value, bool selected,
                     bool lfo_moving)
{
    c.clear(selected ? ORANGE : BG);
    const uint16_t bg = selected ? ORANGE : BG;
    Text(c, f.text, name, 6, 10, selected ? SEL_TEXT : (lfo_moving ? LFO : DIM), bg);
    TextRight(c, f.text, value, 154, 10, selected ? SEL_TEXT : TEXT, bg);
}

// ===========================================================================
// Barra in basso
// ===========================================================================
template <class C>
static void DrawBottomBar(C& c, const Fonts& f, const char* toast, bool select_held, bool hold,
                          bool freeze, bool lfo_on)
{
    c.clear(PANEL);
    if(select_held)
    {
        Text(c, f.text, "<  >  scorri il file      ^  v  cambia file", 6, 14, ORANGE, PANEL);
        return;
    }
    if(toast && toast[0])
    {
        Text(c, f.text, toast, 6, 14, TEXT, PANEL);
        return;
    }
    int x = 4;
    if(hold)
        x = Chip(c, f.text, "HOLD", x, 3, 14, ORANGE, PANEL);
    if(freeze)
        x = Chip(c, f.text, "FREEZE", x, 3, 14, ICE, PANEL);
    if(lfo_on)
        x = Chip(c, f.text, "LFO", x, 3, 14, LFO, PANEL);
    if(x == 4)
        Text(c, f.small, "A suona  B freeze  START hold  SELECT+frecce  MENU", 6, 13, DIM, PANEL);
}

template <class C>
static void DrawProgress(C& c, const Fonts& f, const char* label, float frac)
{
    c.clear(PANEL);
    Text(c, f.text, label, 6, 14, TEXT, PANEL);
    const int x0 = 200, w = 112;
    c.rect(x0, 6, w, 8, DIM);
    c.rect(x0 + 1, 7, w - 2, 6, PANEL);
    c.rect(x0 + 1, 7, (int)((w - 2) * (frac < 0 ? 0 : (frac > 1 ? 1 : frac))), 6, ORANGE);
}

// ===========================================================================
// Elenco dei campioni
// ===========================================================================
template <class C>
static void DrawBrowserHeader(C& c, const Fonts& f, int nfiles) // 320 x 22
{
    c.clear(PANEL);
    Text(c, f.bold, "Campioni", 6, 16, ORANGE, PANEL);
    char t[24];
    snprintf(t, sizeof(t), "%d file", nfiles);
    TextRight(c, f.text, t, 314, 15, DIM, PANEL);
}
template <class C>
static void DrawBrowserRow(C& c, const Fonts& f, const char* name, bool selected) // 320 x 22
{
    c.clear(selected ? ORANGE : BG);
    if(name)
        Text(c, f.text, name, 8, 15, selected ? SEL_TEXT : TEXT, selected ? ORANGE : BG);
}
template <class C>
static void DrawBrowserFooter(C& c, const Fonts& f) // 320 x 20
{
    c.clear(PANEL);
    Text(c, f.small, "SU/GIU scegli    A carica    B o MENU indietro", 6, 13, DIM, PANEL);
}

// ===========================================================================
// Onda con grani ed effetti
// ===========================================================================
struct WaveView
{
    uint32_t      len = 0;
    float         dur_s = 0, playhead = 0, spray = 0;
    const int8_t* ov_min = nullptr; // 320 colonne, già in pixel (metà altezza)
    const int8_t* ov_max = nullptr;
    float         gpos[gg::kMaxGrains], gamp[gg::kMaxGrains], gsemi[gg::kMaxGrains];
    int8_t        gpan[gg::kMaxGrains];
    uint8_t       gflags[gg::kMaxGrains];
    uint32_t      gid[gg::kMaxGrains];
    float         reverb = 0, echo = 0, width = 0, cutoff = 1, lfo_rate = 0, lfo_depth = 0;
    float         peak_l = 0, peak_r = 0;
    bool          freeze = false, gate = false;
};

static inline void Capture(const gg::Engine& e, const int8_t* ov_min, const int8_t* ov_max, WaveView& v)
{
    v.len      = e.length;
    v.dur_s    = v.len / (float)gg::kSR;
    v.playhead = e.playhead_norm;
    v.spray    = e.p.spray;
    v.ov_min   = ov_min;
    v.ov_max   = ov_max;
    for(int k = 0; k < gg::kMaxGrains; k++)
    {
        v.gpos[k]   = e.view_pos[k];
        v.gamp[k]   = e.view_amp[k];
        v.gsemi[k]  = e.view_semi[k];
        v.gpan[k]   = e.view_pan[k];
        v.gflags[k] = e.view_flags[k];
        v.gid[k]    = e.view_id[k];
    }
    v.reverb    = e.p.reverb;
    v.echo      = e.p.echo;
    v.width     = e.p.width;
    v.cutoff    = e.cutoff_now;
    v.lfo_rate  = e.p.lfo_rate;
    v.lfo_depth = e.p.lfo_depth;
    v.peak_l    = e.peak_l;
    v.peak_r    = e.peak_r;
    v.freeze    = e.p.freeze;
    v.gate      = e.p.gate;
}

// Particelle che vivono tra un fotogramma e l'altro
struct Fx
{
    struct Hex // esagoni del riverbero
    {
        float    x, y, age, life, rmax, rot, spin;
        uint16_t col;
        bool     on;
    };
    struct Ghost // ripetizione dell'eco
    {
        float x, y, start, amp;
        bool  on;
    };
    Hex      hex[14];
    Ghost    ghost[96];
    uint32_t last_id[gg::kMaxGrains];
    uint32_t rng   = 0x51ED270Bu;
    uint32_t frame = 0;
    Fx() { memset(this, 0, sizeof(*this)), rng = 0x51ED270Bu; }
};

static inline float FxUni(uint32_t& s) { return boot::Uni(s); }

static inline int GrainY(const WaveView& v, int k)
{
    const int mid = kWaveH / 2;
    const int jit = (int)((v.gid[k] * 2654435761u) >> 26) % 37 - 18; // posizione verticale casuale
    return mid - (int)(v.gsemi[k] * 1.4f) + jit;
}

template <class C>
static void DrawWave(C& c, const Fonts& f, const WaveView& v, Fx& fx, float t, float dt)
{
    const int mid = kWaveH / 2;
    c.clear(BG);
    fx.frame++;

    if(v.len < (uint32_t)kWaveW || !v.ov_min)
    {
        TextCenter(c, f.text, "Buffer vuoto", kWaveW / 2, mid + 4, DIM, BG);
        return;
    }

    const float level = v.peak_l > v.peak_r ? v.peak_l : v.peak_r;
    const int   phx   = (int)(v.playhead * kWaveW);
    float       sw    = v.spray * gg::kSR / (float)v.len;
    if(sw > 0.5f)
        sw = 0.5f;
    const int rw = (int)(sw * kWaveW);

    // --- 1. nuovi grani: alone del riverbero e ripetizioni dell'eco ---
    for(int k = 0; k < gg::kMaxGrains; k++)
    {
        if(v.gpos[k] < 0.f || v.gid[k] == fx.last_id[k])
            continue;
        fx.last_id[k] = v.gid[k];
        const float x = v.gpos[k] * kWaveW;
        const float y = (float)GrainY(v, k);
        if(v.reverb > 0.05f && FxUni(fx.rng) < 0.06f + 0.22f * v.reverb)
            for(auto& h : fx.hex)
                if(!h.on)
                {
                    const float size = 4.f + 28.f * FxUni(fx.rng);       // dimensioni diverse
                    h.x    = x;
                    h.y    = y;
                    h.age  = 0.f;
                    h.life = (0.5f + 1.8f * v.reverb) * (0.6f + 0.8f * FxUni(fx.rng));
                    h.rmax = size * (0.4f + 0.6f * v.reverb);
                    h.rot  = FxUni(fx.rng) * 1.0472f;                    // 0..60 gradi
                    h.spin = (FxUni(fx.rng) * 2.f - 1.f) * 0.8f;          // rotazione lenta
                    h.col  = kHexColors[(int)(FxUni(fx.rng) * 6.f) % 6];
                    h.on   = true;
                    break;
                }
        if(v.echo > 0.05f && FxUni(fx.rng) < 0.7f)
        {
            const int reps = 1 + (int)(v.echo * 4.f);
            for(int r = 1; r <= reps; r++)
                for(auto& g : fx.ghost)
                    if(!g.on)
                    {
                        const float side = (r & 1) ? -1.f : 1.f; // ping-pong: su, giù, su...
                        g = {x + r * 4.f, y + side * (4.f + 3.f * r), t + r * (gg::kEchoLen / (float)gg::kSR),
                             v.echo * powf(0.55f, (float)(r - 1)), true};
                        break;
                    }
        }
    }

    // --- 2. foschia del riverbero intorno alla testina (respira col volume) ---
    if(v.reverb > 0.02f)
    {
        const int   hw  = 12 + (int)(v.reverb * 80.f);
        const float lvl = 0.35f + 0.65f * (level * 1.5f > 1.f ? 1.f : level * 1.5f);
        for(int dx = -hw; dx <= hw; dx++)
        {
            float a = 1.f - fabsf((float)dx) / hw;
            a       = a * a * v.reverb * lvl * 0.9f;
            if(a < 0.04f)
                continue;
            const int x = ((phx + dx) % kWaveW + kWaveW) % kWaveW;
            c.vline(x, 0, kWaveH, Lerp(BG, GLOW, a));
        }
    }

    // --- 3. zona dello spray e scintille al suo interno ---
    for(int x = phx - rw; x <= phx + rw; x++)
        c.vline((x % kWaveW + kWaveW) % kWaveW, 0, kWaveH, REGION);
    {
        uint32_t  s  = 0xA5A5A5u ^ (fx.frame * 2654435761u);
        const int nt = (int)(v.spray * (v.gate ? 50.f : 12.f));
        for(int i = 0; i < nt; i++)
        {
            const int x = ((phx + (int)((boot::Uni(s) * 2.f - 1.f) * (rw + 2))) % kWaveW + kWaveW) % kWaveW;
            const int y = (int)(boot::Uni(s) * kWaveH);
            c.pixel(x, y, Lerp(REGION, WAVE, 0.3f + 0.6f * boot::Uni(s)));
        }
    }

    // --- 4. forma d'onda: la parte sopra il filtro è più scura ---
    const int lid = 3 + (int)(v.cutoff * (mid - 4));
    for(int x = 0; x < kWaveW; x++)
    {
        int d = x - phx;
        if(d < 0)
            d = -d;
        if(d > kWaveW / 2)
            d = kWaveW - d;
        const bool     in   = d <= rw;
        const uint16_t cin  = in ? WAVE : WAVE_DIM;
        const uint16_t cout = in ? Lerp(WAVE_DIM, WAVE, 0.3f) : WAVE_LID;
        const int      hi = v.ov_max[x], lo = -v.ov_min[x];
        const int      hb = hi < lid ? hi : lid, lb = lo < lid ? lo : lid;
        if(hi > lid)
            c.vline(x, mid - hi, hi - lid, cout);
        c.vline(x, mid - hb, hb + lb + 1, cin);
        if(lo > lid)
            c.vline(x, mid + lid + 1, lo - lid, cout);
    }
    // linee del filtro che si muovono con l'LFO
    if(v.lfo_rate > 0.f)
    {
        const int off = (int)(t * 40.f) % 8;
        int       yt  = mid - lid - 1, yb = mid + lid + 1;
        if(yt < 12) // non coprire le scritte in alto
            yt = 12;
        if(yb > kWaveH - 1)
            yb = kWaveH - 1;
        for(int x = -off; x < kWaveW; x += 8)
        {
            c.hline(x, yt, 4, LFO);
            c.hline(x, yb, 4, LFO);
        }
    }

    // --- 5. ripetizioni dell'eco ---
    for(auto& g : fx.ghost)
    {
        if(!g.on)
            continue;
        const float a = t - g.start;
        if(a > 0.28f)
        {
            g.on = false;
            continue;
        }
        if(a < 0.f)
            continue;
        const float k = 1.f - a / 0.28f;
        const float b = k * g.amp * 1.8f;
        c.ring((int)g.x, (int)g.y, 2 + (int)((1.f - k) * 3.f), Lerp(BG, ECHO, b > 1.f ? 1.f : b));
    }

    // --- 6. esagoni del riverbero ---
    for(auto& h : fx.hex)
    {
        if(!h.on)
            continue;
        h.age += dt;
        if(h.age >= h.life)
        {
            h.on = false;
            continue;
        }
        const float    p   = h.age / h.life;
        const float    rr  = 2.f + h.rmax * boot::EaseOut(p);
        const float    rot = h.rot + h.spin * h.age;
        const uint16_t col = Lerp(BG, h.col, (1.f - p) * 0.9f);
        int            px = 0, py = 0;
        for(int i = 0; i <= 6; i++)
        {
            const float a  = rot + i * 1.0472f;
            const int   qx = (int)(h.x + rr * cosf(a)), qy = (int)(h.y + rr * sinf(a));
            if(i > 0)
                c.line(px, py, qx, qy, col);
            px = qx;
            py = qy;
        }
    }

    // --- 7. testina: arancione, ghiacciata in FREEZE ---
    if(v.freeze)
    {
        const float pulse = 0.5f + 0.5f * sinf(2.f * 3.14159f * 1.5f * t);
        c.vline(phx, 0, kWaveH, Lerp(ICE, WHITE, pulse));
        for(int y = 4, i = 0; y < kWaveH; y += 8, i++)
        {
            const int l = 2 + (int)(3.f * pulse) + (i & 1);
            c.hline(phx - l, y, 2 * l + 1, Lerp(BG, ICE, 0.45f + 0.5f * pulse));
        }
    }
    else
    {
        if(level > 0.2f)
        {
            const uint16_t g = Lerp(BG, ORANGE, (level - 0.2f) * 0.8f);
            c.vline(phx - 1, 0, kWaveH, g);
            c.vline(phx + 1, 0, kWaveH, g);
        }
        c.vline(phx, 0, kWaveH, ORANGE);
    }

    // --- 8. grani ---
    for(int k = 0; k < gg::kMaxGrains; k++)
    {
        if(v.gpos[k] < 0.f)
            continue;
        const int   x   = (int)(v.gpos[k] * kWaveW);
        const int   y   = GrainY(v, k);
        const float amp = v.gamp[k];
        const int   r   = 1 + (int)(amp * 3.f);
        // colore: i grani a sinistra tendono al blu, a destra all'arancio
        const float pan = v.gpan[k] * 0.01f;
        uint16_t    col = amp > 0.5f ? GRAIN : ORANGE;
        if(pan < 0.f)
            col = Lerp(col, BLUE, -pan * 0.7f);
        else
            col = Lerp(col, ORANGE, pan * 0.5f);
        if(v.gflags[k] & 2) // al contrario: scia verso destra (legge all'indietro)
            c.line(x + r, y, x + r + 4 + (int)(amp * 6.f), y, Lerp(BG, ORANGE, 0.55f));
        if(v.gflags[k] & 1) // shimmer: stellina
        {
            const int s = r + 2;
            c.hline(x - s, y, 2 * s + 1, WHITE);
            c.vline(x, y - s, 2 * s + 1, WHITE);
            c.circle(x, y, 1, WHITE);
        }
        else
            c.circle(x, y, r, col);
    }

    // --- 9. meter stereo ai bordi ---
    {
        const float pl = v.peak_l * 1.15f > 1.f ? 1.f : v.peak_l * 1.15f;
        const float pr = v.peak_r * 1.15f > 1.f ? 1.f : v.peak_r * 1.15f;
        const int   hl = (int)(pl * kWaveH), hr = (int)(pr * kWaveH);
        c.rect(0, 0, 3, kWaveH, Rgb(16, 20, 26));
        c.rect(kWaveW - 3, 0, 3, kWaveH, Rgb(16, 20, 26));
        c.rect(0, kWaveH - hl, 3, hl, pl > 0.8f ? ORANGE : WAVE);
        c.rect(kWaveW - 3, kWaveH - hr, 3, hr, pr > 0.8f ? ORANGE : WAVE);
    }

    // --- 10. scritte: tempo e LFO ---
    char tb[24];
    snprintf(tb, sizeof(tb), "%.1f / %.1f s", v.playhead * v.dur_s, v.dur_s);
    TextRight(c, f.small, tb, kWaveW - 6, 9, DIM, BG);
    if(v.lfo_rate > 0.f)
    {
        char lb[20];
        if(v.lfo_rate < 0.1f)
            snprintf(lb, sizeof(lb), "LFO %.2f Hz", v.lfo_rate);
        else
            snprintf(lb, sizeof(lb), "LFO %.1f Hz", v.lfo_rate);
        const int xe = Text(c, f.small, lb, 6, 9, LFO, BG);
        // piccola sinusoide che scorre alla velocità dell'LFO
        for(int i = 0; i < 18; i++)
        {
            const float ph = (i / 18.f) * 2.f * 3.14159f - t * v.lfo_rate * 2.f * 3.14159f;
            c.pixel(xe + 4 + i, 5 + (int)(sinf(ph) * 3.f), LFO);
        }
    }
}

} // namespace ui
