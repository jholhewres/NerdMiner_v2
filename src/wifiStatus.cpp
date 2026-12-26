#include <Arduino.h>
#include <WiFi.h>

#include "wifiStatus.h"
#include "drivers/displays/display.h"

static const char* volatile lastError = nullptr;
static const char* volatile drawnError = nullptr;
static volatile bool portalOpen = false;

static const char* describeReason(uint8_t reason)
{
    switch (reason) {
        case WIFI_REASON_NO_AP_FOUND:
            return "WiFi: network not found (2.4 GHz only)";
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_MIC_FAILURE:
            return "WiFi: wrong password";
        case WIFI_REASON_ASSOC_LEAVE: // we disconnected on purpose
            return nullptr;
        default:
            return "WiFi: connection timed out";
    }
}

static void onDisconnected(arduino_event_id_t, arduino_event_info_t info)
{
    uint8_t reason = info.wifi_sta_disconnected.reason;
    const char* text = describeReason(reason);
    if (!text) return;
    if (text != lastError) Serial.printf("%s (reason %u)\n", text, reason);
    lastError = text;
}

static void onGotIp(arduino_event_id_t, arduino_event_info_t)
{
    lastError = nullptr;
}

void initWifiStatus()
{
    WiFi.onEvent(onDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(onGotIp, ARDUINO_EVENT_WIFI_STA_GOT_IP);
}

void setPortalOpen(bool open)
{
    drawnError = nullptr;
    portalOpen = open;
}

void showWifiErrorInPortal()
{
    const char* error = lastError;
    if (!portalOpen || !error || error == drawnError) return;
    drawnError = error;
    drawStatusMessage(error);
}
