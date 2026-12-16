#include "cyd_display.h"
#include "../config/pins.h"
#include "../config/device_config.h"
#include <TFT_eSPI.h>

namespace {
TFT_eSPI tft = TFT_eSPI();
constexpr uint8_t BL_PWM_CH = 0;

// Exact Pitch-Black + Glowing Red P10 Bank LED Matrix Palette
constexpr uint16_t COL_BLACK       = 0x0000; // Pure pitch black
constexpr uint16_t COL_DIVIDER     = 0x18E3; // Subtle dark hairline for boot screen
constexpr uint16_t COL_HEADER_TXT  = 0x9CF3; // Clean muted silver-grey ("NOW SERVING")
constexpr uint16_t COL_BOOT_BG     = 0x0841; // Deep obsidian for boot diagnostics
constexpr uint16_t COL_BOOT_CARD   = 0x10A3;

// Glowing Red LED Dot Colors (outer halo + hot LED die core)
constexpr uint16_t COL_LED_OUTER   = 0xE800; // Deep glowing red
constexpr uint16_t COL_LED_CORE    = 0xFC8C; // Bright glowing red-white LED center
constexpr uint16_t COL_FLASH_OUTER = 0xFA00; // Bright coral-amber flash on call
constexpr uint16_t COL_FLASH_CORE  = 0xFFE8; // Hot yellow-white core on call

constexpr uint16_t COL_DOT_ONLINE  = 0x07EC; // Emerald online indicator
constexpr uint16_t COL_DOT_WAIT    = 0xFD20; // Amber waiting indicator
constexpr uint16_t COL_DOT_AUDIO   = 0x3E7F; // Cyan audio active indicator
constexpr uint16_t COL_DOT_ERR     = 0xF800; // Red lockout indicator

String   lastTokDrawn;
bool     lastFlashDrawn = false;
uint16_t lastDotCol     = 0;

// 10x11 Double-Stroke Bank P10 LED Matrix Font (10 bits per row, MSB = col 0)
struct Glyph10x11 {
    char ch;
    uint16_t rows[11];
};

constexpr Glyph10x11 GLYPHS[] = {
    {' ', {0,0,0,0,0,0,0,0,0,0,0}},
    {'-', {0x000,0x000,0x000,0x000,0x3FE,0x3FE,0x000,0x000,0x000,0x000,0x000}},
    {'_', {0x000,0x000,0x000,0x000,0x000,0x000,0x000,0x000,0x000,0x3FF,0x3FF}},
    // 0: Double-stroke oval with 2x2 center pip (matches reference image)
    {'0', {0x0FC,0x1FE,0x303,0x303,0x333,0x333,0x303,0x303,0x303,0x1FE,0x0FC}},
    {'1', {0x030,0x070,0x0F0,0x1B0,0x030,0x030,0x030,0x030,0x030,0x1FE,0x1FE}},
    {'2', {0x0FC,0x1FE,0x303,0x003,0x006,0x03C,0x0F0,0x1C0,0x300,0x3FF,0x3FF}},
    {'3', {0x1FC,0x3FE,0x003,0x003,0x07E,0x07E,0x003,0x003,0x303,0x3FE,0x1FC}},
    {'4', {0x01C,0x03C,0x06C,0x0CC,0x18C,0x30C,0x3FF,0x3FF,0x00C,0x00C,0x00C}},
    {'5', {0x3FF,0x3FF,0x300,0x300,0x3FC,0x3FE,0x003,0x003,0x303,0x3FE,0x1FC}},
    {'6', {0x0FC,0x1FE,0x300,0x300,0x3FC,0x3FE,0x303,0x303,0x303,0x1FE,0x0FC}},
    // 7: Double-stroke top bar + diagonal sweep + vertical stem (matches reference image)
    {'7', {0x3FF,0x3FF,0x003,0x006,0x00C,0x018,0x030,0x060,0x060,0x060,0x060}},
    {'8', {0x0FC,0x1FE,0x303,0x303,0x1FE,0x1FE,0x303,0x303,0x303,0x1FE,0x0FC}},
    {'9', {0x0FC,0x1FE,0x303,0x303,0x303,0x1FF,0x0FF,0x003,0x003,0x1FE,0x0FC}},
    // A: 45-degree peaked double-stroke roof + crossbar + legs (matches reference image)
    {'A', {0x030,0x078,0x0CC,0x186,0x303,0x3FF,0x3FF,0x303,0x303,0x303,0x303}},
    {'B', {0x3FC,0x3FE,0x303,0x303,0x3FE,0x3FE,0x303,0x303,0x303,0x3FE,0x3FC}},
    {'C', {0x0FC,0x1FE,0x303,0x300,0x300,0x300,0x300,0x300,0x303,0x1FE,0x0FC}},
    {'D', {0x3F8,0x3FC,0x306,0x303,0x303,0x303,0x303,0x303,0x306,0x3FC,0x3F8}},
    {'E', {0x3FF,0x3FF,0x300,0x300,0x3FC,0x3FC,0x300,0x300,0x300,0x3FF,0x3FF}},
    {'F', {0x3FF,0x3FF,0x300,0x300,0x3FC,0x3FC,0x300,0x300,0x300,0x300,0x300}},
    {'G', {0x0FC,0x1FE,0x303,0x300,0x300,0x33F,0x33F,0x303,0x303,0x1FE,0x0FC}},
    {'H', {0x303,0x303,0x303,0x303,0x3FF,0x3FF,0x303,0x303,0x303,0x303,0x303}},
    {'I', {0x1FE,0x1FE,0x030,0x030,0x030,0x030,0x030,0x030,0x030,0x1FE,0x1FE}},
    {'J', {0x0FF,0x0FF,0x00C,0x00C,0x00C,0x00C,0x00C,0x30C,0x30C,0x1F8,0x0F0}},
    {'K', {0x303,0x306,0x30C,0x318,0x3F0,0x3E0,0x330,0x318,0x30C,0x306,0x303}},
    {'L', {0x300,0x300,0x300,0x300,0x300,0x300,0x300,0x300,0x300,0x3FF,0x3FF}},
    {'M', {0x303,0x387,0x3CF,0x3FF,0x333,0x303,0x303,0x303,0x303,0x303,0x303}},
    {'N', {0x303,0x383,0x3C3,0x363,0x333,0x31B,0x30F,0x307,0x303,0x303,0x303}},
    {'O', {0x0FC,0x1FE,0x303,0x303,0x303,0x303,0x303,0x303,0x303,0x1FE,0x0FC}},
    {'P', {0x3FC,0x3FE,0x303,0x303,0x3FE,0x3FC,0x300,0x300,0x300,0x300,0x300}},
    {'Q', {0x0FC,0x1FE,0x303,0x303,0x303,0x303,0x303,0x333,0x31E,0x1FE,0x0FB}},
    {'R', {0x3FC,0x3FE,0x303,0x303,0x3FE,0x3FC,0x330,0x318,0x30C,0x306,0x303}},
    {'S', {0x0FC,0x1FE,0x303,0x300,0x1FC,0x0FE,0x003,0x003,0x303,0x1FE,0x0FC}},
    {'T', {0x3FF,0x3FF,0x030,0x030,0x030,0x030,0x030,0x030,0x030,0x030,0x030}},
    {'U', {0x303,0x303,0x303,0x303,0x303,0x303,0x303,0x303,0x303,0x1FE,0x0FC}},
    {'V', {0x303,0x303,0x303,0x303,0x303,0x303,0x186,0x186,0x0CC,0x078,0x030}},
    {'W', {0x303,0x303,0x303,0x303,0x303,0x333,0x333,0x3FF,0x1FE,0x186,0x102}},
    {'X', {0x303,0x303,0x186,0x0CC,0x078,0x078,0x0CC,0x186,0x303,0x303,0x303}},
    {'Y', {0x303,0x303,0x186,0x0CC,0x078,0x030,0x030,0x030,0x030,0x030,0x030}},
    {'Z', {0x3FF,0x3FF,0x006,0x00C,0x018,0x030,0x060,0x0C0,0x180,0x3FF,0x3FF}}
};

const uint16_t* findGlyph(char raw) {
    char c = static_cast<char>(toupper(static_cast<unsigned char>(raw)));
    for (size_t i = 0; i < sizeof(GLYPHS) / sizeof(GLYPHS[0]); ++i) {
        if (GLYPHS[i].ch == c) return GLYPHS[i].rows;
    }
    return GLYPHS[0].rows;
}

void drawLedPip(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t outerCol, uint16_t coreCol) {
    tft.fillRoundRect(x, y, w, h, 1, outerCol);
    if (w >= 4 && h >= 5) {
        tft.fillRect(x + 1, y + 1, w - 2, h - 2, coreCol);
    }
}

void drawGlyph10x11(
    int16_t x,
    int16_t y,
    int16_t stepX,
    int16_t stepY,
    int16_t dotW,
    int16_t dotH,
    char ch,
    uint16_t outerCol,
    uint16_t coreCol
) {
    const uint16_t* rows = findGlyph(ch);
    for (uint8_t r = 0; r < 11; ++r) {
        uint16_t bits = rows[r];
        if (bits == 0) continue;
        int16_t py = y + r * stepY;
        for (uint8_t c = 0; c < 10; ++c) {
            if (bits & (0x200U >> c)) {
                drawLedPip(x + c * stepX, py, dotW, dotH, outerCol, coreCol);
            }
        }
    }
}

void renderMainTokenBoard(const String& rawToken, bool flash) {
    // Clear main display zone cleanly to pitch black
    tft.fillRect(0, 48, 320, 192, COL_BLACK);

    String tok = rawToken;
    tok.trim();
    tok.toUpperCase();
    if (tok.isEmpty()) tok = "---";
    if (tok.length() > 6) tok = tok.substring(0, 6);

    uint8_t len = static_cast<uint8_t>(tok.length());
    int16_t stepX, dotW, charGap, stepY, dotH;
    if (len <= 3) {
        stepX = 8; dotW = 6; charGap = 12;
        stepY = 14; dotH = 10;
    } else if (len == 4) {
        stepX = 7; dotW = 5; charGap = 8;
        stepY = 14; dotH = 10;
    } else if (len == 5) {
        stepX = 5; dotW = 4; charGap = 7;
        stepY = 13; dotH = 9;
    } else {
        stepX = 4; dotW = 3; charGap = 6;
        stepY = 12; dotH = 8;
    }

    int16_t glyphW = 9 * stepX + dotW;
    int16_t glyphH = 10 * stepY + dotH;
    int16_t totalW = len * glyphW + (len - 1) * charGap;
    int16_t startX = (320 - totalW) / 2;
    int16_t startY = 54 + (176 - glyphH) / 2;

    uint16_t outerCol = flash ? COL_FLASH_OUTER : COL_LED_OUTER;
    uint16_t coreCol  = flash ? COL_FLASH_CORE  : COL_LED_CORE;

    for (uint8_t i = 0; i < len; ++i) {
        drawGlyph10x11(
            startX + i * (glyphW + charGap),
            startY,
            stepX,
            stepY,
            dotW,
            dotH,
            tok[i],
            outerCol,
            coreCol
        );
    }
}
} // namespace

void display_set_token(const char* text) {
    display.setToken(text ? text : "---", true);
}

bool CydDisplay::begin(uint8_t brightnessPct) {
    mutex_ = xSemaphoreCreateMutex();
    if (!mutex_) return false;

    // 40 kHz ultrasonic PWM eliminates audible backlight buzz on the CYD speaker amp
    ledcSetup(BL_PWM_CH, 40000, 8);
    ledcAttachPin(PIN_TFT_BL, BL_PWM_CH);
    setBrightness(brightnessPct);

    tft.init();
    tft.setRotation(1); // Landscape 320x240
    tft.fillScreen(COL_BLACK);

    token_         = "---";
    counterNum_    = "01";
    statusText_    = "BOOT";
    uiInitialized_ = false;
    dirty_         = true;
    return true;
}

void CydDisplay::setBrightness(uint8_t brightnessPct) {
    uint8_t clamped = constrain(brightnessPct, 10, 100);
    uint8_t duty = map(clamped, 0, 100, 0, 255);
    ledcWrite(BL_PWM_CH, duty);
}

void CydDisplay::setToken(const char* text, bool flash) {
    setTokenWithCounter(text, nullptr, flash);
}

void CydDisplay::setTokenWithCounter(const char* text, const char* counterNumText, bool flash) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        String nextTok = text ? String(text) : String("---");
        nextTok.trim();
        if (nextTok.isEmpty()) nextTok = "---";

        if (counterNumText) {
            String c(counterNumText);
            c.trim();
            if (!c.isEmpty()) counterNum_ = c;
        }

        token_ = nextTok;
        if (flash && nextTok != "---") {
            flashActive_  = true;
            flashUntilMs_ = millis() + 1800;
            statusText_   = "CALLING";
        } else {
            flashActive_ = false;
            statusText_  = (nextTok == "---") ? "READY" : "SERVING";
        }
        dirty_ = true;
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setCounterNumber(uint8_t counterNum) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02u", counterNum == 0 ? 1 : counterNum);
        counterNum_ = String(buf);
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setCounterLabel(const char* counterLabel) {
    if (!mutex_ || !counterLabel) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        counterLabel_ = String(counterLabel);
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setNetworkState(const char* apSsid, const char* apIp, bool clientConnected, bool macLocked, bool authLocked) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        String sSsid = apSsid ? String(apSsid) : apSsid_;
        String sIp   = apIp ? String(apIp) : apIp_;
        if (sSsid != apSsid_ || sIp != apIp_ || clientConnected != clientConnected_ ||
            macLocked != macLocked_ || authLocked != authLocked_) {
            apSsid_          = sSsid;
            apIp_            = sIp;
            clientConnected_ = clientConnected;
            macLocked_       = macLocked;
            authLocked_      = authLocked;
            dirty_           = true;
        }
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setAudioBusy(bool busy) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (busy != audioBusy_) {
            audioBusy_ = busy;
            dirty_     = true;
        }
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setStatusText(const char* statusText) {
    if (!mutex_ || !statusText) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        statusText_ = String(statusText);
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::forceRedraw() {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        uiInitialized_ = false;
        dirty_         = true;
        xSemaphoreGive(mutex_);
    }
}

String CydDisplay::getCurrentToken() const {
    String out = "---";
    if (mutex_ && xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        out = token_;
        xSemaphoreGive(mutex_);
    }
    return out;
}

void CydDisplay::service() {
    if (!mutex_) return;

    bool shouldDraw = false;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (flashActive_ && millis() >= flashUntilMs_) {
            flashActive_ = false;
            statusText_  = (token_ == "---") ? "READY" : "SERVING";
            dirty_       = true;
        }
        shouldDraw = dirty_;
        xSemaphoreGive(mutex_);
    }

    if (shouldDraw) {
        renderDashboard();
    }
}

void CydDisplay::renderDashboard() {
    String tok;
    bool cliOk = false, authLock = false, busy = false, flash = false;

    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        tok      = token_;
        cliOk    = clientConnected_;
        authLock = authLocked_;
        busy     = audioBusy_;
        flash    = flashActive_;
        dirty_   = false;
        xSemaphoreGive(mutex_);
    } else {
        return;
    }

    if (!uiInitialized_) {
        tft.fillScreen(COL_BLACK);

        // Exact "NOW SERVING" bold clean header on pitch black
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(COL_HEADER_TXT, COL_BLACK);
        tft.drawString("NOW SERVING", 160, 26, 4);

        lastTokDrawn   = "";
        lastFlashDrawn = false;
        lastDotCol     = 0xFFFF;
        uiInitialized_ = true;
    }

    // Tiny 3px status dot in top-right corner
    uint16_t dotCol = authLock ? COL_DOT_ERR : (busy ? COL_DOT_AUDIO : (cliOk ? COL_DOT_ONLINE : COL_DOT_WAIT));
    if (dotCol != lastDotCol) {
        tft.fillCircle(310, 10, 3, dotCol);
        lastDotCol = dotCol;
    }

    if (tok != lastTokDrawn || flash != lastFlashDrawn) {
        renderMainTokenBoard(tok, flash);
        lastTokDrawn   = tok;
        lastFlashDrawn = flash;
    }
}

void CydDisplay::showBootInfoScreen(const BootDisplayInfo& info) {
    uiInitialized_ = false;
    tft.fillScreen(COL_BOOT_BG);

    tft.fillRect(0, 0, 320, 30, COL_BOOT_CARD);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(COL_DOT_AUDIO, COL_BOOT_CARD);
    tft.drawString("QMS CYD BOOT INFO", 12, 15, 2);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(COL_HEADER_TXT, COL_BOOT_CARD);
    tft.drawString("v" + info.fwVersion, 308, 15, 2);

    auto row = [](int16_t y, const char* key, const String& val, uint16_t valCol) {
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(COL_HEADER_TXT, COL_BOOT_BG);
        tft.drawString(key, 14, y, 2);
        tft.setTextColor(valCol, COL_BOOT_BG);
        tft.drawString(val, 112, y, 2);
    };

    row(38,  "Hardware:", info.model, TFT_WHITE);
    row(58,  "SoftAP:",   info.apSsid + " (Ch " + String(info.apChannel) + ")", COL_DOT_AUDIO);
    row(78,  "API IP:",   info.apIp + " (Opt3 OFF)", COL_DOT_ONLINE);
    row(98,  "MAC Lock:", info.macLocked ? ("LOCKED " + info.allowedMac) : String("OPEN (Hold BOOT 3s)"), info.macLocked ? COL_DOT_ONLINE : COL_DOT_WAIT);
    row(118, "Client:",   info.clientConnected ? ("Connected " + info.clientMac) : String("Waiting for PC ESP-LINK..."), info.clientConnected ? COL_DOT_ONLINE : COL_DOT_WAIT);
    row(138, "Counter:",  info.counterLabel + " (#" + String(info.counterNumber) + ")", TFT_WHITE);
    row(158, "Audio:",    "GPIO26 DAC | 16kHz | Vol " + String(info.volumePct) + "%", TFT_WHITE);
    row(178, "System:",   String("SD: ") + (info.sdReady ? "OK" : "NONE") + " | WDT: 5s | Bri: " + String(info.brightnessPct) + "%", COL_HEADER_TXT);

    tft.drawFastHLine(12, 206, 296, COL_DIVIDER);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COL_DOT_ONLINE, COL_BOOT_BG);
    tft.drawString("Starting NOW SERVING Display...", 160, 222, 2);
}

void CydDisplay::showOtaProgress(const String& title, uint8_t pct) {
    uiInitialized_ = false;
    tft.fillScreen(COL_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COL_DOT_AUDIO, COL_BLACK);
    tft.drawString(title, 160, 82, 4);

    tft.drawRect(30, 120, 260, 24, TFT_WHITE);
    int barW = map(constrain(pct, 0, 100), 0, 100, 0, 256);
    tft.fillRect(32, 122, barW, 20, COL_DOT_ONLINE);

    tft.setTextColor(TFT_WHITE, COL_BLACK);
    tft.drawString(String(pct) + "%", 160, 165, 4);
}
