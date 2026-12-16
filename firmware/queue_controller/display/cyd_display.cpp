#include "cyd_display.h"
#include "../config/pins.h"
#include "../config/device_config.h"
#include <TFT_eSPI.h>

namespace {
TFT_eSPI tft = TFT_eSPI();
constexpr uint8_t BL_PWM_CH = 0;

// Minimal Commercial Bank QMS Palette
constexpr uint16_t COL_BLACK       = 0x0000; // Pitch black canvas
constexpr uint16_t COL_DIVIDER     = 0x18E3; // Subtle dark hairline (boot screen)
constexpr uint16_t COL_BOOT_BG     = 0x0841; // Deep obsidian for boot diagnostics
constexpr uint16_t COL_BOOT_CARD   = 0x10A3;
constexpr uint16_t COL_BOOT_LABEL  = 0xAD55;

// Pure Bank 7-Segment Red LED Colors
constexpr uint16_t COL_SEG_RED     = 0xF800; // Vivid pure LED red (#FF0000)
constexpr uint16_t COL_SEG_FLASH   = 0xFA60; // Bright coral-red pulse on new call
constexpr uint16_t COL_SEG_GHOST   = 0x0000; // Pitch black unlit segments for max contrast

constexpr uint16_t COL_DOT_ONLINE  = 0x07EC; // Boot diagnostics accent
constexpr uint16_t COL_DOT_WAIT    = 0xFD20;
constexpr uint16_t COL_DOT_AUDIO   = 0x3E7F;

String lastMainDrawn;
bool   lastFlashDrawn = false;

// 7-segment bitmask:
// bit 0 = A (top), bit 1 = B (top-right), bit 2 = C (bot-right),
// bit 3 = D (bottom), bit 4 = E (bot-left), bit 5 = F (top-left), bit 6 = G (middle)
uint8_t sevenSegMask(char raw) {
    char c = static_cast<char>(toupper(static_cast<unsigned char>(raw)));
    switch (c) {
        case '0': return 0b0111111;
        case '1': return 0b0000110;
        case '2': return 0b1011011;
        case '3': return 0b1001111;
        case '4': return 0b1100110;
        case '5': return 0b1101101;
        case '6': return 0b1111101;
        case '7': return 0b0000111;
        case '8': return 0b1111111;
        case '9': return 0b1101111;
        case '-': return 0b1000000;
        case '_': return 0b0001000;
        case 'A': return 0b1110111;
        case 'B': return 0b1111100; // b
        case 'C': return 0b0111001;
        case 'D': return 0b1011110; // d
        case 'E': return 0b1111001;
        case 'F': return 0b1110001;
        case 'G': return 0b0111101;
        case 'H': return 0b1110110;
        case 'I': return 0b0000110;
        case 'J': return 0b0011110;
        case 'L': return 0b0111000;
        case 'N': return 0b1010100; // n
        case 'O': return 0b0111111;
        case 'P': return 0b1110011;
        case 'Q': return 0b1100111; // q
        case 'R': return 0b1010000; // r
        case 'S': return 0b1101101;
        case 'T': return 0b1111000; // t
        case 'U': return 0b0111110;
        case 'Y': return 0b1101110;
        default:  return 0b0000000;
    }
}

void drawHorizSeg(int16_t x, int16_t y, int16_t len, int16_t t, uint16_t color) {
    int16_t h = t / 2;
    tft.fillRect(x + h, y, len - t, t, color);
    tft.fillTriangle(x, y + h, x + h, y, x + h, y + t - 1, color);
    tft.fillTriangle(x + len - 1, y + h, x + len - h - 1, y, x + len - h - 1, y + t - 1, color);
}

void drawVertSeg(int16_t x, int16_t y, int16_t len, int16_t t, uint16_t color) {
    int16_t h = t / 2;
    tft.fillRect(x, y + h, t, len - t, color);
    tft.fillTriangle(x + h, y, x, y + h, x + t - 1, y + h, color);
    tft.fillTriangle(x + h, y + len - 1, x, y + len - h - 1, x + t - 1, y + len - h - 1, color);
}

void drawSevenSegDigit(int16_t x, int16_t y, int16_t w, int16_t h, int16_t t, char ch, uint16_t litCol, uint16_t ghostCol) {
    uint8_t mask = sevenSegMask(ch);
    int16_t gap  = 2;
    int16_t vLen = (h - t) / 2 - gap;
    int16_t hLen = w - t - (gap * 2);
    int16_t hx   = x + t / 2 + gap;
    int16_t midY = y + (h - t) / 2;

    drawHorizSeg(hx, y, hLen, t, (mask & 0x01) ? litCol : ghostCol);
    drawVertSeg(x + w - t, y + t / 2 + gap, vLen, t, (mask & 0x02) ? litCol : ghostCol);
    drawVertSeg(x + w - t, midY + t / 2 + gap, vLen, t, (mask & 0x04) ? litCol : ghostCol);
    drawHorizSeg(hx, y + h - t, hLen, t, (mask & 0x08) ? litCol : ghostCol);
    drawVertSeg(x, midY + t / 2 + gap, vLen, t, (mask & 0x10) ? litCol : ghostCol);
    drawVertSeg(x, y + t / 2 + gap, vLen, t, (mask & 0x20) ? litCol : ghostCol);
    drawHorizSeg(hx, midY, hLen, t, (mask & 0x40) ? litCol : ghostCol);
}

int16_t glyphWidth7Seg(char ch, int16_t digitW, int16_t segT) {
    if (ch == ':') return segT + 2;
    if (ch == ' ') return 6;
    return digitW;
}

void renderSevenSegBoard(const String& displayLine, bool flash) {
    tft.fillRect(0, 54, 320, 186, COL_BLACK);

    String line = displayLine;
    line.trim();
    line.toUpperCase();
    if (line.isEmpty()) line = "C1: 0000";

    int16_t digitW = 42;
    int16_t digitH = 132;
    int16_t segT   = 9;
    int16_t gapX   = 6;

    auto calcWidth = [&](int16_t dw, int16_t st, int16_t gx) -> int16_t {
        int16_t w = 0;
        for (size_t i = 0; i < line.length(); ++i) {
            w += glyphWidth7Seg(line[i], dw, st);
            if (i + 1 < line.length()) {
                w += (line[i] == ':' || line[i + 1] == ':') ? 3 : gx;
            }
        }
        return w;
    };

    int16_t totalW = calcWidth(digitW, segT, gapX);
    if (totalW > 304) {
        digitW = 35; digitH = 116; segT = 8; gapX = 5;
        totalW = calcWidth(digitW, segT, gapX);
    }
    if (totalW > 308) {
        digitW = 29; digitH = 98; segT = 7; gapX = 4;
        totalW = calcWidth(digitW, segT, gapX);
    }

    int16_t curX   = (320 - totalW) / 2;
    int16_t startY = 56 + (180 - digitH) / 2;
    uint16_t litCol = flash ? COL_SEG_FLASH : COL_SEG_RED;

    for (size_t i = 0; i < line.length(); ++i) {
        char ch = line[i];
        int16_t gw = glyphWidth7Seg(ch, digitW, segT);
        if (ch == ':') {
            int16_t sq = segT + 1;
            tft.fillRect(curX, startY + (digitH * 28) / 100, sq, sq, litCol);
            tft.fillRect(curX, startY + (digitH * 64) / 100, sq, sq, litCol);
        } else if (ch != ' ') {
            drawSevenSegDigit(curX, startY, digitW, digitH, segT, ch, litCol, COL_SEG_GHOST);
        }
        int16_t stepGap = (i + 1 < line.length() && (line[i] == ':' || line[i + 1] == ':')) ? 3 : gapX;
        curX += gw + stepGap;
    }
}
} // namespace

void display_set_token(const char* text) {
    display.setToken(text ? text : "0000", true);
}

bool CydDisplay::begin(uint8_t brightnessPct) {
    mutex_ = xSemaphoreCreateMutex();
    if (!mutex_) return false;

    // 40 kHz ultrasonic PWM eliminates audible backlight buzz on the CYD speaker amp
    ledcSetup(BL_PWM_CH, 40000, 8);
    ledcAttachPin(PIN_TFT_BL, BL_PWM_CH);
    setBrightness(brightnessPct);

    tft.init();
    tft.invertDisplay(true);
    tft.setRotation(1); // Landscape 320x240
    tft.fillScreen(COL_BLACK);

    token_         = "0000";
    counterNum_    = "1";
    counterLabel_  = "COUNTER 01";
    statusText_    = "BOOT";
    uiInitialized_ = false;
    dirty_         = true;
    return true;
}

void CydDisplay::setInverted(bool invert) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        tft.invertDisplay(invert);
        uiInitialized_ = false;
        dirty_         = true;
        xSemaphoreGive(mutex_);
    }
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
        String nextTok = text ? String(text) : String("0000");
        nextTok.trim();
        if (nextTok.isEmpty() || nextTok == "---" || nextTok == "----") {
            nextTok = "0000";
        }

        if (counterNumText) {
            String c(counterNumText);
            c.trim();
            if (!c.isEmpty()) {
                int num = c.toInt();
                counterNum_ = num > 0 ? String(num) : c;
            }
        }

        token_ = nextTok;
        if (flash && nextTok != "0000") {
            flashActive_  = true;
            flashUntilMs_ = millis() + 1800;
            statusText_   = "CALLING";
        } else {
            flashActive_ = false;
            statusText_  = (nextTok == "0000") ? "READY" : "SERVING";
        }
        dirty_ = true;
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setCounterNumber(uint8_t counterNum) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        counterNum_ = String(counterNum == 0 ? 1 : counterNum);
        dirty_      = true;
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setCounterLabel(const char* counterLabel) {
    if (!mutex_ || !counterLabel) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        String next(counterLabel);
        next.trim();
        if (!next.isEmpty()) {
            counterLabel_ = next;
            String digits;
            for (size_t i = 0; i < next.length(); ++i) {
                if (isDigit(next[i])) digits += next[i];
            }
            if (!digits.isEmpty()) {
                int n = digits.toInt();
                counterNum_ = n > 0 ? String(n) : digits;
            }
            dirty_ = true;
        }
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
        }
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setAudioBusy(bool busy) {
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        audioBusy_ = busy;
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
    String out = "0000";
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
            statusText_  = (token_ == "0000") ? "READY" : "SERVING";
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
    String tok, ctrNum;
    bool flash = false;

    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        tok    = token_;
        ctrNum = counterNum_;
        flash  = flashActive_;
        dirty_ = false;
        xSemaphoreGive(mutex_);
    } else {
        return;
    }

    if (!uiInitialized_) {
        tft.fillScreen(COL_BLACK);

        // Sharp pure-white 1px header rectangle + bold FreeSansBold12pt7b typography (no dot)
        tft.drawRect(8, 8, 304, 42, TFT_WHITE);
        tft.setFreeFont(&FreeSansBold12pt7b);
        tft.setTextColor(TFT_WHITE, COL_BLACK);

        tft.setTextDatum(ML_DATUM);
        tft.drawString("Counter", 20, 29);

        tft.setTextDatum(MR_DATUM);
        tft.drawString("Now Serving", 300, 29);
        tft.setFreeFont(nullptr);

        lastMainDrawn  = "";
        lastFlashDrawn = false;
        uiInitialized_ = true;
    }

    // Main 7-Segment LED Board: "C1: 0000" (idle) or "C1: 0001" / "C1: A007"
    String mainLine = "C" + ctrNum + ": " + tok;
    if (mainLine != lastMainDrawn || flash != lastFlashDrawn) {
        renderSevenSegBoard(mainLine, flash);
        lastMainDrawn  = mainLine;
        lastFlashDrawn = flash;
    }
}

void CydDisplay::showBootInfoScreen(const BootDisplayInfo& info) {
    uiInitialized_ = false;
    tft.setFreeFont(nullptr);
    tft.fillScreen(COL_BOOT_BG);

    tft.fillRect(0, 0, 320, 30, COL_BOOT_CARD);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(COL_DOT_AUDIO, COL_BOOT_CARD);
    tft.drawString("QMS CYD BOOT INFO", 12, 15, 2);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(COL_BOOT_LABEL, COL_BOOT_CARD);
    tft.drawString("v" + info.fwVersion, 308, 15, 2);

    auto row = [](int16_t y, const char* key, const String& val, uint16_t valCol) {
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(COL_BOOT_LABEL, COL_BOOT_BG);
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
    row(178, "System:",   String("SD: ") + (info.sdReady ? "OK" : "NONE") + " | Reset: " + info.resetReason,
        info.resetReason == "BROWNOUT" ? COL_DOT_WAIT : COL_BOOT_LABEL);

    tft.drawFastHLine(12, 206, 296, COL_DIVIDER);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COL_DOT_ONLINE, COL_BOOT_BG);
    tft.drawString("Starting Counter Display...", 160, 222, 2);
}

void CydDisplay::showOtaProgress(const String& title, uint8_t pct) {
    uiInitialized_ = false;
    tft.setFreeFont(nullptr);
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
