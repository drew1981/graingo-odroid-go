// app.cpp — interfaccia, tasti, microSD e impostazioni di GrainGo
//
// Il disegno vero e proprio è in ui_draw.h e boot_anim.h (stesso codice delle
// anteprime al PC); qui c'è solo la logica e il collegamento agli sprite.

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <vector>

#include "app.h"
#include "audio_hw.h"
#include "board.h"
#include "boot_anim.h"
#include "engine.h"
#include "params.h"
#include "src/fonts/Exo2_bold.h"
#include "src/fonts/Exo2_small.h"
#include "src/fonts/Exo2_sub.h"
#include "src/fonts/Exo2_text.h"
#include "ui_draw.h"
#include "wav.h"

using namespace gg;
using namespace prm;

// ===========================================================================
// Oggetti globali
// ===========================================================================
static LGFX        lcd;
static LGFX_Sprite spr_wave(&lcd);
static LGFX_Sprite spr_cell(&lcd);
static LGFX_Sprite spr_top(&lcd); // riga in alto
static LGFX_Sprite spr_bot(&lcd); // riga in basso
static LGFX_Sprite spr_row(&lcd); // righe dell'elenco campioni
static Engine      engine;
static Preferences prefs;
static ui::Fx      fx;

static const ui::Fonts kFonts = {&Exo2_bold, &Exo2_text, &Exo2_small};

static bool sd_ok           = false;
static char sample_name[40] = "Demo";

// Tela per ui_draw.h / boot_anim.h sopra uno sprite LovyanGFX
struct SprCanvas
{
    LGFX_Sprite* s;
    int          y0 = 0; // per disegnare un'area più alta dello sprite a strisce
    void         clear(uint16_t c) { s->fillScreen(c); }
    void         pixel(int x, int y, uint16_t c) { s->drawPixel(x, y - y0, c); }
    void         hline(int x, int y, int w, uint16_t c) { s->drawFastHLine(x, y - y0, w, c); }
    void         vline(int x, int y, int h, uint16_t c) { s->drawFastVLine(x, y - y0, h, c); }
    void         rect(int x, int y, int w, int h, uint16_t c) { s->fillRect(x, y - y0, w, h, c); }
    void         circle(int x, int y, int r, uint16_t c) { s->fillCircle(x, y - y0, r, c); }
    void         ring(int x, int y, int r, uint16_t c) { s->drawCircle(x, y - y0, r, c); }
    void         line(int x0, int ya, int x1, int yb, uint16_t c) { s->drawLine(x0, ya - y0, x1, yb - y0, c); }
};

// ===========================================================================
// Parametri
// ===========================================================================
static int16_t          pv[P_COUNT];
static int              sel_param    = P_SIZE;
static int              volume_level = 3;
static audio_hw::Output output       = audio_hw::OUT_SPEAKER;
static bool             hold         = false;
static bool             freeze       = false;

static bool LfoOn() { return pv[P_LFO_RATE] > 0; }

// Passo variabile per la durata del grano
static int StepFor(int id, int dir, bool coarse)
{
    int step = kDefs[id].step;
    if(id == P_SIZE)
    {
        const int v = pv[id];
        step = (v < 100 || (v == 100 && dir < 0)) ? 5 : (v < 300 || (v == 300 && dir < 0)) ? 10 : 50;
    }
    if(coarse && kDefs[id].max - kDefs[id].min > 20)
        step *= 5;
    return step * dir;
}

static bool cells_dirty[P_COUNT];
static bool top_dirty = true, bar_dirty = true;

static void ChangeParam(int id, int dir, bool coarse)
{
    const Def& d = kDefs[id];
    int        v = pv[id];
    if(id == P_POS) // la posizione si muove da sola: parti da quella attuale
        v = (int)(engine.playhead_norm * 1000.f + 0.5f);
    v += StepFor(id, dir, coarse);
    if(id == P_POS)
    {
        while(v < 0) // la posizione gira in tondo
            v += 1000;
        while(v > 1000)
            v -= 1000;
    }
    if(v < d.min)
        v = d.min;
    if(v > d.max)
        v = d.max;
    const bool lfo_before = LfoOn();
    pv[id]                = (int16_t)v;
    Apply(engine, id, v);
    if(LfoOn() != lfo_before)
    {
        cells_dirty[P_FILTER] = true; // il nome "Filtro" diventa viola con l'LFO
        bar_dirty             = true; // pillola LFO
    }
}

// ===========================================================================
// Impostazioni (NVS)
// ===========================================================================
struct Saved
{
    uint8_t version;
    int16_t pv[P_COUNT];
    uint8_t volume;
    uint8_t output;
    char    last_file[96];
};
static const uint8_t kSavedVersion   = 3;
static char          last_file[96]   = "";
static bool          settings_dirty  = false;
static uint32_t      settings_change = 0;
static bool          prefs_ok        = false;

static void MarkDirty()
{
    settings_dirty  = true;
    settings_change = millis();
}

static void LoadSettings()
{
    for(int i = 0; i < P_COUNT; i++)
        pv[i] = kDefs[i].def;
    prefs_ok = prefs.begin("graingo", false);
    if(!prefs_ok)
        return;
    Saved s;
    if(prefs.getBytesLength("s") == sizeof(Saved) && prefs.getBytes("s", &s, sizeof(s)) == sizeof(s)
       && s.version == kSavedVersion)
    {
        for(int i = 0; i < P_COUNT; i++)
            if(s.pv[i] >= kDefs[i].min && s.pv[i] <= kDefs[i].max)
                pv[i] = s.pv[i];
        if(s.volume <= 4)
            volume_level = s.volume;
        if(s.output <= 1)
            output = (audio_hw::Output)s.output;
        s.last_file[sizeof(s.last_file) - 1] = 0;
        strncpy(last_file, s.last_file, sizeof(last_file));
    }
}

static void SaveSettings()
{
    if(!prefs_ok)
        return;
    Saved s   = {};
    s.version = kSavedVersion;
    for(int i = 0; i < P_COUNT; i++)
        s.pv[i] = pv[i];
    s.pv[P_POS] = (int16_t)(engine.playhead_norm * 1000.f);
    s.volume    = (uint8_t)volume_level;
    s.output    = (uint8_t)output;
    strncpy(s.last_file, last_file, sizeof(s.last_file) - 1);
    prefs.putBytes("s", &s, sizeof(s));
}

// ===========================================================================
// Tasti
// ===========================================================================
enum BtnId
{
    B_UP = 0,
    B_DOWN,
    B_LEFT,
    B_RIGHT,
    B_A,
    B_B,
    B_SELECT,
    B_START,
    B_MENU,
    B_VOLUME,
    B_COUNT
};

struct Btn
{
    bool     now = false, prev = false;
    uint32_t t_down = 0, t_rep = 0;
};
static Btn btn[B_COUNT];

static void ReadButtons()
{
    for(auto& b : btn)
        b.prev = b.now;
    const int jx      = analogRead(PIN_JOY_X);
    const int jy      = analogRead(PIN_JOY_Y);
    btn[B_LEFT].now   = jx > 3072;
    btn[B_RIGHT].now  = jx > 1024 && jx <= 3072;
    btn[B_UP].now     = jy > 3072;
    btn[B_DOWN].now   = jy > 1024 && jy <= 3072;
    btn[B_A].now      = !digitalRead(PIN_BTN_A);
    btn[B_B].now      = !digitalRead(PIN_BTN_B);
    btn[B_SELECT].now = !digitalRead(PIN_BTN_SELECT);
    btn[B_START].now  = !digitalRead(PIN_BTN_START);
    btn[B_MENU].now   = !digitalRead(PIN_BTN_MENU);
    btn[B_VOLUME].now = !digitalRead(PIN_BTN_VOLUME);
    const uint32_t now = millis();
    for(auto& b : btn)
        if(b.now && !b.prev)
        {
            b.t_down = now;
            b.t_rep  = now;
        }
}

static bool Pressed(int id) { return btn[id].now && !btn[id].prev; }
static bool Released(int id) { return !btn[id].now && btn[id].prev; }

// Pressione + ripetizione automatica tenendo premuto
static bool Repeat(int id, uint32_t delay_ms, uint32_t rate_ms)
{
    Btn& b = btn[id];
    if(Pressed(id))
        return true;
    if(!b.now)
        return false;
    const uint32_t now = millis();
    if(now - b.t_down >= delay_ms && now - b.t_rep >= rate_ms)
    {
        b.t_rep = now;
        return true;
    }
    return false;
}

static uint32_t HeldMs(int id) { return btn[id].now ? millis() - btn[id].t_down : 0; }

// ===========================================================================
// Messaggi brevi
// ===========================================================================
static char     toast[64]   = "";
static uint32_t toast_until = 0;

static void Toast(const char* msg, uint32_t ms = 2200)
{
    strncpy(toast, msg, sizeof(toast) - 1);
    toast[sizeof(toast) - 1] = 0;
    toast_until              = millis() + ms;
    bar_dirty                = true;
}

// ===========================================================================
// Forma d'onda (panoramica)
// ===========================================================================
static int8_t ov_min[ui::kWaveW], ov_max[ui::kWaveW];

static void ComputeOverview(uint32_t len, int max_reads_per_col)
{
    if(len < (uint32_t)ui::kWaveW)
    {
        memset(ov_min, 0, sizeof(ov_min));
        memset(ov_max, 0, sizeof(ov_max));
        return;
    }
    const int half = ui::kWaveH / 2 - 4;
    for(int x = 0; x < ui::kWaveW; x++)
    {
        const uint32_t a    = (uint64_t)len * x / ui::kWaveW;
        const uint32_t b    = (uint64_t)len * (x + 1) / ui::kWaveW;
        uint32_t       step = (b - a) / max_reads_per_col;
        if(step < 1)
            step = 1;
        int mn = 0, mx = 0;
        for(uint32_t i = a; i < b; i += step)
        {
            const int s = engine.buf[i];
            if(s < mn)
                mn = s;
            if(s > mx)
                mx = s;
        }
        ov_min[x] = (int8_t)(mn * half / 32768);
        ov_max[x] = (int8_t)(mx * half / 32768);
    }
}

// ===========================================================================
// Disegno
// ===========================================================================
static int battery_pct = -1;

static void DrawTopBar()
{
    SprCanvas c{&spr_top};
    ui::DrawTopBar(c, kFonts, sample_name, output == audio_hw::OUT_HEADPHONES, volume_level, battery_pct);
    spr_top.pushSprite(0, 0);
    top_dirty = false;
}

static void DrawCell(int id)
{
    char val[16];
    Format(id, pv[id], engine.playhead_norm, val, sizeof(val));
    SprCanvas c{&spr_cell};
    ui::DrawCell(c, kFonts, kDefs[id].name, val, id == sel_param, id == P_FILTER && LfoOn());
    spr_cell.pushSprite((id / ui::kRows) * ui::kCellW, ui::kCellY + (id % ui::kRows) * ui::kCellH);
    cells_dirty[id] = false;
}

static void DrawBottomBar()
{
    SprCanvas c{&spr_bot};
    const bool toast_on = toast[0] && millis() < toast_until;
    ui::DrawBottomBar(c, kFonts, toast_on ? toast : nullptr, btn[B_SELECT].now, hold, freeze, LfoOn());
    spr_bot.pushSprite(0, ui::kBottomY);
    bar_dirty = false;
}

static void DrawWave(float t, float dt)
{
    ui::WaveView v;
    ui::Capture(engine, ov_min, ov_max, v);
    SprCanvas c{&spr_wave};
    ui::DrawWave(c, kFonts, v, fx, t, dt);
    spr_wave.pushSprite(0, ui::kWaveY);
}

static void DrawAll()
{
    lcd.fillScreen(ui::BG);
    top_dirty = true;
    bar_dirty = true;
    for(int i = 0; i < P_COUNT; i++)
        cells_dirty[i] = true;
}

// Ridisegna subito tutta la schermata principale (prima di un caricamento)
static void DrawMainNow()
{
    DrawAll();
    DrawTopBar();
    for(int i = 0; i < P_COUNT; i++)
        DrawCell(i);
    DrawWave(millis() * 0.001f, 0.f);
    DrawBottomBar();
}

// Barra di avanzamento nella riga in basso (caricamento)
static void DrawProgress(const char* label, float frac)
{
    lcd.waitDMA();
    SprCanvas c{&spr_bot};
    ui::DrawProgress(c, kFonts, label, frac);
    spr_bot.pushSprite(0, ui::kBottomY);
    lcd.waitDMA();
}

// ===========================================================================
// File WAV
// ===========================================================================
static void SetSampleName(const char* path)
{
    const char* base = strrchr(path, '/');
    base             = base ? base + 1 : path;
    strncpy(sample_name, base, sizeof(sample_name) - 1);
    sample_name[sizeof(sample_name) - 1] = 0;
    char* dot                            = strrchr(sample_name, '.');
    if(dot)
        *dot = 0;
    top_dirty = true;
}

// Aspetta che il task audio abbia finito il blocco in corso (dopo Pause)
static void WaitAudioBlock()
{
    const uint32_t b0 = engine.blocks, t0 = millis();
    while(engine.blocks - b0 < 2 && millis() - t0 < 60)
        delay(1);
}

static bool LoadWav(const char* path)
{
    lcd.waitDMA();
    File f = SD.open(path, FILE_READ);
    if(!f)
    {
        Toast("Impossibile aprire il file");
        return false;
    }
    wav::Info   info;
    const char* err = wav::ParseHeader(f, info);
    if(err)
    {
        f.close();
        Toast(err);
        return false;
    }

    engine.Pause();
    WaitAudioBlock();
    engine.length = 0;
    DrawProgress("Caricamento...", 0.f);

    const uint32_t n = wav::ReadResampled(f, info, engine.buf, engine.capacity, kSR,
                                          [](float fr) { DrawProgress("Caricamento...", fr); });
    f.close();

    Engine::Normalize(engine.buf, n, 0.9f);
    engine.length = n;
    ComputeOverview(n, 512);
    engine.Seek(pv[P_POS] / 1000.f);
    engine.Resume();

    SetSampleName(path);
    strncpy(last_file, path, sizeof(last_file) - 1);
    MarkDirty();
    if(n >= engine.capacity)
        Toast("File troppo lungo: caricato solo l'inizio");
    else
    {
        char msg[48];
        snprintf(msg, sizeof(msg), "Caricato: %.1f s", n / (float)kSR);
        Toast(msg);
    }
    bar_dirty = true;
    return true;
}

static void LoadDemo()
{
    engine.Pause();
    WaitAudioBlock();
    engine.length = Engine::GenerateDemo(engine.buf, engine.capacity);
    ComputeOverview(engine.length, 512);
    engine.Seek(pv[P_POS] / 1000.f);
    engine.Resume();
    strncpy(sample_name, "Demo", sizeof(sample_name));
    last_file[0] = 0;
    top_dirty    = true;
    MarkDirty();
}

// ===========================================================================
// Elenco dei campioni
// ===========================================================================
static std::vector<String> files; // files[0] = suono demo
static bool                files_scanned = false;
static int                 br_sel = 0, br_top = 0;
static bool                in_browser = false;
static const int           kBrRows    = 9; // 9 x 22 px

static bool IsWav(const char* name)
{
    const size_t n = strlen(name);
    return n > 4 && strcasecmp(name + n - 4, ".wav") == 0 && name[0] != '.';
}

static void ScanDir(const char* dir)
{
    File d = SD.open(dir);
    if(!d || !d.isDirectory())
        return;
    for(File e = d.openNextFile(); e && files.size() < 200; e = d.openNextFile())
    {
        if(!e.isDirectory() && IsWav(e.name()))
            files.push_back(String(e.path()));
        e.close();
    }
    d.close();
}

static void ScanFiles()
{
    lcd.waitDMA();
    files.clear();
    files.push_back("[ Suono demo ]");
    if(sd_ok)
    {
        ScanDir("/graingo");
        ScanDir("/");
    }
    std::sort(files.begin() + 1, files.end(),
              [](const String& a, const String& b) { return a.compareTo(b) < 0; });
    files_scanned = true;
}

static int CurrentFileIndex()
{
    if(!last_file[0])
        return 0;
    for(size_t i = 1; i < files.size(); i++)
        if(files[i] == last_file)
            return (int)i;
    return 0;
}

static void LoadIndex(int i)
{
    if(i == 0)
    {
        LoadDemo();
        Toast("Suono demo");
    }
    else
        LoadWav(files[i].c_str());
}

// File precedente / successivo senza aprire l'elenco
static void StepFile(int dir)
{
    if(!sd_ok)
    {
        Toast("Scheda SD non trovata");
        return;
    }
    if(!files_scanned)
        ScanFiles();
    const int n = (int)files.size();
    if(n <= 1)
    {
        Toast("Nessun WAV sulla SD (cartella /graingo)");
        return;
    }
    const int i = ((CurrentFileIndex() + dir) % n + n) % n;
    LoadIndex(i);
}

static void OpenBrowser()
{
    if(!sd_ok)
    {
        Toast("Scheda SD non trovata");
        return;
    }
    ScanFiles(); // rilegge sempre: i file possono essere cambiati
    br_sel     = CurrentFileIndex();
    br_top     = br_sel > kBrRows / 2 ? br_sel - kBrRows / 2 : 0;
    in_browser = true;
    lcd.fillScreen(ui::BG);
}

static void DrawBrowser()
{
    lcd.waitDMA();
    SprCanvas c{&spr_row};
    ui::DrawBrowserHeader(c, kFonts, (int)files.size() - 1);
    spr_row.pushSprite(0, 0);

    if(br_sel < br_top)
        br_top = br_sel;
    if(br_sel >= br_top + kBrRows)
        br_top = br_sel - kBrRows + 1;
    for(int r = 0; r < kBrRows; r++)
    {
        const int i = br_top + r;
        ui::DrawBrowserRow(c, kFonts, i < (int)files.size() ? files[i].c_str() : nullptr, i == br_sel);
        spr_row.pushSprite(0, 23 + r * 22);
    }

    SprCanvas b{&spr_bot};
    ui::DrawBrowserFooter(b, kFonts);
    spr_bot.pushSprite(0, ui::kBottomY);
}

static void BrowserInput()
{
    bool redraw = false;
    if(Repeat(B_UP, 350, 90) && br_sel > 0)
    {
        br_sel--;
        redraw = true;
    }
    if(Repeat(B_DOWN, 350, 90) && br_sel < (int)files.size() - 1)
    {
        br_sel++;
        redraw = true;
    }
    if(Repeat(B_LEFT, 350, 150))
    {
        br_sel = br_sel > kBrRows ? br_sel - kBrRows : 0;
        redraw = true;
    }
    if(Repeat(B_RIGHT, 350, 150))
    {
        br_sel = br_sel + kBrRows < (int)files.size() ? br_sel + kBrRows : (int)files.size() - 1;
        redraw = true;
    }
    if(Pressed(B_A))
    {
        in_browser = false;
        DrawMainNow(); // la schermata principale resta visibile durante il caricamento
        LoadIndex(br_sel);
        return;
    }
    if(Pressed(B_B) || Pressed(B_MENU))
    {
        in_browser = false;
        DrawAll();
        return;
    }
    if(redraw)
        DrawBrowser();
}

// ===========================================================================
// Schermata principale
// ===========================================================================
static bool vol_long_done = false;

static void SwitchOutput(audio_hw::Output out)
{
    output = out;
    audio_hw::SetOutput(out);
    Toast(out == audio_hw::OUT_HEADPHONES ? "Uscita: cuffie (DAC esterno)" : "Uscita: altoparlante");
    top_dirty = true;
    MarkDirty();
}

static void MainInput()
{
    // suona: A tenuto oppure HOLD
    engine.p.gate = btn[B_A].now || hold;

    // SELECT mostra la barra d'aiuto: ridisegna quando cambia
    if(Pressed(B_SELECT) || Released(B_SELECT))
        bar_dirty = true;

    if(btn[B_SELECT].now)
    {
        // --- SELECT + frecce: muoversi nel file ---
        const bool fast_l = HeldMs(B_LEFT) > 800, fast_r = HeldMs(B_RIGHT) > 800;
        int        dir    = 0;
        bool       fast   = false;
        if(Repeat(B_LEFT, 0, 30))
        {
            dir  = -1;
            fast = fast_l;
        }
        if(Repeat(B_RIGHT, 0, 30))
        {
            dir  = +1;
            fast = fast_r;
        }
        if(dir != 0 && engine.length > 0)
        {
            float pos = engine.playhead_norm + dir * (fast ? 0.01f : 0.002f);
            while(pos < 0.f)
                pos += 1.f;
            while(pos >= 1.f)
                pos -= 1.f;
            engine.Seek(pos);
            engine.playhead_norm = pos; // subito, per lo schermo
            pv[P_POS]            = (int16_t)(pos * 1000.f);
            cells_dirty[P_POS]   = true;
            MarkDirty();
        }
        if(Pressed(B_UP))
            StepFile(-1);
        if(Pressed(B_DOWN))
            StepFile(+1);
    }
    else
    {
        // --- navigazione parametri ---
        if(Repeat(B_UP, 400, 120))
        {
            const int old    = sel_param;
            sel_param        = (sel_param + P_COUNT - 1) % P_COUNT;
            cells_dirty[old] = cells_dirty[sel_param] = true;
        }
        if(Repeat(B_DOWN, 400, 120))
        {
            const int old    = sel_param;
            sel_param        = (sel_param + 1) % P_COUNT;
            cells_dirty[old] = cells_dirty[sel_param] = true;
        }
        const bool coarse_l = HeldMs(B_LEFT) > 1500, coarse_r = HeldMs(B_RIGHT) > 1500;
        if(Repeat(B_LEFT, 350, 60))
        {
            ChangeParam(sel_param, -1, coarse_l);
            cells_dirty[sel_param] = true;
            MarkDirty();
        }
        if(Repeat(B_RIGHT, 350, 60))
        {
            ChangeParam(sel_param, +1, coarse_r);
            cells_dirty[sel_param] = true;
            MarkDirty();
        }
    }

    if(Pressed(B_START))
    {
        hold      = !hold;
        bar_dirty = true;
    }
    if(Pressed(B_B))
    {
        freeze          = !freeze;
        engine.p.freeze = freeze;
        bar_dirty       = true;
    }

    // VOLUME: breve = livello, lungo = altoparlante/cuffie
    if(btn[B_VOLUME].now && !vol_long_done && HeldMs(B_VOLUME) >= 700)
    {
        vol_long_done = true;
        SwitchOutput(output == audio_hw::OUT_SPEAKER ? audio_hw::OUT_HEADPHONES : audio_hw::OUT_SPEAKER);
    }
    if(Released(B_VOLUME))
    {
        if(!vol_long_done)
        {
            volume_level = (volume_level + 1) % 5;
            audio_hw::SetVolumeLevel(volume_level);
            top_dirty = true;
            MarkDirty();
        }
        vol_long_done = false;
    }

    if(Pressed(B_MENU))
    {
        OpenBrowser();
        if(in_browser)
            DrawBrowser();
    }
}

// ===========================================================================
// Animazione d'avvio (boot_anim.h): disegnata a strisce di 320x80 per stare
// nella RAM interna; un tasto qualsiasi la salta
// ===========================================================================
static bool AnyButtonDown()
{
    return !digitalRead(PIN_BTN_A) || !digitalRead(PIN_BTN_B) || !digitalRead(PIN_BTN_START)
           || !digitalRead(PIN_BTN_SELECT) || !digitalRead(PIN_BTN_MENU) || !digitalRead(PIN_BTN_VOLUME)
           || analogRead(PIN_JOY_X) > 1024 || analogRead(PIN_JOY_Y) > 1024;
}

static void PlayBootAnimation()
{
    static boot::Data data;
    boot::Prepare(data);
    LGFX_Sprite strip(&lcd);
    strip.setColorDepth(16);
    if(!strip.createSprite(320, 80))
        return;
    const uint32_t t0 = millis();
    for(;;)
    {
        float t = (millis() - t0) * 0.001f;
        if(t > boot::kDuration)
            t = boot::kDuration;
        for(int k = 0; k < 3; k++)
        {
            SprCanvas c{&strip, k * 80};
            boot::Frame(c, data, t, &fonts::Orbitron_Light_32, &Exo2_sub);
            strip.pushSprite(0, k * 80);
        }
        if(t >= boot::kDuration || AnyButtonDown())
            break;
    }
    lcd.waitDMA();
    strip.deleteSprite();
    // se è stato premuto un tasto per saltare, aspetta che venga rilasciato
    const uint32_t t1 = millis();
    while(AnyButtonDown() && millis() - t1 < 1500)
        delay(10);
}

// B tenuto premuto all'accensione: torna al launcher Odroid-GO (partizione factory),
// come fanno go-play e Retro-Go. Se il launcher non c'è non fa nulla.
static void BootToLauncherIfBHeld()
{
    pinMode(PIN_BTN_B, INPUT_PULLUP);
    delay(30);
    if(digitalRead(PIN_BTN_B) != LOW)
        return;
    const esp_partition_t* factory
        = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if(!factory)
        return;
    lcd.init();
    lcd.setRotation(1);
    lcd.setBrightness(200);
    lcd.fillScreen(TFT_BLACK);
    lcd.setFont(&fonts::Font2);
    lcd.setTextDatum(textdatum_t::middle_center);
    lcd.setTextColor(TFT_WHITE);
    lcd.drawString("Ritorno al launcher...", 160, 120);
    esp_ota_set_boot_partition(factory);
    delay(500);
    esp_restart();
}

// ===========================================================================
// setup / loop
// ===========================================================================
void app_setup()
{
    BootToLauncherIfBHeld();
    pinMode(PIN_BTN_A, INPUT_PULLUP);
    pinMode(PIN_BTN_B, INPUT_PULLUP);
    pinMode(PIN_BTN_SELECT, INPUT_PULLUP);
    pinMode(PIN_BTN_MENU, INPUT_PULLUP);
    pinMode(PIN_BTN_START, INPUT);
    pinMode(PIN_BTN_VOLUME, INPUT);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH); // la SD non deve disturbare il bus all'avvio
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_JOY_X, ADC_11db);
    analogSetPinAttenuation(PIN_JOY_Y, ADC_11db);
    analogSetPinAttenuation(PIN_BATTERY, ADC_11db);

    lcd.init();
    lcd.setRotation(1);
    lcd.setBrightness(200);
    lcd.fillScreen(ui::BG);
    PlayBootAnimation();

    // Sprite per primi: servono blocchi contigui di RAM interna (DMA verso il display)
    spr_wave.setColorDepth(16);
    spr_wave.createSprite(ui::kWaveW, ui::kWaveH);
    spr_cell.setColorDepth(16);
    spr_cell.createSprite(ui::kCellW, ui::kCellH);
    spr_top.setColorDepth(16);
    spr_top.createSprite(320, ui::kTopH);
    spr_bot.setColorDepth(16);
    spr_bot.createSprite(320, ui::kBottomH);
    spr_row.setColorDepth(16);
    spr_row.createSprite(320, 22);

    // Memoria: campione ed eco nella PSRAM, riverbero nella RAM interna (più veloce)
    float*   ebuf = (float*)ps_malloc(sizeof(float) * 2 * kEchoLen);
    int16_t* rmem = (int16_t*)heap_caps_malloc(sizeof(int16_t) * kReverbMem,
                                                MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if(!rmem)
        rmem = (int16_t*)ps_malloc(sizeof(int16_t) * kReverbMem);
    uint32_t cap_bytes = ESP.getMaxAllocPsram();
    cap_bytes          = cap_bytes > 200000 ? cap_bytes - 160000 : 0;
    if(cap_bytes > 3600000)
        cap_bytes = 3600000;
    int16_t* sbuf = cap_bytes ? (int16_t*)ps_malloc(cap_bytes) : nullptr;
    if(!sbuf)
    {
        // senza PSRAM: buffer piccolo in RAM interna (circa 2 s)
        cap_bytes = 64000 * 2;
        sbuf      = (int16_t*)malloc(cap_bytes);
    }
    engine.Init(sbuf, cap_bytes / 2, ebuf, rmem);

    LoadSettings();
    for(int i = 0; i < P_COUNT; i++)
        Apply(engine, i, pv[i]);

    // Suono pronto subito
    engine.length = Engine::GenerateDemo(engine.buf, engine.capacity);
    ComputeOverview(engine.length, 512);
    engine.Seek(pv[P_POS] / 1000.f);
    if(!audio_hw::Begin(&engine, output))
    {
        SprCanvas c{&spr_bot};
        ui::DrawProgress(c, kFonts, "Errore audio (DAC)", 0.f);
        spr_bot.pushSprite(0, ui::kBottomY);
        delay(2000);
    }
    audio_hw::SetVolumeLevel(volume_level);

    // microSD (stesso bus SPI del display)
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);
    sd_ok = SD.begin(PIN_SD_CS, SPI, 20000000);
    if(sd_ok)
    {
        if(!SD.exists("/graingo"))
            SD.mkdir("/graingo");
        if(last_file[0] && SD.exists(last_file))
        {
            DrawMainNow();
            LoadWav(last_file);
        }
    }

    DrawAll();
    if(!sd_ok)
        Toast("Nessuna SD: uso il suono demo", 2500);
}

void app_loop()
{
    static uint32_t last_input = 0, last_wave = 0, last_pos = 0, last_batt = 0;
    const uint32_t  now = millis();

    if(now - last_input >= 8)
    {
        last_input = now;
        ReadButtons();
        if(in_browser)
            BrowserInput();
        else
            MainInput();
    }
    if(in_browser)
        return;

    // batteria ogni 5 s
    if(now - last_batt >= 5000 || battery_pct < 0)
    {
        last_batt    = now;
        const int mv = analogReadMilliVolts(PIN_BATTERY) * 2;
        int       pc = (mv - 3500) * 100 / 700;
        battery_pct  = pc < 0 ? 0 : (pc > 100 ? 100 : pc);
        top_dirty    = true;
    }

    // posizione in movimento: aggiorna la sua casella
    if(now - last_pos >= 100)
    {
        last_pos = now;
        if(!freeze && engine.p.scan != 0.f)
            cells_dirty[P_POS] = true;
    }
    if(toast_until && now >= toast_until)
    {
        toast_until = 0;
        bar_dirty   = true;
    }

    if(top_dirty)
        DrawTopBar();
    for(int i = 0; i < P_COUNT; i++)
        if(cells_dirty[i])
            DrawCell(i);
    if(bar_dirty)
        DrawBottomBar();
    if(now - last_wave >= 33)
    {
        const float dt = (now - last_wave) * 0.001f;
        last_wave      = now;
        DrawWave(now * 0.001f, dt > 0.2f ? 0.2f : dt);
    }

    // salvataggio impostazioni 3 s dopo l'ultima modifica, solo a strumento fermo:
    // la scrittura in flash blocca la cache per qualche ms e farebbe un click
    if(settings_dirty && now - settings_change > 3000 && !engine.p.gate && engine.active_grains == 0)
    {
        settings_dirty = false;
        SaveSettings();
    }
}
