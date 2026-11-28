// params.h — tabella dei parametri di GrainGo (nomi, valori, formato)
// Condivisa tra firmware e anteprime al PC.

#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "engine.h"

namespace prm
{

// colonna sinistra: i grani — colonna destra: colore ed effetti (8 righe ciascuna)
enum Id
{
    P_POS = 0,
    P_SCAN,
    P_SIZE,
    P_DENS,
    P_PITCH,
    P_SPRAY,
    P_DETUNE,
    P_SHIM,
    P_REV,
    P_SHAPE,
    P_FILTER,
    P_LFO_RATE,
    P_LFO_DEPTH,
    P_ECHO,
    P_REVERB,
    P_WIDTH,
    P_COUNT
};

struct Def
{
    const char* name;
    int16_t     min, max, step, def;
};

// velocità dell'LFO del filtro (indice del parametro -> Hz)
static const float kLfoRates[] = {0.f, 0.05f, 0.1f, 0.2f, 0.3f, 0.5f, 0.75f, 1.f, 1.5f, 2.f, 3.f, 4.f, 6.f, 8.f};
static const int   kNumLfoRates = sizeof(kLfoRates) / sizeof(kLfoRates[0]);

static const Def kDefs[P_COUNT] = {
    {"Posizione", 0, 1000, 5, 300}, // 0.1 %
    {"Scan", -200, 200, 5, 10},     // %
    {"Grains", 10, 1000, 10, 120},  // ms (durata del grano)
    {"Densita", 1, 100, 1, 24},     // grani/s
    {"Pitch", -24, 24, 1, 0},       // semitoni
    {"Spray", 0, 100, 2, 15},       // %
    {"Detune", 0, 100, 5, 10},      // cent
    {"Shimmer", 0, 100, 5, 0},      // %
    {"Reverse", 0, 100, 5, 0},      // %
    {"Forma", 0, gg::kNumShapes - 1, 1, 0},
    {"Filtro", 0, 100, 2, 80},                  // %
    {"LFO Rate", 0, kNumLfoRates - 1, 1, 0},    // indice in kLfoRates
    {"LFO Depth", 0, 100, 5, 50},               // %
    {"Eco", 0, 100, 5, 25},                     // %
    {"Riverbero", 0, 100, 5, 30},               // %
    {"Stereo", 0, 100, 5, 60},                  // %
};

// Applica il valore al motore
static inline void Apply(gg::Engine& e, int id, int v)
{
    switch(id)
    {
        case P_POS: e.Seek(v / 1000.f); break;
        case P_SCAN: e.p.scan = v / 100.f; break;
        case P_SIZE: e.p.size_ms = (float)v; break;
        case P_DENS: e.p.density = (float)v; break;
        case P_PITCH: e.p.pitch = (float)v; break;
        case P_SPRAY: e.p.spray = v / 100.f; break;
        case P_DETUNE: e.p.detune = (float)v; break;
        case P_SHIM: e.p.shimmer = v / 100.f; break;
        case P_REV: e.p.reverse = v / 100.f; break;
        case P_SHAPE: e.p.shape = v; break;
        case P_FILTER: e.p.cutoff = v / 100.f; break;
        case P_LFO_RATE: e.p.lfo_rate = kLfoRates[v < 0 ? 0 : (v >= kNumLfoRates ? kNumLfoRates - 1 : v)]; break;
        case P_LFO_DEPTH: e.p.lfo_depth = v / 100.f; break;
        case P_ECHO: e.p.echo = v / 100.f; break;
        case P_REVERB: e.p.reverb = v / 100.f; break;
        case P_WIDTH: e.p.width = v / 100.f; break;
    }
}

// Testo del valore (la posizione mostra quella attuale della testina)
static inline void Format(int id, int v, float playhead, char* buf, size_t n)
{
    switch(id)
    {
        case P_POS:
            v = (int)(playhead * 1000.f + 0.5f);
            snprintf(buf, n, "%d.%d%%", v / 10, v % 10);
            break;
        case P_SCAN:
            if(v == 0)
                snprintf(buf, n, "fermo");
            else
                snprintf(buf, n, "%+d%%", v);
            break;
        case P_SIZE: snprintf(buf, n, "%d ms", v); break;
        case P_DENS: snprintf(buf, n, "%d/s", v); break;
        case P_PITCH: snprintf(buf, n, "%+d st", v); break;
        case P_DETUNE: snprintf(buf, n, "%d ct", v); break;
        case P_SHAPE: snprintf(buf, n, "%s", gg::kShapeNames[v]); break;
        case P_FILTER:
        {
            const float fc = 150.f * powf(14000.f / 150.f, v / 100.f);
            if(fc >= 1000.f)
                snprintf(buf, n, "%.1fk", fc / 1000.f);
            else
                snprintf(buf, n, "%d Hz", (int)fc);
        }
        break;
        case P_LFO_RATE:
        {
            const float r = kLfoRates[v];
            if(r <= 0.f)
                snprintf(buf, n, "off");
            else if(r < 0.1f)
                snprintf(buf, n, "%.2f Hz", r);
            else if(r < 1.f)
                snprintf(buf, n, "%.1f Hz", r);
            else
                snprintf(buf, n, "%g Hz", r);
        }
        break;
        default:
            if(v == 0 && (id == P_ECHO || id == P_REVERB))
                snprintf(buf, n, "off");
            else
                snprintf(buf, n, "%d%%", v);
            break;
    }
}

} // namespace prm
