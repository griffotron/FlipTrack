// Settings.cpp

#include <Settings.h>
#include <Machine.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

// ---------------------------- Saved settings --------------------------------
// Everything in this table is kept in flash (NVS) and restored at boot. A value is written about two seconds after it
// last changed - by any means, console command or web page - and only while the carriage is idle, since a flash write
// can stall the main loop for a moment. A key that was never stored simply keeps the default in this source file.
struct Setting {
  const char* key;                 // NVS key, 15 characters at most
  float lo, hi;                    // a stored value outside this range is ignored
  float (*get)();
  void (*set)(float);
};

static const Setting SETTINGS[] = {
  // carriage and display
  {"speed",     0.1f, 1000, [] { return speedMmS; },       [](float v) { speedMmS = v; }},
  {"accel",     0, 100000,  [] { return accelMmS2; },      [](float v) { accelMmS2 = v; }},
  {"startspd",  0.1f, 1000, [] { return startSpeedMmS; },  [](float v) { startSpeedMmS = v; }},
  {"spmm",      0.01f, 1000, [] { return stepsPerMm; },    [](float v) { stepsPerMm = v; }},
  {"spr",       1, 10000,   [] { return fullStepsPerRev; }, [](float v) { fullStepsPerRev = v; }},
  {"pitch",     0.1f, 1000, [] { return pitchMm; },        [](float v) { pitchMm = v; }},
  {"cols",      1, (float)MAX_COLS, [] { return (float)numCols; }, [](float v) { numCols = (uint8_t)v; }},
  {"origin",    -10000, 10000, [] { return originMm; },    [](float v) { originMm = v; }},
  {"leftoff",   0, 1000,    [] { return leftOffsetMm; },   [](float v) { leftOffsetMm = v; }},
  {"rightoff",  0, 1000,    [] { return rightOffsetMm; },  [](float v) { rightOffsetMm = v; }},
  {"maxrate",   100, 20000, [] { return Stepper::maxStepsPerSec(); }, [](float v) { Stepper::setMaxStepsPerSec(v); }},
  // solenoids
  {"scale",     1, 1000,    [] { return pulseScalePct; },  [](float v) { pulseScalePct = v; }},
  {"maxpulse",  1, 10000,   [] { return maxPulseUs / 1000.0f; }, [](float v) { maxPulseUs = (unsigned long)(v * 1000.0f); }},
  {"duty",      10, 100,    [] { return solenoids.dutyPercent(); }, [](float v) { solenoids.setDutyPercent(v); }},
  {"pwmfreq",   1000, 40000, [] { return (float)solenoids.frequency(); }, [](float v) { solenoids.setFrequency((uint32_t)v); }},
  {"tapms",     1, 100,     [] { return (float)party.tapMs(); }, [](float v) { party.setTapMs(v); }},
  // homing, wipe and text
  {"homespd",   0.1f, 1000, [] { return homeSpeedMmS; },   [](float v) { homeSpeedMmS = v; }},
  {"homepos",   -10000, 10000, [] { return homePosMm; },   [](float v) { homePosMm = v; }},
  {"wipespd",   0.1f, 1000, [] { return wipeSpeedMmS; },   [](float v) { wipeSpeedMmS = v; }},
  {"wiperoff",  0, 100,     [] { return wiperOffsetMm; },  [](float v) { wiperOffsetMm = v; }},
  {"wipemargin", 0, 10,     [] { return (float)wipeMarginCols; }, [](float v) { wipeMarginCols = (uint8_t)v; }},
  {"textrow",   1, 3,       [] { return (float)textRow; }, [](float v) { textRow = (uint8_t)v; }},
  {"textalign", 0, 2,       [] { return (float)textAlign; }, [](float v) { textAlign = (uint8_t)v; }},
  // time mode: date format, temperature unit and the place the temperature is for
  {"datefmt",   0, (float)(Clock::NUM_DATE_FORMATS - 1), [] { return (float)clk.dateFormat(); }, [](float v) { clk.setDateFormat((uint8_t)v); }},
  {"compact",   0, 1,       [] { return clk.compact() ? 1.0f : 0.0f; }, [](float v) { clk.setCompact(v > 0.5f); }},
  {"tempf",     0, 1,       [] { return clk.fahrenheit() ? 1.0f : 0.0f; }, [](float v) { clk.setFahrenheit(v > 0.5f); }},
  {"lat",       -90, 90,    [] { return clk.latitude(); },    [](float v) { clk.setLocation(v, clk.longitude()); }},
  {"lon",       -180, 180,  [] { return clk.longitude(); },   [](float v) { clk.setLocation(clk.latitude(), v); }},
  // what the clock shows (the Clock card) and where it sits
  {"clkdate",   0, 1,       [] { return clk.showDate() ? 1.0f : 0.0f; },        [](float v) { clk.setItems(v > 0.5f, clk.showTime(), clk.showTemperature()); }},
  {"clktime",   0, 1,       [] { return clk.showTime() ? 1.0f : 0.0f; },        [](float v) { clk.setItems(clk.showDate(), v > 0.5f, clk.showTemperature()); }},
  {"clktemp",   0, 1,       [] { return clk.showTemperature() ? 1.0f : 0.0f; }, [](float v) { clk.setItems(clk.showDate(), clk.showTime(), v > 0.5f); }},
  {"clkalign",  0, 2,       [] { return (float)clockAlign; }, [](float v) { clockAlign = (uint8_t)v; }},
  // the button and the startup sequence
  {"btnled",    0, 2,       [] { return (float)buttonLedMode; }, [](float v) { buttonLedMode = (uint8_t)v; }},
  {"su_test",   0, 1,       [] { return startupTest ? 1.0f : 0.0f; },    [](float v) { startupTest = v > 0.5f; }},
  {"su_message", 0, 1,      [] { return startupMessage ? 1.0f : 0.0f; }, [](float v) { startupMessage = v > 0.5f; }},
  {"su_clock",  0, 1,       [] { return startupClock ? 1.0f : 0.0f; },   [](float v) { startupClock = v > 0.5f; }},
  // motor driver
  {"currentma", 50, 2000,   [] { return (float)stepper.runCurrent(); }, [](float v) { stepper.setCurrent((uint16_t)v, stepper.holdFraction()); }},
  {"holdfrac",  0, 1,       [] { return stepper.holdFraction(); }, [](float v) { stepper.setCurrent(stepper.runCurrent(), v); }},
  {"micro",     1, 256,     [] { return (float)stepper.microsteps(); }, [](float v) { stepper.setMicrosteps((uint16_t)v); }},
  {"stealth",   0, 1,       [] { return stepper.stealthChop() ? 1.0f : 0.0f; }, [](float v) { stepper.setStealthChop(v > 0.5f); }},
  {"dirinv",    0, 1,       [] { return stepper.directionInverted() ? 1.0f : 0.0f; }, [](float v) { stepper.setDirectionInverted(v > 0.5f); }},
  {"holdidle",  0, 1,       [] { return stepper.holdWhenIdle() ? 1.0f : 0.0f; }, [](float v) { stepper.setHoldWhenIdle(v > 0.5f); }},
  // end stop
  {"eshigh",    0, 1,       [] { return endstopActiveHigh ? 1.0f : 0.0f; }, [](float v) { endstopActiveHigh = v > 0.5f; }},
  {"espull",    0, 2,       [] { return endstopPull == INPUT_PULLUP ? 0.0f : endstopPull == INPUT_PULLDOWN ? 1.0f : 2.0f; },
                            [](float v) { endstopPull = v < 0.5f ? INPUT_PULLUP : v < 1.5f ? INPUT_PULLDOWN : INPUT; }},
  {"esanalog",  0, 1,       [] { return endstopAnalog ? 1.0f : 0.0f; }, [](float v) { endstopAnalog = v > 0.5f; }},
};
static const size_t NUM_SETTINGS = sizeof(SETTINGS) / sizeof(SETTINGS[0]);

static const char* SETTINGS_NAMESPACE = "fliptrack";
static float savedVals[NUM_SETTINGS];       // the values as they are in flash (or were at boot, if never stored)
static float seenVals[NUM_SETTINGS];        // the values as of the last check, to notice when they stop changing
static unsigned long settingsChangedMs = 0;
static bool settingsWriteFailed = false;

static void collectSettings(float* out) {
  for (size_t i = 0; i < NUM_SETTINGS; i++) out[i] = SETTINGS[i].get();
}

// The time zone and the startup message are the settings that are text, so they are kept apart from the numeric table above.
static const char* TZ_KEY = "tz";
static char savedTz[Clock::TZ_LENGTH];
static char seenTz[Clock::TZ_LENGTH];
static const char* MSG_KEY = "su_text";
static char savedMsg[sizeof(startupText)];
static char seenMsg[sizeof(startupText)];

bool settingsDirty() {
  return memcmp(seenVals, savedVals, sizeof(savedVals)) != 0 || strcmp(seenTz, savedTz) != 0 || strcmp(seenMsg, savedMsg) != 0;
}

void loadSettings() {
  Preferences prefs;
  unsigned applied = 0;
  if (prefs.begin(SETTINGS_NAMESPACE, false)) {
    for (const Setting& s : SETTINGS) {
      if (!prefs.isKey(s.key)) continue;
      float v = prefs.getFloat(s.key, NAN);
      if (isfinite(v) && v >= s.lo && v <= s.hi) { s.set(v); applied++; }
      else Console.printf("Settings: ignoring stored %s = %g (out of range)\n", s.key, v);
    }
    if (prefs.isKey(TZ_KEY)) {
      String tz = prefs.getString(TZ_KEY, "");
      if (clk.setTimeZone(tz.c_str())) applied++;
      else Console.printf("Settings: ignoring stored time zone '%s'\n", tz.c_str());
    }
    if (prefs.isKey(MSG_KEY)) {
      String msg = prefs.getString(MSG_KEY, "");
      if (msg.length() < sizeof(startupText)) { strlcpy(startupText, msg.c_str(), sizeof(startupText)); applied++; }
    }
    prefs.end();
  } else {
    Console.println(F("Settings: could not open flash storage - using the built-in defaults"));
  }
  pinMode(PIN_ENDSTOP, endstopPull);      // the end stop options may have changed
  syncEndstop();
  collectSettings(savedVals);
  memcpy(seenVals, savedVals, sizeof(savedVals));
  strlcpy(savedTz, clk.timeZone(), sizeof(savedTz));
  strlcpy(seenTz, clk.timeZone(), sizeof(seenTz));
  strlcpy(savedMsg, startupText, sizeof(savedMsg));
  strlcpy(seenMsg, startupText, sizeof(seenMsg));
  Console.printf("Settings: %u stored value(s) loaded\n", applied);
}

// Writes whatever differs from flash. Returns how many values were written, or -1 if flash could not be opened.
int saveSettings() {
  Preferences prefs;
  if (!prefs.begin(SETTINGS_NAMESPACE, false)) return -1;
  float cur[NUM_SETTINGS];
  collectSettings(cur);
  int written = 0;
  for (size_t i = 0; i < NUM_SETTINGS; i++) {
    if (cur[i] == savedVals[i]) continue;
    prefs.putFloat(SETTINGS[i].key, cur[i]);
    written++;
  }
  if (strcmp(clk.timeZone(), savedTz) != 0) {
    prefs.putString(TZ_KEY, clk.timeZone());
    strlcpy(savedTz, clk.timeZone(), sizeof(savedTz));
    written++;
  }
  if (strcmp(startupText, savedMsg) != 0) {
    prefs.putString(MSG_KEY, startupText);
    strlcpy(savedMsg, startupText, sizeof(savedMsg));
    written++;
  }
  prefs.end();
  memcpy(savedVals, cur, sizeof(cur));
  return written;
}

void serviceSettings() {
  static unsigned long lastCheckMs = 0;
  if (millis() - lastCheckMs < 250) return;
  lastCheckMs = millis();

  float cur[NUM_SETTINGS];
  collectSettings(cur);
  if (memcmp(cur, seenVals, sizeof(cur)) != 0) {
    memcpy(seenVals, cur, sizeof(cur));
    settingsChangedMs = millis();
  }
  if (strcmp(clk.timeZone(), seenTz) != 0) {
    strlcpy(seenTz, clk.timeZone(), sizeof(seenTz));
    settingsChangedMs = millis();
  }
  if (strcmp(startupText, seenMsg) != 0) {
    strlcpy(seenMsg, startupText, sizeof(seenMsg));
    settingsChangedMs = millis();
  }
  bool idle = stepper.done() && !runActive && !party.active() && (homing == HOMING_OFF || homing == HOMING_FAILED);
  if (!settingsDirty() || !idle || millis() - settingsChangedMs < 2000) return;

  int n = saveSettings();
  if (n >= 0) {
    settingsWriteFailed = false;
    Console.printf("Settings saved (%d changed)\n", n);
  } else {
    settingsChangedMs = millis();      // try again in a couple of seconds
    if (!settingsWriteFailed) Console.println(F("WARNING: could not write the settings to flash"));
    settingsWriteFailed = true;
  }
}

// Erases everything that is stored; the board has to be restarted to take the built-in defaults.
bool eraseSettings() {
  Preferences prefs;
  if (!prefs.begin(SETTINGS_NAMESPACE, false) || !prefs.clear()) return false;
  prefs.end();
  return true;
}
