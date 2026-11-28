// audio_hw.cpp — uscita audio della ODROID-GO
//
// Altoparlante: DAC interno a 8 bit in DMA (I2S0), modalità ALTER
//   byte pari    -> canale 0 = GPIO25 = IN- e /SD dell'ampli: fisso a 0x80 (0 = ampli spento)
//   byte dispari -> canale 1 = GPIO26 = IN+ : segnale audio (mono)
// Cuffie: DAC I2S esterno PCM5102A su I2S1, 16 bit stereo, stessi pin della mod
//   "Ext DAC" supportata da Retro-Go: BCK=IO4, LCK=IO12, DIN=IO15.
// Si usa una sola uscita alla volta: quella attiva dà il ritmo al task audio.

#pragma GCC optimize("O2") // il motore audio va compilato per la velocità

#include <Arduino.h>
#include <driver/dac_continuous.h>
#include <driver/i2s_std.h>

#include "audio_hw.h"
#include "board.h"

namespace audio_hw
{

static const int kBlock = 128; // 4 ms a 32 kHz

static gg::Engine*             s_engine       = nullptr;
static dac_continuous_handle_t s_dac          = nullptr;
static i2s_chan_handle_t       s_i2s          = nullptr;
static volatile int            s_volume_level = 3;
static volatile Output         s_out_req      = OUT_SPEAKER;
static volatile float          s_cpu          = 0.f;

static const float kVolumes[5] = {0.f, 0.3f, 0.55f, 0.78f, 1.f};

void SetVolumeLevel(int level)
{
    if(level < 0)
        level = 0;
    if(level > 4)
        level = 4;
    s_volume_level = level;
    if(s_engine)
        s_engine->p.volume = kVolumes[level];
}

void   SetOutput(Output out) { s_out_req = out; }
Output GetOutput() { return s_out_req; }
float  CpuLoad() { return s_cpu; }

static bool InitDac()
{
    dac_continuous_config_t cfg = {};
    cfg.chan_mask = DAC_CHANNEL_MASK_ALL;
    cfg.desc_num  = 8;    // il driver divide ogni blocco su 2 descrittori:
    cfg.buf_size  = 1024; // 8 descrittori = 4 blocchi in coda = 16 ms
    cfg.freq_hz   = gg::kSR;
    cfg.offset    = 0;
    cfg.clk_src   = DAC_DIGI_CLK_SRC_DEFAULT;
    cfg.chan_mode = DAC_CHANNEL_MODE_ALTER;
    if(dac_continuous_new_channels(&cfg, &s_dac) != ESP_OK)
        return false;
    return dac_continuous_enable(s_dac) == ESP_OK;
}

static bool InitI2s()
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    cc.dma_desc_num      = 6;
    cc.dma_frame_num     = kBlock; // 6 x 4 ms
    cc.auto_clear        = true;   // se non arrivano dati esce silenzio
    if(i2s_new_channel(&cc, &s_i2s, nullptr) != ESP_OK)
    {
        s_i2s = nullptr;
        return false;
    }
    i2s_std_config_t sc = {};
    sc.clk_cfg          = I2S_STD_CLK_DEFAULT_CONFIG(gg::kSR);
    sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    sc.gpio_cfg.mclk = I2S_GPIO_UNUSED; // il PCM5102A ricava il clock da BCK (SCK a GND)
    sc.gpio_cfg.bclk = (gpio_num_t)PIN_I2S_BCK;
    sc.gpio_cfg.ws   = (gpio_num_t)PIN_I2S_LCK;
    sc.gpio_cfg.dout = (gpio_num_t)PIN_I2S_DIN;
    sc.gpio_cfg.din  = I2S_GPIO_UNUSED;
    if(i2s_channel_init_std_mode(s_i2s, &sc) != ESP_OK)
    {
        i2s_del_channel(s_i2s);
        s_i2s = nullptr;
        return false;
    }
    return true;
}

static void AudioTask(void*)
{
    static float   left[kBlock], right[kBlock];
    static uint8_t dacbuf[kBlock * 2];
    static int16_t i2sbuf[kBlock * 2];
    const int      i_sd     = kSwapDacChannels ? 1 : 0;
    const int      i_sig    = kSwapDacChannels ? 0 : 1;
    const uint32_t block_us = kBlock * 1000000UL / gg::kSR;
    Output         cur      = OUT_SPEAKER;
    bool           i2s_on   = false;

    for(;;)
    {
        // --- cambio di uscita ---
        Output want = s_out_req;
        if(want == OUT_HEADPHONES && !s_i2s)
            want = OUT_SPEAKER;
        if(want != cur)
        {
            if(want == OUT_HEADPHONES)
            {
                // spegne l'ampli: GPIO25 e GPIO26 a zero, poi il DAC resta fermo così
                memset(dacbuf, 0, sizeof(dacbuf));
                for(int k = 0; k < 6; k++)
                    dac_continuous_write(s_dac, dacbuf, sizeof(dacbuf), nullptr, -1);
                if(!i2s_on && i2s_channel_enable(s_i2s) == ESP_OK)
                    i2s_on = true;
            }
            else if(i2s_on)
            {
                i2s_channel_disable(s_i2s);
                i2s_on = false;
            }
            cur = want;
        }

        const uint32_t t0 = micros();
        s_engine->Render(left, right, kBlock);
        const bool on = s_volume_level > 0;

        if(cur == OUT_SPEAKER)
        {
            for(int i = 0; i < kBlock; i++)
            {
                // mono: somma a potenza costante dei due canali
                float m = (left[i] + right[i]) * 0.7071f;
                if(m > 1.f)
                    m = 1.f;
                if(m < -1.f)
                    m = -1.f;
                int v = (int)(m * 127.f + 128.5f);
                if(v < 1)
                    v = 1;
                if(v > 255)
                    v = 255;
                dacbuf[2 * i + i_sd]  = on ? 0x80 : 0x00; // 0 = ampli spento
                dacbuf[2 * i + i_sig] = on ? (uint8_t)v : 0x00;
            }
            s_cpu = s_cpu * 0.95f + 0.05f * (float)(micros() - t0) / block_us;
            dac_continuous_write(s_dac, dacbuf, sizeof(dacbuf), nullptr, -1);
        }
        else
        {
            for(int i = 0; i < kBlock; i++)
            {
                i2sbuf[2 * i]     = (int16_t)(left[i] * 32767.f);
                i2sbuf[2 * i + 1] = (int16_t)(right[i] * 32767.f);
            }
            s_cpu       = s_cpu * 0.95f + 0.05f * (float)(micros() - t0) / block_us;
            size_t done = 0;
            i2s_channel_write(s_i2s, i2sbuf, sizeof(i2sbuf), &done, portMAX_DELAY);
        }
    }
}

bool Begin(gg::Engine* engine, Output out)
{
    s_engine  = engine;
    s_out_req = out;
    SetVolumeLevel(s_volume_level);
    if(!InitDac())
        return false;
    InitI2s(); // se fallisce si usa solo l'altoparlante
    xTaskCreatePinnedToCore(AudioTask, "audio", 6144, nullptr, configMAX_PRIORITIES - 2, nullptr, 0);
    return true;
}

} // namespace audio_hw
