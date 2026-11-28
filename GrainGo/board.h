// board.h — pin e display della ODROID-GO (REV 0.1, 2018)
//
// Fonti: schema Hardkernel ODROID-GO_REV0.1_20180518 e sorgenti go-play.

#pragma once
#include <LovyanGFX.hpp>

// ---------------------------------------------------------------------------
// Tasti (attivi bassi)
// ---------------------------------------------------------------------------
static const int PIN_BTN_A      = 32;
static const int PIN_BTN_B      = 33;
static const int PIN_BTN_SELECT = 27;
static const int PIN_BTN_START  = 39; // solo ingresso, pull-up esterno
static const int PIN_BTN_MENU   = 13;
static const int PIN_BTN_VOLUME = 0;  // pull-up esterno (è anche il tasto BOOT)
static const int PIN_JOY_X      = 34; // croce direzionale, partitore resistivo su ADC
static const int PIN_JOY_Y      = 35;

// ---------------------------------------------------------------------------
// Altro
// ---------------------------------------------------------------------------
static const int PIN_LED     = 2;  // LED blu frontale
static const int PIN_BATTERY = 36; // tensione batteria / 2
static const int PIN_SD_CS   = 22;
static const int PIN_SPI_SCK = 18, PIN_SPI_MISO = 19, PIN_SPI_MOSI = 23;

// ---------------------------------------------------------------------------
// Audio: amplificatore PAM8304A
//   IN-  <- GPIO25 (DAC canale 0) — lo stesso pin comanda anche /SD (spegnimento)
//   IN+  <- GPIO26 (DAC canale 1)
// Quindi: GPIO25 resta fisso a metà scala (ampli acceso), il segnale va su GPIO26.
// ---------------------------------------------------------------------------
static const bool kSwapDacChannels = false; // metti true se l'audio "gracchia a scatti"

// ---------------------------------------------------------------------------
// Uscita cuffie: DAC I2S PCM5102A sul connettore a 10 pin P2
// (stessi collegamenti della mod "Ext DAC" supportata da Retro-Go)
//   P2-1 GND -> GND        P2-6 3V3  -> VIN
//   P2-3 IO12 -> LCK        P2-4 IO15 -> DIN       P2-5 IO4 -> BCK
//   SCK del modulo a GND
// ---------------------------------------------------------------------------
static const int PIN_I2S_BCK = 4;  // P2 pin 5
static const int PIN_I2S_LCK = 12; // P2 pin 3 (solo uscita, bufferizzato)
static const int PIN_I2S_DIN = 15; // P2 pin 4

// ---------------------------------------------------------------------------
// Display ILI9341 320x240 su SPI condiviso con la microSD
// ---------------------------------------------------------------------------
class LGFX : public lgfx::LGFX_Device
{
    lgfx::Panel_ILI9341 panel_;
    lgfx::Bus_SPI       bus_;
    lgfx::Light_PWM     light_;

  public:
    LGFX(void)
    {
        {
            auto cfg        = bus_.config();
            cfg.spi_host    = SPI3_HOST; // VSPI
            cfg.spi_mode    = 0;
            cfg.freq_write  = 40000000;
            cfg.freq_read   = 16000000;
            cfg.spi_3wire   = true;
            cfg.use_lock    = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk    = PIN_SPI_SCK;
            cfg.pin_mosi    = PIN_SPI_MOSI;
            cfg.pin_miso    = PIN_SPI_MISO;
            cfg.pin_dc      = 21;
            bus_.config(cfg);
            panel_.setBus(&bus_);
        }
        {
            auto cfg            = panel_.config();
            cfg.pin_cs          = 5;
            cfg.pin_rst         = -1;
            cfg.pin_busy        = -1;
            cfg.panel_width     = 240;
            cfg.panel_height    = 320;
            cfg.offset_x        = 0;
            cfg.offset_y        = 0;
            cfg.offset_rotation = 0;
            cfg.readable        = true;
            cfg.invert          = false;
            cfg.rgb_order       = false;
            cfg.dlen_16bit      = false;
            cfg.bus_shared      = true; // la microSD usa lo stesso bus
            panel_.config(cfg);
        }
        {
            auto cfg        = light_.config();
            cfg.pin_bl      = 14;
            cfg.invert      = false;
            cfg.freq        = 12000;
            cfg.pwm_channel = 7;
            light_.config(cfg);
            panel_.setLight(&light_);
        }
        setPanel(&panel_);
    }
};
