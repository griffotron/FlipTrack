// Console.cpp

#include "Console.h"

ConsoleOut Console;

size_t ConsoleOut::write(uint8_t c) {
    return write(&c, 1);
}

size_t ConsoleOut::write(const uint8_t* buffer, size_t size) {
    Serial.write(buffer, size);
    if (!_sink) return size;

    for (size_t i = 0; i < size; i++) {
        _line[_length++] = (char)buffer[i];
        if (buffer[i] == '\n' || _length >= sizeof(_line) - 1) flushLine();
    }
    return size;
}

void ConsoleOut::flushLine() {
    _line[_length] = 0;
    if (_sink) _sink(_line, _length);
    _length = 0;
}
