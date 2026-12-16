#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Hardware-abstracted token display API required by system architecture
void display_set_token(const char* text);

class CydDisplay {
public:
    bool begin(uint8_t brightnessPct = 100);
    void setBrightness(uint8_t brightnessPct);

    // Thread-safe state setters (callable from Core 0 HTTP/WS handlers)
    void setToken(const char* text, bool flash = false);
    void setCounterLabel(const char* counterLabel);
    void setNetworkState(const char* apSsid, const char* apIp, bool clientConnected, bool macLocked, bool authLocked);
    void setAudioBusy(bool busy);
    void setStatusText(const char* statusText);

    // Must be called from Core 1 display/main loop (non-blocking)
    void service();

    void showOtaProgress(const String& title, uint8_t pct);
    void showBootBanner(const String& apSsid, const String& apIp);

    String getCurrentToken() const;

private:
    void renderDashboard();

    SemaphoreHandle_t mutex_ = nullptr;
    bool dirty_              = true;
    bool uiInitialized_      = false;

    String token_            = "---";
    String counterLabel_     = "COUNTER 01";
    String statusText_       = "READY";
    String apSsid_           = "TOK-DISPLAY-01";
    String apIp_             = "192.168.147.1";
    bool   clientConnected_  = false;
    bool   macLocked_        = false;
    bool   authLocked_       = false;
    bool   audioBusy_        = false;
    bool   flashActive_      = false;
    uint32_t flashUntilMs_   = 0;
};

extern CydDisplay display;
