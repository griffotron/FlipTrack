// WebUi.h

#ifndef _WEBUI_h
#define _WEBUI_h

#include <Arduino.h>
#include <ArduinoJson.h>

// The web interface. Serves the Svelte page (built from ./ui) and talks to it over a WebSocket at /ws:
//   browser -> board   one text frame per console command, exactly as typed into the serial monitor
//   board -> browser   JSON objects: {"t":"log",...} console output, {"t":"status",...}, {"t":"pattern",...}
//
// The WebSocket callbacks run on the network task, so they never touch the carriage: commands are queued and the main
// loop picks them up with nextCommand(). Call service() from loop().
namespace WebUi {
    static const size_t COMMAND_LENGTH = 256;      // 'draw print' + 64 columns x 3 hex digits fits

    // Joins the Wi-Fi network from include/wifi_creds.h (WIFI_SSID / WIFI_PASSWORD), or if there is none or it fails
    // within 10 s, starts the board's own access point. Then starts the web server and mDNS (<hostname>.local).
    void begin(const char* hostname);
    void service();

    bool nextCommand(char* out, size_t capacity);   // pops the oldest command from a browser, false if none
    size_t clientCount();                           // browsers currently connected
    bool takeNewClient();                           // true once after a browser connects: send it the full state
    bool accessPointMode();
    String ip();

    void broadcast(const JsonDocument& doc);        // to every browser
}

#endif
