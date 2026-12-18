// Clock.cpp

#include <Clock.h>
#include <PixelFont.h>
#include <WebUi.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static const time_t CLOCK_SET_AFTER = 1735689600;      // 1 Jan 2025: an earlier clock has not been set yet

static const unsigned long TEMP_REFRESH_MS = 15UL * 60 * 1000;      // Open-Meteo updates its current values every 15 minutes
static const unsigned long TEMP_RETRY_MS   = 60UL * 1000;           // after a failed request
static const unsigned long TEMP_STALE_MS   = 60UL * 60 * 1000;      // a reading this old is shown as "--"

static const char* const DAY_NAMES[7]    = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char* const MONTH_NAMES[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

// ---------------------------- the time --------------------------------------
void Clock::begin() {
    // Sets the zone and keeps the clock in step over Wi-Fi.
    configTzTime(_timeZone, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
}

bool Clock::now(struct tm& t) {
    time_t secs = time(nullptr);
    if (secs < CLOCK_SET_AFTER) return false;
    localtime_r(&secs, &t);
    return true;
}

bool Clock::setTime(time_t secs) {
    if (secs < CLOCK_SET_AFTER) return false;
    struct timeval tv = {secs, 0};
    settimeofday(&tv, nullptr);
    return true;
}

bool Clock::validTimeZone(const char* tz) {
    size_t n = strlen(tz);
    if (n < 3 || n >= TZ_LENGTH) return false;
    if (!isalpha((unsigned char)tz[0]) && tz[0] != '<') return false;
    for (size_t i = 0; i < n; i++) if (isspace((unsigned char)tz[i])) return false;
    return true;
}

bool Clock::setTimeZone(const char* posixTz) {
    if (!validTimeZone(posixTz)) return false;
    strlcpy(_timeZone, posixTz, sizeof(_timeZone));
    setenv("TZ", _timeZone, 1);
    tzset();
    return true;
}

// ---------------------------- what is shown ---------------------------------
void Clock::setItems(bool date, bool time, bool temperature) {
    _showDate = date;
    _showTime = time;
    _showTemp = temperature;
}

bool Clock::setDateFormat(uint8_t format) {
    if (format >= NUM_DATE_FORMATS) return false;
    _dateFormat = format;
    return true;
}

// Date text, always the same number of characters for a given format (day and month numbers are zero-padded).
void Clock::buildDate(const struct tm& t, char* out, size_t n, bool compact) const {
    int d = t.tm_mday, m = t.tm_mon + 1, y = (t.tm_year + 1900) % 100;
    if (compact) {      // 25.11, or 11.25 when one of the US date formats (6 and 7) is chosen
        bool us = _dateFormat == 6 || _dateFormat == 7;
        snprintf(out, n, "%02d.%02d", us ? m : d, us ? d : m);
        return;
    }
    const char* dow = DAY_NAMES[(unsigned)t.tm_wday % 7];
    const char* mon = MONTH_NAMES[(unsigned)t.tm_mon % 12];
    switch (_dateFormat) {
        default:
        case 0: snprintf(out, n, "%02d %s", d, mon); break;            // 25 NOV
        case 1: snprintf(out, n, "%s %02d", dow, d); break;            // WED 25
        case 2: snprintf(out, n, "%s %02d %s", dow, d, mon); break;    // WED 25 NOV
        case 3: snprintf(out, n, "%s %02d", mon, d); break;            // NOV 25
        case 4: snprintf(out, n, "%02d/%02d", d, m); break;            // 25/11
        case 5: snprintf(out, n, "%02d/%02d/%02d", d, m, y); break;    // 25/11/26
        case 6: snprintf(out, n, "%02d/%02d", m, d); break;            // 11/25
        case 7: snprintf(out, n, "%02d/%02d/%02d", m, d, y); break;    // 11/25/26
    }
}

// Columns a character's cell takes, and a whole string of cells (one blank column between them).
static uint8_t cellWidth(char ch) {
    switch (ch) {
        case ':': return 1;
        case ' ': return 2;
        case '/': case '-': case '*': return 3;
        default:  return 4;
    }
}

static uint8_t cellsWidth(const char* s) {
    uint8_t w = 0;
    for (const char* p = s; *p; p++) w += cellWidth(*p) + (p != s ? 1 : 0);
    return w;
}

uint16_t Clock::dateColsFor(bool compact) const {
    if (compact) return COMPACT_COLS;
    struct tm sample = {};
    sample.tm_mday = 1;
    char s[24];
    buildDate(sample, s, sizeof(s), false);      // the chosen format, drawn the ordinary way
    return cellsWidth(s);
}

uint16_t Clock::layoutWidth() const {
    uint16_t w = 0;
    if (_showDate) w += dateCols();
    if (_showTemp) w += (_showDate ? gapAfterDate() : 0) + TEMP_COLS;
    if (_showTime) w += (_showTemp ? SEG_GAP : _showDate ? gapAfterDate() : 0) + TIME_COLS;
    return w;
}

// ---------------------------- temperature -----------------------------------
bool Clock::wifiJoined() { return !WebUi::accessPointMode() && WiFi.status() == WL_CONNECTED; }

void Clock::task(void* self) {
    static_cast<Clock*>(self)->request();
    vTaskDelete(nullptr);
}

void Clock::request() {
    char url[160];
    snprintf(url, sizeof(url), "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m", _fetchLat, _fetchLon);
    uint8_t err = 1;
    {
        WiFiClientSecure client;
        client.setInsecure();                 // only a temperature is fetched, so the server's certificate is not checked
        HTTPClient http;
        http.setConnectTimeout(5000);
        http.setTimeout(5000);
        if (http.begin(client, url)) {
            if (http.GET() == 200) {
                String body = http.getString();
                JsonDocument doc;
                if (!deserializeJson(doc, body) && doc["current"]["temperature_2m"].is<float>()) {
                    _celsius = doc["current"]["temperature_2m"].as<float>();
                    _readAtMs = millis();
                    _have = true;
                    err = 0;
                } else {
                    err = 2;
                }
            }
            http.end();
        }
    }
    _error = err;
    _fetching = false;
}

void Clock::service(bool wanted, bool carriageIdle) {
    if (!wanted || !_showTemp || !wifiJoined() || _fetching) return;
    bool moved = fabsf(_latitude - _forLat) > 0.0001f || fabsf(_longitude - _forLon) > 0.0001f;
    unsigned long interval = (_have && _error == 0) ? TEMP_REFRESH_MS : TEMP_RETRY_MS;
    if (_tried && !moved && millis() - _attemptMs < interval) return;
    if (!carriageIdle) return;
    if (moved) _have = false;                // the old reading was for somewhere else
    _forLat = _fetchLat = _latitude;
    _forLon = _fetchLon = _longitude;
    _tried = true;
    _attemptMs = millis();
    _fetching = true;
    if (xTaskCreatePinnedToCore(task, "temperature", 10240, this, 1, nullptr, 0) != pdPASS) {
        _fetching = false;
        _error = 1;
    }
}

bool Clock::temperature(int& value) const {
    if (!_have || millis() - _readAtMs > TEMP_STALE_MS) return false;
    float c = _celsius;
    float v = _fahrenheit ? c * 9.0f / 5.0f + 32.0f : c;
    long r = lroundf(v);
    value = (int)(r < -99 ? -99 : r > 199 ? 199 : r);
    return true;
}

void Clock::buildTemperature(char* out, size_t n) const {
    int v;
    char unit = _fahrenheit ? 'F' : 'C';
    if (temperature(v)) snprintf(out, n, "%d*%c", v, unit);
    else snprintf(out, n, "--*%c", unit);
}

// ---------------------------- drawing ---------------------------------------
// One fixed cell per character from `col`, centring narrow characters (such as 1) in their cell.
void Clock::drawCells(const char* s, uint8_t col, uint16_t* pattern, uint8_t maxCols, uint8_t numRows, uint8_t textRow) const {
    for (const char* p = s; *p; p++) {
        const Glyph* g = findGlyph(*p);
        if (!g) g = findGlyph('?');
        uint8_t cell = cellWidth(*p), w = glyphWidth(g);
        uint8_t offset = w < cell ? (cell - w + 1) / 2 : 0;
        for (uint8_t x = 0; x < w; x++)
            for (uint8_t r = 0; r < TEXT_ROWS; r++)
                if (g->rows[r][x] == '#' && textRow - 1 + r < numRows && col + offset + x < maxCols)
                    pattern[col + offset + x] |= (uint16_t)(1u << (textRow - 1 + r));
        col += cell + 1;
    }
}

// The compact date's digits: 3 columns by 5 rows, in the style of a seven-segment display. '#' is a lit segment.
static const char* const SEG_DIGITS[10][5] = {
    {"###", "#.#", "#.#", "#.#", "###"},   // 0
    {"..#", "..#", "..#", "..#", "..#"},   // 1
    {"###", "..#", "###", "#..", "###"},   // 2
    {"###", "..#", "###", "..#", "###"},   // 3
    {"#.#", "#.#", "###", "..#", "..#"},   // 4
    {"###", "#..", "###", "..#", "###"},   // 5
    {"###", "#..", "###", "#.#", "###"},   // 6
    {"###", "..#", "..#", "..#", "..#"},   // 7
    {"###", "#.#", "###", "#.#", "###"},   // 8
    {"###", "#.#", "###", "..#", "###"},   // 9
};

// A solid 19 x 7 block (the 1 pixel border is part of it) with "DD.MM" cut out of it, so the digits are the pixels that stay
// unflipped. Digits are 3 columns wide with 1 between them; the '.' is a single pixel on the bottom row, 1 column either side.
void Clock::drawCompactDate(const char* s, uint8_t col, uint16_t* pattern, uint8_t maxCols, uint8_t numRows, uint8_t textRow) const {
    auto rowBit = [&](uint8_t r) -> uint16_t { return textRow - 1 + r < numRows ? (uint16_t)(1u << (textRow - 1 + r)) : 0; };
    uint16_t block = 0;
    for (uint8_t r = 0; r < COMPACT_ROWS; r++) block |= rowBit(r);
    for (uint8_t x = 0; x < COMPACT_COLS && col + x < maxCols; x++) pattern[col + x] |= block;

    uint8_t x = 1;                                   // inside the left border
    for (const char* p = s; *p; p++) {
        if (*p == '.') {
            if (col + x < maxCols) pattern[col + x] &= (uint16_t)~rowBit(5);       // the bottom row of the digits
            x += 2;
            continue;
        }
        if (*p < '0' || *p > '9') continue;
        const char* const* rows = SEG_DIGITS[*p - '0'];
        for (uint8_t dx = 0; dx < 3; dx++)
            for (uint8_t r = 0; r < 5; r++)
                if (rows[r][dx] == '#' && col + x + dx < maxCols) pattern[col + x + dx] &= (uint16_t)~rowBit(r + 1);
        x += 4;
    }
}

void Clock::render(const struct tm& t, uint16_t* pattern, uint8_t maxCols, uint8_t numCols, uint8_t numRows, uint8_t textRow, uint8_t textAlign) {
    char date[24] = "", clk[8] = "", temp[12] = "";
    if (_showDate) buildDate(t, date, sizeof(date), _compact);
    if (_showTime) snprintf(clk, sizeof(clk), "%02d:%02d", t.tm_hour, t.tm_min);
    if (_showTemp) buildTemperature(temp, sizeof(temp));

    _text[0] = 0;
    for (const char* part : {date, temp, clk}) {
        if (!*part) continue;
        if (_text[0]) strlcat(_text, "  ", sizeof(_text));
        strlcat(_text, part, sizeof(_text));
    }

    for (uint8_t c = 0; c < maxCols; c++) pattern[c] = 0;
    int total = layoutWidth();
    int start = textAlign == 1 ? (numCols - total) / 2 : textAlign == 2 ? numCols - total : 0;
    uint8_t col = (uint8_t)(start < 0 ? 0 : start);
    if (_showDate) {
        if (_compact) drawCompactDate(date, col, pattern, maxCols, numRows, textRow);
        else drawCells(date, col, pattern, maxCols, numRows, textRow);
        col += dateCols() + gapAfterDate();
    }
    if (_showTemp) {
        uint8_t w = cellsWidth(temp);
        drawCells(temp, col + (w < TEMP_COLS ? TEMP_COLS - w : 0), pattern, maxCols, numRows, textRow);
        col += TEMP_COLS + SEG_GAP;
    }
    if (_showTime) drawCells(clk, col, pattern, maxCols, numRows, textRow);
}
