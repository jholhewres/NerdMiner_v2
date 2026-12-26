#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include "serialConfig.h"
#include "wifiStatus.h"
#include "drivers/storage/nvMemory.h"
#include "drivers/storage/storage.h"

#define SERIAL_CONFIG_PREFIX "CONFIG "
#define SERIAL_CONFIG_MAX_LINE 768

extern nvMemory nvMem;

// Copies an optional JSON string, rejecting values that do not fit.
static bool copyField(JsonVariantConst value, char* dest, size_t size)
{
    if (value.isNull()) return true;
    const char* text = value.as<const char*>();
    if (!text || strlen(text) >= size) return false;
    strcpy(dest, text);
    return true;
}

static bool saveWifi(const char* ssid, const char* pass)
{
    wifi_config_t conf = {};
    size_t ssidLen = strlen(ssid);
    size_t passLen = strlen(pass);
    if (ssidLen == 0 || ssidLen > sizeof(conf.sta.ssid)) return false;
    if (passLen != 0 && (passLen < 8 || passLen > 63)) return false;

    memcpy(conf.sta.ssid, ssid, ssidLen);
    memcpy(conf.sta.password, pass, passLen);
    conf.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    conf.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    conf.sta.threshold.authmode = passLen ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    conf.sta.pmf_cfg.capable = true;

    if (!WiFi.enableSTA(true)) return false;
    esp_wifi_disconnect();
    bool ok = esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK
           && esp_wifi_set_config(WIFI_IF_STA, &conf) == ESP_OK;
    memset(&conf, 0, sizeof(conf));
    return ok;
}

// Returns nullptr on success, or a reason that never contains user data.
static const char* applyConfig(char* text)
{
    StaticJsonDocument<512> json;
    if (deserializeJson(json, text) || !json.is<JsonObject>()) return "invalid json";

    TSettings settings;
    nvMem.loadConfig(&settings);

    if (!json["pool"].isNull()) {
        const char* pool = json["pool"].as<const char*>();
        if (!pool || !*pool || strlen(pool) > 80) return "invalid pool";
        settings.PoolAddress = pool;
    }
    if (!json["port"].isNull()) {
        int port = json["port"].as<int>();
        if (port < 1 || port > 65535) return "invalid port";
        settings.PoolPort = port;
    }
    if (!json["tz"].isNull()) {
        if (!json["tz"].is<int>()) return "invalid tz";
        int tz = json["tz"].as<int>();
        if (tz < -12 || tz > 14) return "invalid tz";
        settings.Timezone = tz;
    }
    if (!json["stats"].isNull()) {
        if (!json["stats"].is<bool>()) return "invalid stats";
        settings.saveStats = json["stats"].as<bool>();
    }
    if (!copyField(json["btc"], settings.BtcWallet, sizeof(settings.BtcWallet))) return "invalid btc";
    if (!copyField(json["poolpass"], settings.PoolPassword, sizeof(settings.PoolPassword))) return "invalid poolpass";

    if (!json["ssid"].isNull() && !saveWifi(json["ssid"] | "", json["pass"] | "")) return "invalid wifi";
    if (!nvMem.saveConfig(&settings)) return "could not save";
    return nullptr;
}

static void handleLine(char* line)
{
    const size_t prefixLen = strlen(SERIAL_CONFIG_PREFIX);
    if (strncmp(line, SERIAL_CONFIG_PREFIX, prefixLen) != 0) return;

    const char* error = applyConfig(line + prefixLen);
    if (error) {
        Serial.printf("CONFIG ERROR: %s\n", error);
        return;
    }
    Serial.println("CONFIG OK, restarting");
    Serial.flush();
    delay(500);
    ESP.restart();
}

static void serialConfigTask(void*)
{
    static char line[SERIAL_CONFIG_MAX_LINE];
    size_t len = 0;
    bool overflow = false;

    while (true) {
        while (Serial.available() > 0) {
            int c = Serial.read();
            if (c < 0) break;
            if (c == '\r') continue;
            if (c != '\n') {
                if (len < sizeof(line) - 1) line[len++] = (char)c;
                else overflow = true;
                continue;
            }
            line[len] = 0;
            if (overflow) Serial.println("CONFIG ERROR: line too long");
            else handleLine(line);
            memset(line, 0, sizeof(line));
            len = 0;
            overflow = false;
        }
        showWifiErrorInPortal();
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

void startSerialConfig()
{
    xTaskCreatePinnedToCore(serialConfigTask, "SerialCfg", 6144, NULL, 4, NULL, 1);
}
