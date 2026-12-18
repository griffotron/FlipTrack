// Commands.h
//
// The console commands, typed at the serial monitor or sent from the web page. They are in three files by what they do:
//   Commands.cpp       the parser, and the commands for the pattern, text, party show and the board in general
//   MotionCommands.cpp tuning the carriage, moving it, the motor driver and the end stop
//   ClockCommands.cpp  the clock, and the button and startup sequence

#ifndef _COMMANDS_h
#define _COMMANDS_h

#include <Arduino.h>

void runCommand(char* line);     // run one command line, as if typed (as opposed to something the firmware does by itself)
void readSerial();               // call from loop(): runs the commands typed at the serial monitor
void showStatus();               // the 'status' command: the settings, printed to the console
void showHelp();                 // the 'help' command

// Helpers the command files share.
bool onOff(const char* s, bool& out);    // "on" / "1" / "off" / "0"
bool rowOk(long r);                      // 1 to NUM_ROWS, says so if not
bool colOk(long c);                      // 1 to MAX_COLS

// Each handles the commands in its area. They return false if `cmd` is not one of theirs. a1 to a3 are the arguments.
bool handleGeneralCommand(const char* cmd, char* a1, char* a2, char* a3);
bool handleMotionCommand(const char* cmd, char* a1, char* a2, char* a3);
bool handleClockCommand(const char* cmd, char* a1, char* a2, char* a3);

#endif
