// WebUi.cpp

#include <WiFi.h>
#include <ESPmDNS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include "WebUi.h"
#include "Console.h"
#include "ui/index_gz.h"       // generated from ./ui by prebuild-ui.py

// Wi-Fi credentials live in include/wifi_creds.h, which is not committed. It may define WIFI_SSID and WIFI_PASSWORD, or
// SSID and PASSWORD as in the MotionControllerESP32 project. Without it the board just runs its own access point.
#if __has_include("wifi_creds.h")
  #include "wifi_creds.h"
  #if !defined(WIFI_SSID) && defined(SSID)
    #define WIFI_SSID SSID
    #define WIFI_PASSWORD PASSWORD
  #endif
#endif

static const char* AP_SSID     = "FlipTrack";
static const char* AP_PASSWORD = "fliptrack";     // at least 8 characters for WPA2
static const unsigned long WIFI_TIMEOUT_MS = 10000;

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");

static QueueHandle_t commandQueue = nullptr;
static volatile bool newClient = false;
static bool apMode = false;

namespace {

void onSocketEvent(AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        newClient = true;
    } else if (type == WS_EVT_DATA) {
        // Commands are short, so only whole single-frame text messages are accepted.
        AwsFrameInfo* info = (AwsFrameInfo*)arg;
        if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;

        char line[WebUi::COMMAND_LENGTH];
        size_t n = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
        memcpy(line, data, n);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) n--;
        line[n] = 0;
        if (n) xQueueSend(commandQueue, line, 0);      // dropped if the queue is full
    }
}

// Console output, line by line, to the browsers.
void sendLog(const char* line, size_t) {
    if (ws.count() == 0 || !ws.availableForWriteAll()) return;
    JsonDocument doc;
    doc["t"] = "log";
    doc["m"] = line;
    WebUi::broadcast(doc);
}

}  // namespace

namespace WebUi {

void begin(const char* hostname) {
    commandQueue = xQueueCreate(8, COMMAND_LENGTH);

    bool connected = false;
#ifdef WIFI_SSID
    WiFi.setHostname(hostname);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Console.printf("Connecting to Wi-Fi '%s'", WIFI_SSID);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) {
        delay(250);
        Console.print('.');
    }
    Console.println();
    connected = WiFi.status() == WL_CONNECTED;
#endif

    if (!connected) {
        WiFi.mode(WIFI_AP);
        WiFi.softAP(AP_SSID, AP_PASSWORD);
        apMode = true;
        Console.printf("Wi-Fi: own access point '%s' (password '%s')\n", AP_SSID, AP_PASSWORD);
    }
    Console.printf("Web UI: http://%s/  or  http://%s.local/\n", ip().c_str(), hostname);

    if (MDNS.begin(hostname)) MDNS.addService("http", "tcp", 80);

    ws.onEvent(onSocketEvent);
    server.addHandler(&ws);

    auto serveIndex = [](AsyncWebServerRequest* request) {
        AsyncWebServerResponse* response = request->beginResponse(200, "text/html", index_gz, index_gz_len);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    };
    server.on("/", HTTP_GET, serveIndex);
    server.on("/index.html", HTTP_GET, serveIndex);
    server.onNotFound([](AsyncWebServerRequest* request) { request->send(404, "text/plain", "Not found"); });
    server.begin();

    Console.setSink(sendLog);      // from here on the browsers see everything the serial monitor sees
}

void service() {
    static unsigned long lastCleanup = 0;
    if (millis() - lastCleanup >= 1000) {
        lastCleanup = millis();
        ws.cleanupClients();
    }
}

bool nextCommand(char* out, size_t capacity) {
    if (!commandQueue) return false;
    char line[COMMAND_LENGTH];
    if (xQueueReceive(commandQueue, line, 0) != pdTRUE) return false;
    strlcpy(out, line, capacity);
    return true;
}

size_t clientCount() { return ws.count(); }

bool takeNewClient() {
    bool v = newClient;
    newClient = false;
    return v;
}

bool accessPointMode() { return apMode; }

String ip() { return apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString(); }

void broadcast(const JsonDocument& doc) {
    if (ws.count() == 0) return;
    String json;
    serializeJson(doc, json);
    ws.textAll(json);
}

}  // namespace WebUi
