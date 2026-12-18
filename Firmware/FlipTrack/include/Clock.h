// Clock.h

#ifndef _CLOCK_h
#define _CLOCK_h

#include <Arduino.h>
#include <time.h>

// The date, the time and the outside temperature, ready to be drawn on the display.
//
//  - The local time: the time zone, and whether the board's clock has been set (by NTP over Wi-Fi, or by hand).
//  - Which of the date, temperature and time are shown (left to right in that order), the date format and the temperature unit.
//  - The temperature itself, read from Open-Meteo for a latitude and longitude. The request is made by a short-lived task on the
//    other core, so waiting for the internet never holds up the main loop.
//  - render(): lays the parts out as pixel columns. Every character has a fixed-width cell, so a digit changing never moves the
//    others, and the temperature sits in a fixed field with its unit at the right-hand end.
//
// Nothing here knows about the carriage: main.cpp decides when to draw, and how much of the display to wipe and redraw.
class Clock {
    public:
        static const uint8_t NUM_DATE_FORMATS = 8;   // the web page lists the same ones, in the same order
        static const uint8_t TIME_COLS = 21;         // "HH:MM": 4 digits of 4 columns, a 1 column colon, 1 column between each
        static const uint8_t TEMP_COLS = 23;         // room for "-99*C" or "199*F"; the text is right-aligned in it
        static const uint8_t SEG_GAP = 3;            // blank columns between the date, the time and the temperature
        static const uint8_t COMPACT_COLS = 19;      // the compact date "DD.MM": 17 columns of digits inside a 1 column border
        static const uint8_t COMPACT_GAP = 2;        // blank columns after the compact date (it has its own border, so it needs less room)
        static const uint8_t COMPACT_ROWS = 7;       // 5 rows of digits inside a 1 row border
        static const size_t  TZ_LENGTH = 48;         // longest time zone string, with its terminator

        // Sets the time zone and starts keeping the clock in step over Wi-Fi (NTP) when there is a connection.
        void begin();

        // ---- the time ----
        bool        now(struct tm& t);               // the local time, or false while the clock has not been set
        bool        setTime(time_t secs);            // by hand; false if it is before 2025 (an unset clock)
        const char* timeZone() const { return _timeZone; }
        bool        setTimeZone(const char* posixTz);    // POSIX TZ string such as GMT0BST,M3.5.0/1,M10.5.0; false if not valid
        static bool validTimeZone(const char* posixTz);

        // ---- what is shown ----
        void setItems(bool date, bool time, bool temperature);
        bool showDate() const { return _showDate; }
        bool showTime() const { return _showTime; }
        bool showTemperature() const { return _showTemp; }
        uint8_t dateFormat() const { return _dateFormat; }
        bool    setDateFormat(uint8_t format);       // 0 to NUM_DATE_FORMATS - 1
        uint16_t dateCols() const { return dateColsFor(_compact); }     // columns the date takes as it is drawn now
        uint16_t dateColsFor(bool compact) const;    // ... in the current format, or compact
        uint16_t layoutWidth() const;                // columns the parts that are switched on take, with the gaps

        // Compact date: "DD.MM" (or "MM.DD" when a US date format is chosen) in 3 x 5 pixel digits, light on dark: a solid block
        // with the digits cut out of it. It takes the place of the chosen date format, saving columns.
        bool compact() const { return _compact; }
        void setCompact(bool c) { _compact = c; }

        // ---- temperature ----
        bool  fahrenheit() const { return _fahrenheit; }
        void  setFahrenheit(bool f) { _fahrenheit = f; }
        float latitude() const { return _latitude; }
        float longitude() const { return _longitude; }
        void  setLocation(float latitudeDeg, float longitudeDeg) { _latitude = latitudeDeg; _longitude = longitudeDeg; }
        static bool wifiJoined();                    // the temperature needs the internet, so a Wi-Fi network

        // Call from loop(). `wanted` is whether anything is using the temperature right now; `carriageIdle` keeps the
        // request's radio traffic away from a moving carriage. Starts a request when one is due: every 15 minutes, soon after
        // a failure, and straight away if the place changed or refreshTemperature() was called.
        void service(bool wanted, bool carriageIdle);
        void refreshTemperature() { _tried = false; }
        bool fetching() const { return _fetching; }
        bool temperature(int& value) const;          // the latest reading in the chosen unit, rounded; false if none or too old
        uint8_t temperatureError() const { return _error; }    // 0 = fine, 1 = the request failed, 2 = the reply made no sense

        // ---- drawing ----
        // Fills `pattern` (maxCols columns, bit 0 = row 1) with the parts that are switched on, starting at `textRow` and
        // aligned by `textAlign` (0 left, 1 centre, 2 right) within numCols, and makes the same thing available as text().
        void render(const struct tm& t, uint16_t* pattern, uint8_t maxCols, uint8_t numCols, uint8_t numRows, uint8_t textRow, uint8_t textAlign);
        const char* text() const { return _text; }   // e.g. "25 NOV  12*C  14:05" ('*' is the degree sign)

    private:
        static void task(void* self);                // the temperature request
        void request();                              // runs in the task
        void buildDate(const struct tm& t, char* out, size_t n, bool compact) const;
        void buildTemperature(char* out, size_t n) const;
        void drawCells(const char* s, uint8_t col, uint16_t* pattern, uint8_t maxCols, uint8_t numRows, uint8_t textRow) const;
        void drawCompactDate(const char* s, uint8_t col, uint16_t* pattern, uint8_t maxCols, uint8_t numRows, uint8_t textRow) const;
        uint8_t gapAfterDate() const { return _compact ? COMPACT_GAP : SEG_GAP; }

        char    _timeZone[TZ_LENGTH] = "GMT0BST,M3.5.0/1,M10.5.0";    // UK until set
        bool    _showDate = false;
        bool    _showTime = true;
        bool    _showTemp = false;
        uint8_t _dateFormat = 0;
        bool    _compact = false;
        bool    _fahrenheit = false;
        float   _latitude = 51.5074f;                // London until set
        float   _longitude = -0.1278f;
        char    _text[64] = "";

        volatile bool     _fetching = false;
        volatile bool     _have = false;
        volatile float    _celsius = 0;              // the last reading
        volatile uint32_t _readAtMs = 0;
        volatile uint8_t  _error = 0;
        bool              _tried = false;
        unsigned long     _attemptMs = 0;
        float             _forLat = 999, _forLon = 999;     // the place the reading is for
        float             _fetchLat = 0, _fetchLon = 0;     // handed to the task
};

#endif
