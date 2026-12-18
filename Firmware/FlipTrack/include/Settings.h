// Settings.h
//
// The settings that are kept in flash (NVS) and restored at boot. Which values are kept is listed in Settings.cpp. A value is
// written about two seconds after it last changed - by any means, console command or web page - and only while the carriage is
// idle, since a flash write can stall the main loop for a moment.

#ifndef _SETTINGS_h
#define _SETTINGS_h

#include <Arduino.h>

void loadSettings();             // call once at start-up, after the motor driver has its defaults
int  saveSettings();             // write what differs from flash now; returns how many values were written, or -1 if flash could not be opened
void serviceSettings();          // call from loop(): saves a changed value once things have been quiet for a moment
bool settingsDirty();            // a change is waiting to be written
bool eraseSettings();            // forget everything stored (the board then needs restarting to use the built-in defaults)

#endif
