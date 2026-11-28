// wav.h — lettura di file WAV con ricampionamento a 32 kHz mono
//
// Template sul tipo di file: funziona con File di Arduino (SD) e, nei test,
// con un piccolo adattatore su FILE*. Il tipo F deve offrire:
//   int read(uint8_t* buf, size_t n); int available(); size_t position(); bool seek(uint32_t pos);

#pragma once
#include <stdint.h>
#include <string.h>

namespace wav
{

struct Info
{
    uint16_t format     = 0; // 1 = PCM intero, 3 = float
    uint16_t channels   = 0;
    uint16_t bits       = 0;
    uint32_t rate       = 0;
    uint32_t data_size  = 0; // byte di audio
    uint32_t frames     = 0;
};

// Legge l'intestazione e lascia il file all'inizio dei dati audio.
// Restituisce nullptr se va tutto bene, altrimenti il messaggio d'errore.
template <class F>
const char* ParseHeader(F& f, Info& info)
{
    uint8_t  id[4];
    uint32_t sz = 0;
    auto     rd32 = [&](uint32_t& v) { return f.read((uint8_t*)&v, 4) == 4; };
    auto     rd16 = [&](uint16_t& v) { return f.read((uint8_t*)&v, 2) == 2; };

    if(f.read(id, 4) != 4 || memcmp(id, "RIFF", 4) != 0 || !rd32(sz) || f.read(id, 4) != 4
       || memcmp(id, "WAVE", 4) != 0)
        return "Non e' un file WAV";

    bool have_fmt = false, have_data = false;
    while(f.available() >= 8)
    {
        if(f.read(id, 4) != 4 || !rd32(sz))
            break;
        const uint32_t next = (uint32_t)f.position() + sz + (sz & 1);
        if(memcmp(id, "fmt ", 4) == 0)
        {
            uint32_t byte_rate;
            uint16_t align;
            rd16(info.format);
            rd16(info.channels);
            rd32(info.rate);
            rd32(byte_rate);
            rd16(align);
            rd16(info.bits);
            if(info.format == 0xFFFE && sz >= 26) // WAVE_FORMAT_EXTENSIBLE
            {
                uint16_t cb, valid;
                uint32_t mask;
                rd16(cb);
                rd16(valid);
                rd32(mask);
                rd16(info.format); // primi 2 byte del GUID = formato reale
            }
            have_fmt = true;
        }
        else if(memcmp(id, "data", 4) == 0)
        {
            info.data_size = sz;
            have_data      = true;
            break; // il cursore è sui dati
        }
        f.seek(next);
    }
    if(!have_fmt || !have_data)
        return "WAV incompleto";

    const bool pcm_ok = info.format == 1
                        && (info.bits == 8 || info.bits == 16 || info.bits == 24 || info.bits == 32);
    const bool float_ok = info.format == 3 && info.bits == 32;
    if(!(pcm_ok || float_ok))
        return "Formato WAV non supportato";
    if(info.channels < 1 || info.rate < 4000 || info.rate > 192000)
        return "Formato WAV non supportato";
    info.frames = info.data_size / (info.channels * (info.bits / 8));
    return nullptr;
}

// Legge i dati, mixa in mono (primi 2 canali) e ricampiona linearmente a out_rate.
// progress(frazione) viene chiamata ogni tanto. Restituisce i campioni scritti.
template <class F, class P>
uint32_t ReadResampled(F& f, const Info& info, int16_t* out, uint32_t cap, uint32_t out_rate, P progress)
{
    static uint8_t io[4096];
    const uint32_t bps         = info.bits / 8;
    const uint32_t frame_bytes = bps * info.channels;
    const uint32_t io_frames   = sizeof(io) / frame_bytes;
    const int      nch         = info.channels >= 2 ? 2 : 1;
    uint32_t       frames_left = info.frames;
    uint32_t       io_pos = 0, io_have = 0;

    auto next_frame = [&](float& o) -> bool {
        if(io_pos >= io_have)
        {
            if(frames_left == 0)
                return false;
            const uint32_t want = frames_left < io_frames ? frames_left : io_frames;
            const int      got  = f.read(io, want * frame_bytes);
            if(got <= 0)
                return false;
            io_have = (uint32_t)got / frame_bytes;
            io_pos  = 0;
            if(io_have == 0)
                return false;
            frames_left -= io_have;
        }
        const uint8_t* p   = io + io_pos * frame_bytes;
        float          acc = 0.f;
        for(int c = 0; c < nch; c++, p += bps)
        {
            float v;
            if(info.format == 3)
                memcpy(&v, p, 4);
            else if(info.bits == 8)
                v = (p[0] - 128) / 128.f;
            else if(info.bits == 16)
                v = (int16_t)(p[0] | (p[1] << 8)) / 32768.f;
            else if(info.bits == 24)
                v = (int32_t)(((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24))
                    / 2147483648.f;
            else
                v = (int32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24))
                    / 2147483648.f;
            acc += v;
        }
        o = acc / nch;
        io_pos++;
        return true;
    };

    const double step     = (double)info.rate / out_rate;
    const double expected = info.frames / step;
    uint32_t     n        = 0;
    float        s0 = 0.f, s1 = 0.f;
    double       t  = 0.0;
    bool         ok = next_frame(s0);
    if(ok && !next_frame(s1))
        s1 = s0; // file di un solo campione
    uint32_t last_prog = 0;
    while(ok && n < cap)
    {
        float v = s0 + (s1 - s0) * (float)t;
        if(v > 1.f)
            v = 1.f;
        if(v < -1.f)
            v = -1.f;
        out[n++] = (int16_t)(v * 32767.f);
        t += step;
        while(t >= 1.0 && ok)
        {
            t -= 1.0;
            s0 = s1;
            ok = next_frame(s1);
        }
        if(n - last_prog >= out_rate)
        {
            last_prog = n;
            float fr  = expected > 0 ? (float)(n / expected) : 0.f;
            progress(fr > 1.f ? 1.f : fr);
        }
    }
    return n;
}

} // namespace wav
