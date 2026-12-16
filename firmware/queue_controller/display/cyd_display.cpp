#include "cyd_display.h"
#include "../config/pins.h"
#include "../config/device_config.h"
#include <TFT_eSPI.h>

namespace {
TFT_eSPI tft = TFT_eSPI();
constexpr uint8_t BL_PWM_CH = 0;

// Minimal Commercial Dark QMS Palette
constexpr uint16_t COL_BG        = 0x0842; // Obsidian (#090D16)
constexpr uint16_t COL_TOPBAR    = 0x10A3; // Dark slate (#111827)
constexpr uint16_t COL_BORDER    = 0x2145; // Subtle hairline (#1F2937)
constexpr uint16_t COL_LED_PANEL = 0x0000; // Deep matte LED window
constexpr uint16_t COL_SEG_GHOST = 0x10C4; // Dim unlit LED ghost segment
constexpr uint16_t COL_SEG_ON    = 0x07EC; // Crisp Emerald LED (#10B981)
constexpr uint16_t COL_SEG_CALL  = 0xFEA0; // Bright Amber-Gold during active call
constexpr uint16_t COL_CYAN      = 0x3E7F; // Soft Sky Cyan
constexpr uint16_t COL_WARN      = 0xFD20; // Amber
constexpr uint16_t COL_ERR       = 0xF9A6; // Soft Coral Red
constexpr uint16_t COL_MUTED     = 0x8C71; // Cool Slate Text

String lastTokenDrawn;
String lastStatusDrawn;
String lastCounterDrawn;
String lastRightTopDrawn;
String lastBottomLeftDrawn;
String lastBottomRightDrawn;
bool   lastHighlightDrawn = false;
uint16_t lastDotColDrawn  = 0;

// Segment bitmask: bit 0=A(top), 1=B(top-right), 2=C(bot-right), 3=D(bot), 4=E(bot-left), 5=F(top-left), 6=G(mid)
uint8_t sevenSegMask(char ch) {
    char c = toupper(static_cast<unsigned char>(ch));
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
    int16_t gap = 2;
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

void renderSevenSegToken(const String& rawToken, bool highlight) {
    constexpr int16_t boxX = 12;
    constexpr int16_t boxY = 46;
    constexpr int16_t boxW = 296;
    constexpr int16_t boxH = 148;

    tft.fillRoundRect(boxX, boxY, boxW, boxH, 8, COL_LED_PANEL);
    tft.drawRoundRect(boxX, boxY, boxW, boxH, 8, highlight ? COL_SEG_CALL : COL_BORDER);

    String tok = rawToken;
    tok.trim();
    if (tok.isEmpty()) tok = "---";
    if (tok.length() > 6) tok = tok.substring(0, 6);

    uint8_t slots = tok.length() <= 4 ? 4 : static_cast<uint8_t>(tok.length());
    while (tok.length() < slots) {
        tok = " " + tok;
    }

    int16_t digitW = (slots <= 4) ? 56 : (slots == 5 ? 44 : 36);
    int16_t digitH = (slots <= 4) ? 98 : 86;
    int16_t segT   = (slots <= 4) ? 10 : 8;
    int16_t gapX   = (slots <= 4) ? 14 : 9;

    int16_t totalW = slots * digitW + (slots - 1) * gapX;
    int16_t startX = boxX + (boxW - totalW) / 2;
    int16_t startY = boxY + 34;

    uint16_t litColor = highlight ? COL_SEG_CALL : COL_SEG_ON;
    for (uint8_t i = 0; i < slots; ++i) {
        drawSevenSegDigit(
            startX + i * (digitW + gapX),
            startY,
            digitW,
            digitH,
            segT,
            tok[i],
            litColor,
            COL_SEG_GHOST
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
    tft.fillScreen(COL_BG);

    // Boot state MUST clear to "---", never a stale fake number like 000
    token_         = "---";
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
    if (!mutex_) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        String next = text ? String(text) : String("---");
        next.trim();
        if (next.isEmpty()) next = "---";
        if (next != token_ || flash) {
            token_ = next;
            if (flash) {
                flashActive_  = true;
                flashUntilMs_ = millis() + 2500;
                statusText_   = "CALLING";
            } else {
                statusText_   = "SERVING";
            }
            dirty_ = true;
        }
        xSemaphoreGive(mutex_);
    }
}

void CydDisplay::setCounterLabel(const char* counterLabel) {
    if (!mutex_ || !counterLabel) return;
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        String next(counterLabel);
        next.trim();
        if (!next.isEmpty() && next != counterLabel_) {
            counterLabel_ = next;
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
        String next(statusText);
        if (next != statusText_) {
            statusText_ = next;
            dirty_      = true;
        }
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
    String tok, ctr, stat, ssid, ip;
    bool cliOk = false, macLock = false, authLock = false, busy = false, flash = false;

    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        tok      = token_;
        ctr      = counterLabel_;
        stat     = statusText_;
        ssid     = apSsid_;
        ip       = apIp_;
        cliOk    = clientConnected_;
        macLock  = macLocked_;
        authLock = authLocked_;
        busy     = audioBusy_;
        flash    = flashActive_;
        dirty_   = false;
        xSemaphoreGive(mutex_);
    } else {
        return;
    }

    if (!uiInitialized_) {
        tft.fillScreen(COL_BG);
        tft.fillRect(0, 0, 320, 36, COL_TOPBAR);
        tft.drawFastHLine(0, 36, 320, COL_BORDER);
        tft.fillRect(0, 204, 320, 36, COL_TOPBAR);
        tft.drawFastHLine(0, 204, 320, COL_BORDER);

        lastTokenDrawn       = "";
        lastStatusDrawn      = "";
        lastCounterDrawn     = "";
        lastRightTopDrawn    = "";
        lastBottomLeftDrawn  = "";
        lastBottomRightDrawn = "";
        lastDotColDrawn      = 0;
        uiInitialized_       = true;
    }

    String badge;
    uint16_t dotCol;
    if (authLock) {
        badge  = "LOCKED";
        dotCol = COL_ERR;
    } else if (cliOk) {
        badge  = "ONLINE";
        dotCol = COL_SEG_ON;
    } else {
        badge  = "WAIT PC";
        dotCol = COL_WARN;
    }

    if (ctr != lastCounterDrawn || badge != lastRightTopDrawn || dotCol != lastDotColDrawn) {
        tft.fillRect(0, 0, 320, 35, COL_TOPBAR);
        tft.setTextDatum(ML_DATUM);
        tft.setTextColor(TFT_WHITE, COL_TOPBAR);
        tft.drawString(ctr, 12, 18, 4);

        tft.fillCircle(232, 18, 4, dotCol);
        tft.setTextDatum(ML_DATUM);
        tft.setTextColor(dotCol, COL_TOPBAR);
        tft.drawString(badge, 242, 18, 2);

        lastCounterDrawn  = ctr;
        lastRightTopDrawn = badge;
        lastDotColDrawn   = dotCol;
    }

    String effectiveStatus = busy ? "AUDIO" : stat;
    if (tok != lastTokenDrawn || effectiveStatus != lastStatusDrawn || flash != lastHighlightDrawn) {
        renderSevenSegToken(tok, flash);

        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(busy ? COL_CYAN : (flash ? COL_SEG_CALL : COL_MUTED), COL_LED_PANEL);
        tft.drawString(effectiveStatus, 24, 54, 2);

        tft.setTextDatum(TR_DATUM);
        tft.setTextColor(COL_MUTED, COL_LED_PANEL);
        tft.drawString("TOKEN", 296, 54, 2);

        lastTokenDrawn     = tok;
        lastStatusDrawn    = effectiveStatus;
        lastHighlightDrawn = flash;
    }

    String bLeft  = ssid + " " + ip;
    String bRight = macLock ? "MAC LOCK" : "PAIR OPEN";
    if (bLeft != lastBottomLeftDrawn || bRight != lastBottomRightDrawn) {
        tft.fillRect(0, 205, 320, 35, COL_TOPBAR);
        tft.setTextDatum(ML_DATUM);
        tft.setTextColor(COL_CYAN, COL_TOPBAR);
        tft.drawString(bLeft, 10, 222, 2);

        tft.setTextDatum(MR_DATUM);
        tft.setTextColor(macLock ? COL_SEG_ON : COL_WARN, COL_TOPBAR);
        tft.drawString(bRight, 310, 222, 2);

        lastBottomLeftDrawn  = bLeft;
        lastBottomRightDrawn = bRight;
    }
}

void CydDisplay::showBootBanner(const String& apSsid, const String& apIp) {
    uiInitialized_ = false;
    tft.fillScreen(COL_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COL_CYAN, COL_BG);
    tft.drawString("QMS CYD NODE", 160, 74, 4);
    tft.setTextColor(TFT_WHITE, COL_BG);
    tft.drawString("AP: " + apSsid + " (" + apIp + ")", 160, 114, 2);
    tft.setTextColor(COL_MUTED, COL_BG);
    tft.drawString("v" + String(FW_VERSION_STR) + "  |  16kHz PCM  |  TWDT 5s", 160, 144, 2);
}

void CydDisplay::showOtaProgress(const String& title, uint8_t pct) {
    uiInitialized_ = false;
    tft.fillScreen(COL_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COL_CYAN, COL_BG);
    tft.drawString(title, 160, 82, 4);

    tft.drawRect(30, 120, 260, 24, TFT_WHITE);
    int barW = map(constrain(pct, 0, 100), 0, 100, 0, 256);
    tft.fillRect(32, 122, barW, 20, COL_SEG_ON);

    tft.setTextColor(TFT_WHITE, COL_BG);
    tft.drawString(String(pct) + "%", 160, 165, 4);
}
