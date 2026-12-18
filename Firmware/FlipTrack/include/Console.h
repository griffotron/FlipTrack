// Console.h

#ifndef _CONSOLE_h
#define _CONSOLE_h

#include <Arduino.h>

// Everything the firmware prints goes through Console instead of Serial. It still writes to the USB serial port, and also
// hands each complete line to a "sink" (the web UI) so the browser sees the same output as the serial monitor.
class ConsoleOut : public Print {
    public:
        typedef void (*Sink)(const char* line, size_t length);   // line is NUL-terminated, includes its newline

        void setSink(Sink sink) { _sink = sink; }

        size_t write(uint8_t c) override;
        size_t write(const uint8_t* buffer, size_t size) override;

    private:
        void flushLine();

        Sink _sink = nullptr;
        char _line[160];
        size_t _length = 0;
};

extern ConsoleOut Console;

#endif
