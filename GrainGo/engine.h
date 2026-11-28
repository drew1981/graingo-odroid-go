// engine.h — motore granulare di GrainGo
//
// Indipendente dall'hardware: lo stesso codice gira sulla Odroid-GO e sul PC
// (per i test). Il campione è mono, 16 bit, 32 kHz; l'uscita è stereo.

#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace gg
{

static const int kSR        = 32000; // frequenza di campionamento
static const int kMaxBlock  = 256;   // campioni massimi per blocco
static const int kMaxGrains = 32;    // grani contemporanei
static const int kWinSize   = 512;   // risoluzione delle finestre
static const int kNumShapes = 4;
static const int kEchoLen   = 12000; // 375 ms di eco (per canale)
static const float kMakeup  = 1.26f; // guadagno d'uscita (1.26 = 4 dB sotto la versione precedente)

// Riverbero tipo Freeverb, tempi riscalati da 44,1 a 32 kHz
static const int kCombLen[8] = {810, 862, 927, 984, 1032, 1082, 1130, 1173};
static const int kAllpLen[4] = {403, 320, 247, 163};
static const int kSpread     = 17; // differenza tra canale sinistro e destro
static const int kReverbMem  = 2 * (810 + 862 + 927 + 984 + 1032 + 1082 + 1130 + 1173)
                              + 2 * (403 + 320 + 247 + 163) + 12 * kSpread; // campioni int16

static const char* const kShapeNames[kNumShapes]
    = {"Morbida", "Piatta", "Percuss.", "Swell"};

struct Rng
{
    uint32_t s = 0x2545F491u;
    inline uint32_t Next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    inline float Uni() { return (Next() >> 8) * (1.0f / 16777216.0f); } // 0..1
    inline float Bi() { return Uni() * 2.f - 1.f; }                      // -1..1
};

// Parametri scritti dall'interfaccia, letti dal motore audio
struct Params
{
    volatile float scan    = 0.10f; // velocità di scorrimento (1 = tempo reale)
    volatile float size_ms = 120.f; // durata del grano
    volatile float density = 24.f;  // grani al secondo
    volatile float pitch   = 0.f;   // semitoni
    volatile float spray   = 0.15f; // dispersione della posizione (0..1 = ±1 s)
    volatile float detune  = 10.f;  // variazione casuale in cent
    volatile float shimmer = 0.f;   // probabilità di un grano un'ottava sopra
    volatile float reverse = 0.f;   // probabilità di un grano al contrario
    volatile int   shape   = 0;     // forma della finestra
    volatile float cutoff  = 0.8f;  // filtro passa-basso 0..1
    volatile float echo    = 0.25f; // mandata dell'eco 0..1
    volatile float reverb  = 0.25f; // quantità (e dimensione) del riverbero 0..1
    volatile float width   = 0.6f;  // apertura stereo dei grani 0..1
    volatile float lfo_rate  = 0.f;  // LFO sul filtro, Hz (0 = spento)
    volatile float lfo_depth = 0.5f; // ampiezza dell'LFO 0..1
    volatile float volume  = 0.75f; // 0..1
    volatile bool  gate    = false; // genera grani
    volatile bool  freeze  = false; // blocca lo scorrimento
};

class Engine
{
  public:
    Params p;

    // --- buffer del campione (memoria esterna, non posseduta) ---
    int16_t*          buf      = nullptr;
    uint32_t          capacity = 0;
    volatile uint32_t length   = 0;

    // --- stato letto dall'interfaccia ---
    volatile float playhead_norm = 0.f;              // 0..1
    volatile float view_pos[kMaxGrains];             // 0..1, <0 = grano spento
    volatile float view_amp[kMaxGrains];             // 0..1
    volatile float view_semi[kMaxGrains];            // semitoni
    volatile uint32_t view_id[kMaxGrains];           // cambia a ogni nuovo grano
    volatile int8_t   view_pan[kMaxGrains];          // -100 (sx) .. +100 (dx)
    volatile uint8_t  view_flags[kMaxGrains];        // 1 = shimmer, 2 = reverse
    volatile int   active_grains = 0;
    volatile float out_peak      = 0.f;
    volatile float peak_l = 0.f, peak_r = 0.f;      // livelli d'uscita per i meter
    volatile float cutoff_now = 0.8f;                // filtro effettivo (con LFO) 0..1
    volatile uint32_t blocks     = 0; // blocchi calcolati (per sincronizzarsi)

    // echo_buf: 2 * kEchoLen float (o nullptr), reverb_mem: kReverbMem int16 (o nullptr)
    void Init(int16_t* sample_buf, uint32_t cap, float* echo_buf, int16_t* reverb_mem)
    {
        buf      = sample_buf;
        capacity = cap;
        length   = 0;
        echo_l_  = echo_buf;
        echo_r_  = echo_buf ? echo_buf + kEchoLen : nullptr;
        if(echo_buf)
            memset(echo_buf, 0, sizeof(float) * 2 * kEchoLen);
        if(reverb_mem)
        {
            memset(reverb_mem, 0, sizeof(int16_t) * kReverbMem);
            int16_t* m = reverb_mem;
            for(int i = 0; i < 8; i++)
            {
                comb_l_[i].Init(m, kCombLen[i]);
                m += kCombLen[i];
                comb_r_[i].Init(m, kCombLen[i] + kSpread);
                m += kCombLen[i] + kSpread;
            }
            for(int i = 0; i < 4; i++)
            {
                allp_l_[i].Init(m, kAllpLen[i]);
                m += kAllpLen[i];
                allp_r_[i].Init(m, kAllpLen[i] + kSpread);
                m += kAllpLen[i] + kSpread;
            }
            reverb_ok_ = true;
        }
        BuildWindows();
        for(int i = 0; i < kMaxGrains; i++)
        {
            g_[i].active  = false;
            view_pos[i]   = -1.f;
            view_id[i]    = 0;
            view_pan[i]   = 0;
            view_flags[i] = 0;
        }
    }

    // Richieste dall'interfaccia (eseguite all'inizio del blocco successivo)
    void Seek(float norm)
    {
        seek_to_  = norm;
        seek_req_ = true;
    }
    void KillAll() { kill_req_ = true; }

    // Ferma il motore per poter riscrivere il buffer (caricamento file).
    // Dopo Pause() aspettare almeno un blocco prima di toccare il buffer.
    void Pause()
    {
        paused_   = true;
        kill_req_ = true;
    }
    void Resume() { paused_ = false; }
    bool Paused() const { return paused_; }

    // Genera n campioni stereo (float -1..1)
    void Render(float* out_l, float* out_r, int n)
    {
        if(n > kMaxBlock)
            n = kMaxBlock;

        if(kill_req_)
        {
            kill_req_ = false;
            for(int i = 0; i < kMaxGrains; i++)
                g_[i].active = false;
        }

        const uint32_t len = paused_ ? 0 : length;

        // --- testina di lettura (aggiornata per blocco, in double) ---
        if(seek_req_)
        {
            seek_req_ = false;
            ph_       = (double)seek_to_ * (double)len;
        }
        if(len > 0)
        {
            if(!p.freeze)
                ph_ += (double)p.scan * n;
            while(ph_ >= len)
                ph_ -= len;
            while(ph_ < 0)
                ph_ += len;
            playhead_norm = (float)(ph_ / len);
        }

        // --- parametri del blocco ---
        float size_ms = p.size_ms;
        if(size_ms < 5.f)
            size_ms = 5.f;
        float density = p.density;
        if(density < 0.5f)
            density = 0.5f;
        const float size_s   = size_ms * 0.001f;
        const float glen     = size_s * kSR;
        const float interval = kSR / density;
        float       overlap  = density * size_s;
        if(overlap > kMaxGrains)
            overlap = kMaxGrains;
        const float norm = 1.f / sqrtf(overlap < 1.f ? 1.f : overlap);

        float acc_l[kMaxBlock], acc_r[kMaxBlock];
        for(int i = 0; i < n; i++)
            acc_l[i] = acc_r[i] = 0.f;

        // --- nuovi grani ---
        if(p.gate && len >= 1024)
        {
            while(to_next_ < n)
            {
                int off = (int)to_next_;
                if(off < 0)
                    off = 0;
                Spawn(off, len, glen, norm);
                to_next_ += interval * (0.75f + 0.5f * rng_.Uni());
            }
            to_next_ -= n;
        }
        else
        {
            to_next_ = 0.f; // il primo grano parte subito quando premi
        }

        // --- grani attivi ---
        int active = 0;
        if(len > 1)
        {
            for(int k = 0; k < kMaxGrains; k++)
            {
                Grain& g = g_[k];
                if(!g.active)
                {
                    view_pos[k] = -1.f;
                    continue;
                }
                const float* win = win_[g.shape];
                int32_t      idx = g.idx;
                float        fr  = g.frac;
                float        ph  = g.phase;
                const float  inc = g.inc;
                const float  amp_l = g.amp * g.pan_l * (1.f / 32768.f);
                const float  amp_r = g.amp * g.pan_r * (1.f / 32768.f);
                float        w   = 0.f;
                int          i   = g.start;
                g.start          = 0;
                for(; i < n; i++)
                {
                    if(ph >= 1.f)
                    {
                        g.active = false;
                        break;
                    }
                    w                = win[(int)(ph * (kWinSize - 1))];
                    const int32_t i1 = (idx + 1 < (int32_t)len) ? idx + 1 : 0;
                    const float   s0 = buf[idx];
                    const float   s1 = buf[i1];
                    const float   v  = (s0 + (s1 - s0) * fr) * w;
                    acc_l[i] += v * amp_l;
                    acc_r[i] += v * amp_r;
                    // avanzamento (floor senza floorf)
                    fr += inc;
                    int step = (int)fr;
                    if(fr < step)
                        step--;
                    fr -= step;
                    idx += step;
                    if(idx >= (int32_t)len)
                        idx -= len;
                    else if(idx < 0)
                        idx += len;
                    ph += g.phase_inc;
                }
                g.idx   = idx;
                g.frac  = fr;
                g.phase = ph;
                if(g.active)
                {
                    active++;
                    view_pos[k]   = (float)idx / (float)len;
                    view_amp[k]   = w;
                    view_semi[k]  = g.semis;
                    view_id[k]    = g.id;
                    view_pan[k]   = g.pan_view;
                    view_flags[k] = g.flags;
                }
                else
                    view_pos[k] = -1.f;
            }
        }
        else
        {
            for(int k = 0; k < kMaxGrains; k++)
            {
                g_[k].active = false;
                view_pos[k]  = -1.f;
            }
        }
        active_grains = active;

        // --- filtro passa-basso (SVF TPT) ---
        float cut = p.cutoff;
        if(p.lfo_rate > 0.f)
        {
            lfo_ph_ += p.lfo_rate * n / kSR;
            if(lfo_ph_ >= 1.f)
                lfo_ph_ -= 1.f;
            cut += p.lfo_depth * 0.5f * sinf(2.f * (float)M_PI * lfo_ph_);
            if(cut < 0.f)
                cut = 0.f;
            if(cut > 1.f)
                cut = 1.f;
        }
        cutoff_now = cut;
        if(fabsf(cut - last_cut_) > 0.0005f)
        {
            last_cut_ = cut;
            float fc  = 150.f * powf(14000.f / 150.f, cut);
            if(fc > 0.44f * kSR)
                fc = 0.44f * kSR;
            const float g = tanf((float)M_PI * fc / kSR);
            const float k = 1.4142f; // Q = 0.707
            a1_           = 1.f / (1.f + g * (g + k));
            a2_           = g * a1_;
            a3_           = g * a2_;
        }

        // --- riverbero: quantità e dimensione con un solo controllo ---
        const float rv     = reverb_ok_ ? p.reverb : 0.f;
        const float rv_fb  = 0.78f + 0.18f * rv;  // lunghezza della coda
        const float rv_wet = rv * 1.1f;

        // --- filtro, eco ping-pong, riverbero, volume, limitatore ---
        const float mix  = p.echo * 0.8f;
        const float vol  = p.volume;
        float       peak = out_peak * 0.97f;
        float       pkl = peak_l * 0.93f, pkr = peak_r * 0.93f;
        for(int i = 0; i < n; i++)
        {
            // filtro (stessi coefficienti, stato separato per canale)
            float yl, yr;
            {
                const float v3 = acc_l[i] - ic2_l_;
                const float v1 = a1_ * ic1_l_ + a2_ * v3;
                const float v2 = ic2_l_ + a2_ * ic1_l_ + a3_ * v3;
                ic1_l_         = 2.f * v1 - ic1_l_;
                ic2_l_         = 2.f * v2 - ic2_l_;
                yl             = v2;
            }
            {
                const float v3 = acc_r[i] - ic2_r_;
                const float v1 = a1_ * ic1_r_ + a2_ * v3;
                const float v2 = ic2_r_ + a2_ * ic1_r_ + a3_ * v3;
                ic1_r_         = 2.f * v1 - ic1_r_;
                ic2_r_         = 2.f * v2 - ic2_r_;
                yr             = v2;
            }

            // eco ping-pong con ripetizioni smorzate
            if(echo_l_)
            {
                const float dl = echo_l_[echo_pos_];
                const float dr = echo_r_[echo_pos_];
                damp_l_ += 0.35f * (dl - damp_l_);
                damp_r_ += 0.35f * (dr - damp_r_);
                echo_l_[echo_pos_] = 0.5f * (yl + yr) + damp_r_ * 0.5f;
                echo_r_[echo_pos_] = damp_l_ * 0.5f;
                if(++echo_pos_ >= kEchoLen)
                    echo_pos_ = 0;
                yl += dl * mix;
                yr += dr * mix;
            }

            // riverbero stereo
            if(rv > 0.001f)
            {
                const float in = (yl + yr) * 0.015f;
                float       wl = 0.f, wr = 0.f;
                for(int c = 0; c < 8; c++)
                {
                    wl += comb_l_[c].Process(in, rv_fb);
                    wr += comb_r_[c].Process(in, rv_fb);
                }
                for(int c = 0; c < 4; c++)
                {
                    wl = allp_l_[c].Process(wl);
                    wr = allp_r_[c].Process(wr);
                }
                yl += wl * rv_wet;
                yr += wr * rv_wet;
            }

            // guadagno + limitatore di picco collegato sui due canali
            yl *= kMakeup * vol;
            yr *= kMakeup * vol;
            const float ay = fabsf(yl) > fabsf(yr) ? fabsf(yl) : fabsf(yr);
            if(ay > lim_env_)
                lim_env_ = ay;
            else
                lim_env_ += (ay - lim_env_) * 0.0002f; // rilascio ~150 ms
            if(lim_env_ > 0.85f)
            {
                const float g = 0.85f / lim_env_;
                yl *= g;
                yr *= g;
            }
            yl = SoftClip(yl);
            yr = SoftClip(yr);
            const float a = fabsf(yl) > fabsf(yr) ? fabsf(yl) : fabsf(yr);
            if(a > peak)
                peak = a;
            if(fabsf(yl) > pkl)
                pkl = fabsf(yl);
            if(fabsf(yr) > pkr)
                pkr = fabsf(yr);
            out_l[i] = yl;
            out_r[i] = yr;
        }
        peak_l = pkl;
        peak_r = pkr;
        out_peak = peak;
        blocks   = blocks + 1;
    }

    // Normalizza il buffer al picco indicato (0..1)
    static void Normalize(int16_t* b, uint32_t len, float target = 0.9f)
    {
        int32_t pk = 1;
        for(uint32_t i = 0; i < len; i++)
        {
            int32_t a = b[i] < 0 ? -b[i] : b[i];
            if(a > pk)
                pk = a;
        }
        const float g = target * 32767.f / pk;
        if(g > 0.98f && g < 1.02f)
            return;
        for(uint32_t i = 0; i < len; i++)
        {
            float v = b[i] * g;
            if(v > 32767.f)
                v = 32767.f;
            if(v < -32768.f)
                v = -32768.f;
            b[i] = (int16_t)v;
        }
    }

    // Suono dimostrativo: pad Fmaj9 -> Dm9, campanelle pentatoniche, vento.
    // Restituisce il numero di campioni scritti.
    static uint32_t GenerateDemo(int16_t* b, uint32_t cap)
    {
        const uint32_t len = cap < (uint32_t)(8 * kSR) ? cap : (uint32_t)(8 * kSR);
        static const int kTab = 1024;
        static float     sine[kTab];
        for(int i = 0; i < kTab; i++)
            sine[i] = sinf(2.f * (float)M_PI * i / kTab);

        const int chordA[5] = {41, 48, 57, 64, 67}; // F2 C3 A3 E4 G4
        const int chordB[5] = {38, 45, 53, 60, 64}; // D2 A2 F3 C4 E4
        const int bells[6]  = {77, 79, 81, 84, 86, 89};

        float freq[2][5];
        for(int v = 0; v < 5; v++)
        {
            const float d = 1.f + 0.0015f * (v - 2); // leggero detune tra le voci
            freq[0][v]    = 440.f * powf(2.f, (chordA[v] - 69) / 12.f) * d;
            freq[1][v]    = 440.f * powf(2.f, (chordB[v] - 69) / 12.f) * d;
        }

        float    ph[5][2][4] = {};
        float    bph1 = 0, bph2 = 0, bf = 0, benv = 0;
        float    wind = 0;
        Rng      rng;
        uint32_t next_bell = kSR / 2;

        for(uint32_t n = 0; n < len; n++)
        {
            const float t = (float)n / kSR;
            // crossfade tra gli accordi intorno ai 4 s
            float xa = 1.f - (t - 3.75f) / 0.5f;
            if(xa > 1.f)
                xa = 1.f;
            if(xa < 0.f)
                xa = 0.f;
            float env = t < 1.2f ? t / 1.2f : 1.f;
            if(t > len / (float)kSR - 0.6f)
                env *= (len / (float)kSR - t) / 0.6f;
            if(env < 0.f)
                env = 0.f;

            float pad = 0.f;
            for(int v = 0; v < 5; v++)
            {
                for(int c = 0; c < 2; c++)
                {
                    const float gain = (c == 0) ? xa : 1.f - xa;
                    if(gain <= 0.f)
                        continue;
                    const float f    = freq[c][v];
                    const float trem = 0.75f + 0.25f * sine[(int)((t * (0.2f + 0.07f * v)) * kTab) & (kTab - 1)];
                    float       s    = 0.f;
                    for(int h = 0; h < 4; h++)
                    {
                        ph[v][c][h] += f * (h + 1) / kSR;
                        if(ph[v][c][h] >= 1.f)
                            ph[v][c][h] -= 1.f;
                        s += sine[(int)(ph[v][c][h] * kTab) & (kTab - 1)] / (h + 1);
                    }
                    pad += s * gain * trem;
                }
            }
            pad *= 0.12f * env;

            // campanelle
            if(n >= next_bell)
            {
                bf        = 440.f * powf(2.f, (bells[rng.Next() % 6] - 69) / 12.f);
                benv      = 0.35f + 0.25f * rng.Uni();
                next_bell = n + kSR * 3 / 8 * (1 + (rng.Next() % 2));
            }
            bph1 += bf / kSR;
            bph2 += bf * 2.76f / kSR;
            if(bph1 >= 1.f)
                bph1 -= 1.f;
            if(bph2 >= 1.f)
                bph2 -= 1.f;
            const float bell = (sine[(int)(bph1 * kTab) & (kTab - 1)]
                                + 0.4f * sine[(int)(bph2 * kTab) & (kTab - 1)])
                               * benv;
            benv *= 0.99985f;

            // vento
            wind += (0.02f + 0.03f * (0.5f + 0.5f * sine[(int)(t * 0.15f * kTab) & (kTab - 1)]))
                    * (rng.Bi() - wind);

            float s = pad + bell * 0.5f * env + wind * 0.6f * env;
            if(s > 1.f)
                s = 1.f;
            if(s < -1.f)
                s = -1.f;
            b[n] = (int16_t)(s * 32767.f);
        }
        Normalize(b, len, 0.9f);
        return len;
    }

  private:
    struct Grain
    {
        bool    active = false;
        int32_t idx    = 0;
        float   frac   = 0.f;
        float   inc    = 1.f;
        float   phase  = 0.f;
        float   phase_inc = 0.f;
        float   amp    = 0.f;
        float   semis  = 0.f;
        float   pan_l  = 0.7071f;
        float   pan_r  = 0.7071f;
        int8_t  pan_view = 0;
        uint8_t flags  = 0;
        uint32_t id    = 0;
        uint8_t shape  = 0;
        int     start  = 0;
    };

    void Spawn(int off, uint32_t len, float glen, float norm)
    {
        int slot = -1;
        for(int k = 0; k < kMaxGrains; k++)
            if(!g_[k].active)
            {
                slot = k;
                break;
            }
        if(slot < 0)
            return; // tutti occupati: salta il grano

        Grain&      g     = g_[slot];
        const float range = p.spray * kSR; // fino a ±1 s
        double      start = ph_ + (double)(rng_.Bi() * range);
        while(start >= len)
            start -= len;
        while(start < 0)
            start += len;

        float semis = p.pitch + rng_.Bi() * p.detune * 0.01f;
        if(p.shimmer > 0.f && rng_.Uni() < p.shimmer)
            semis += 12.f;
        const float ratio = powf(2.f, semis / 12.f);
        const bool  rev   = p.reverse > 0.f && rng_.Uni() < p.reverse;

        g.idx       = (int32_t)start;
        g.frac      = (float)(start - g.idx);
        g.inc       = rev ? -ratio : ratio;
        g.phase     = 0.f;
        g.phase_inc = 1.f / (glen < 32.f ? 32.f : glen);
        g.amp       = norm;
        g.semis     = semis;
        // posizione stereo casuale, a potenza costante
        const float pan = rng_.Bi() * p.width;               // -1..1
        const float th  = (pan + 1.f) * 0.25f * (float)M_PI; // 0..pi/2
        g.pan_l         = cosf(th);
        g.pan_r         = sinf(th);
        g.pan_view      = (int8_t)(pan * 100.f);
        g.flags         = (uint8_t)((semis - p.pitch > 6.f ? 1 : 0) | (rev ? 2 : 0));
        g.id            = ++spawn_count_;
        int sh      = p.shape;
        g.shape     = (uint8_t)(sh < 0 ? 0 : (sh >= kNumShapes ? kNumShapes - 1 : sh));
        g.start     = off;
        g.active    = true;
    }

    void BuildWindows()
    {
        for(int i = 0; i < kWinSize; i++)
        {
            const float t = (float)i / (kWinSize - 1);
            // 0: Hann
            win_[0][i] = 0.5f - 0.5f * cosf(2.f * (float)M_PI * t);
            // 1: Tukey (piatta con rampe del 15%)
            const float r = 0.15f;
            float       w = 1.f;
            if(t < r)
                w = 0.5f - 0.5f * cosf((float)M_PI * t / r);
            else if(t > 1.f - r)
                w = 0.5f - 0.5f * cosf((float)M_PI * (1.f - t) / r);
            win_[1][i] = w;
            // 2: percussiva (attacco 2%, decadimento esponenziale)
            float pc = (t < 0.02f) ? t / 0.02f : expf(-5.f * (t - 0.02f) / 0.98f) * (1.f - t) / 0.98f;
            win_[2][i] = pc;
        }
        // 3: swell = percussiva al contrario
        for(int i = 0; i < kWinSize; i++)
            win_[3][i] = win_[2][kWinSize - 1 - i];
        // le estremità a zero (niente click)
        for(int s = 0; s < kNumShapes; s++)
        {
            win_[s][0]            = 0.f;
            win_[s][kWinSize - 1] = 0.f;
        }
    }

    Grain  g_[kMaxGrains];
    float  win_[kNumShapes][kWinSize];
    Rng    rng_;
    double ph_       = 0.0;
    float  lfo_ph_   = 0.f;
    uint32_t spawn_count_ = 0;
    float  to_next_  = 0.f;

    volatile bool  seek_req_ = false;
    volatile float seek_to_  = 0.f;
    volatile bool  kill_req_ = false;
    volatile bool  paused_   = false;

    static inline float SoftClip(float y)
    {
        if(y > 1.f)
            y = 1.f;
        else if(y < -1.f)
            y = -1.f;
        return 1.5f * y - 0.5f * y * y * y;
    }

    // Filtri del riverbero, memoria int16 (metà RAM, niente denormali)
    static constexpr float kRvScale = 8192.f, kRvInv = 1.f / 8192.f;
    static inline int16_t Rv16(float v)
    {
        v *= kRvScale;
        if(v > 32767.f)
            v = 32767.f;
        if(v < -32768.f)
            v = -32768.f;
        return (int16_t)v;
    }
    struct Comb
    {
        int16_t* b = nullptr;
        int      len = 1, idx = 0;
        float    store = 0.f;
        void     Init(int16_t* m, int l)
        {
            b   = m;
            len = l;
            idx = 0;
        }
        inline float Process(float in, float fb)
        {
            const float out = b[idx] * kRvInv;
            store           = out * 0.75f + store * 0.25f; // smorzamento delle alte
            b[idx]          = Rv16(in + store * fb);
            if(++idx >= len)
                idx = 0;
            return out;
        }
    };
    struct Allpass
    {
        int16_t* b = nullptr;
        int      len = 1, idx = 0;
        void     Init(int16_t* m, int l)
        {
            b   = m;
            len = l;
            idx = 0;
        }
        inline float Process(float in)
        {
            const float bo = b[idx] * kRvInv;
            b[idx]         = Rv16(in + bo * 0.5f);
            if(++idx >= len)
                idx = 0;
            return bo - in;
        }
    };
    Comb    comb_l_[8], comb_r_[8];
    Allpass allp_l_[4], allp_r_[4];
    bool    reverb_ok_ = false;

    // filtro
    float last_cut_ = -1.f, a1_ = 0.f, a2_ = 0.f, a3_ = 0.f;
    float ic1_l_ = 0.f, ic2_l_ = 0.f, ic1_r_ = 0.f, ic2_r_ = 0.f;
    // eco
    float* echo_l_   = nullptr;
    float* echo_r_   = nullptr;
    int    echo_pos_ = 0;
    float  damp_l_ = 0.f, damp_r_ = 0.f;
    float  lim_env_  = 0.f;
};

} // namespace gg
