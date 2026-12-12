#include "admin_portal.h"
#include <WiFi.h>
#include <WebServer.h>

namespace {
constexpr const char* AP_SSID = "E1001_Bus_Setup";

String htmlEscape(const String& s) {
    String out = s;
    out.replace("&", "&amp;");
    out.replace("<", "&lt;");
    out.replace(">", "&gt;");
    out.replace("\"", "&quot;");
    return out;
}
} // namespace

void AdminPortal::run(ConfigManager& configMgr, AppConfig& cfg, uint32_t timeoutMs) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID);

    WebServer server(80);
    bool saved = false;
    unsigned long lastActivityMs = millis();

    server.on("/", HTTP_GET, [&]() {
        lastActivityMs = millis();
        String html = F(
            "<!DOCTYPE html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>E1001 Bus Dashboard Setup</title>"
            "<style>body{font-family:sans-serif;max-width:520px;margin:20px auto;padding:0 12px;}"
            "input,select{width:100%;padding:6px;margin:4px 0 10px;box-sizing:border-box;}"
            ".slot{border:1px solid #ccc;padding:10px;margin-bottom:10px;border-radius:4px;}"
            "button{padding:10px 18px;font-size:16px;}</style></head><body>"
            "<h2>E1001 Bus Dashboard Setup</h2>"
            "<form method='POST' action='/save'>"
            "<label>Wi-Fi SSID</label><input name='ssid' value='"
        );
        html += htmlEscape(cfg.wifiSsid);
        html += F("'><label>Wi-Fi Password</label><input type='password' name='pass' value='");
        html += htmlEscape(cfg.wifiPass);
        html += F("'>");

        for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
            html += "<div class='slot'><strong>Slot " + String(i + 1) + "</strong><br>";
            html += "<label>Operator</label><select name='op" + String(i) + "'>";
            html += "<option value=''" + String(cfg.slots[i].operatorCode == "" ? " selected" : "") + ">-- Unused --</option>";
            html += "<option value='KMB'" + String(cfg.slots[i].operatorCode == "KMB" ? " selected" : "") + ">KMB</option>";
            html += "<option value='CTB'" + String(cfg.slots[i].operatorCode == "CTB" ? " selected" : "") + ">CTB</option>";
            html += "</select>";
            html += "<label>Route</label><input name='rt" + String(i) + "' value='" + htmlEscape(cfg.slots[i].route) + "'>";
            html += "<label>Stop ID</label><input name='st" + String(i) + "' value='" + htmlEscape(cfg.slots[i].stopId) + "'>";
            html += "<label>Stop Alias (1 Chinese char, e.g. 翠 / 樂)</label><input name='lb" + String(i) + "' maxlength='1' value='" + htmlEscape(cfg.slots[i].stopLabel) + "'>";
            html += "</div>";
        }

        html += F("<button type='submit'>Save &amp; Reboot</button></form></body></html>");
        server.send(200, "text/html", html);
    });

    server.on("/save", HTTP_POST, [&]() {
        if (server.hasArg("ssid")) cfg.wifiSsid = server.arg("ssid");
        if (server.hasArg("pass")) cfg.wifiPass = server.arg("pass");

        for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
            String opArg = "op" + String(i);
            String rtArg = "rt" + String(i);
            String stArg = "st" + String(i);
            String lbArg = "lb" + String(i);
            cfg.slots[i].operatorCode = server.hasArg(opArg) ? server.arg(opArg) : "";
            cfg.slots[i].route = server.hasArg(rtArg) ? server.arg(rtArg) : "";
            cfg.slots[i].stopId = server.hasArg(stArg) ? server.arg(stArg) : "";
            cfg.slots[i].stopLabel = server.hasArg(lbArg) ? truncateOneUtf8Char(server.arg(lbArg)) : "";
            cfg.slots[i].route.trim();
            cfg.slots[i].stopId.trim();
        }

        configMgr.save(cfg);
        server.send(200, "text/html", "<html><body><h3>Saved! Rebooting...</h3></body></html>");
        saved = true;
    });

    server.begin();
    while (!saved) {
        server.handleClient();
        if (timeoutMs > 0 && (millis() - lastActivityMs >= timeoutMs)) {
            Serial.println("[AdminPortal] Timed out waiting for setup; continuing...");
            server.stop();
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_OFF);
            return;
        }
        delay(10);
    }
    delay(500);
    ESP.restart();
}
