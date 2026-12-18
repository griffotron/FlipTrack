// WebStatus.cpp

#include <WebStatus.h>
#include <Machine.h>
#include <Commands.h>
#include <Settings.h>
#include <WebUi.h>
#include <ArduinoJson.h>
#include <string.h>
#include <strings.h>
#include <time.h>

// ---------------------------- Web UI ----------------------------------------
static const char* homingName() {
  switch (homing) {
    case HOMING_BACKOFF:  return "backoff";
    case HOMING_SEEK:     return "seek";
    case HOMING_RELEASE:  return "release";
    case HOMING_WIPE:     return "wipe";
    case CAL_SEEK_STRIP:  return "cal-strip";
    case CAL_BACKOFF:     return "cal-backoff";
    case CAL_PAUSE:       return "cal-pause";
    case CAL_SEEK_STOP:   return "cal-stop";
    case HOMING_FAILED:   return "failed";
    default:              return "off";
  }
}

static void publishStatus() {
  JsonDocument doc;
  doc["t"] = "status";
  doc["pos"] = posToMm(stepper.currentPosition());
  doc["moving"] = !stepper.done();
  doc["running"] = runActive;
  doc["party"] = party.active();
  doc["partySong"] = party.active() ? (int)party.song() : -1;      // 0-based index into the 'songs' list, -1 when not playing
  doc["partyBpm"] = party.active() ? party.tempo() : 0.0f;
  doc["partyLoop"] = party.active() && party.looping();
  doc["partyPhase"] = partyPhase == PP_PRINTING ? "print" : partyPhase == PP_PLAYING ? "play" :
                      partyPhase == PP_CLEARING ? "clear" : partyPhase == PP_RETURNING ? "return" : "off";
  doc["homing"] = homingName();
  doc["homed"] = isHomed;
  doc["endstop"] = endstopTriggered;
  doc["saved"] = !settingsDirty();
  doc["ip"] = WebUi::ip();
  doc["ap"] = WebUi::accessPointMode();
  JsonObject cfg = doc["cfg"].to<JsonObject>();
  cfg["speed"] = speedMmS;
  cfg["accel"] = accelMmS2;
  cfg["startSpeed"] = startSpeedMmS;
  cfg["pitch"] = pitchMm;
  cfg["scale"] = pulseScalePct;
  cfg["maxPulse"] = maxPulseUs / 1000.0f;
  cfg["pulseMs"] = pulseUsFor(effectiveSpeedMmS()) / 1000.0f;
  cfg["pulseClipped"] = pulseClipped(effectiveSpeedMmS());
  cfg["duty"] = solenoids.dutyPercent();
  cfg["spmm"] = stepsPerMm;
  cfg["microsteps"] = stepper.microsteps();
  cfg["cols"] = numCols;
  cfg["leftOffset"] = leftOffsetMm;
  cfg["rightOffset"] = rightOffsetMm;
  cfg["origin"] = originMm;
  cfg["homeSpeed"] = homeSpeedMmS;
  cfg["homePos"] = homePosMm;
  cfg["wipeSpeed"] = wipeSpeedMmS;
  cfg["travel"] = travelMm();
  // the rest are shown in the web page's collapsed "Advanced settings" section
  cfg["wiperOffset"] = wiperOffsetMm;
  cfg["wipeMargin"] = wipeMarginCols;
  cfg["spr"] = fullStepsPerRev;
  cfg["maxRate"] = Stepper::maxStepsPerSec();
  cfg["pwmFreq"] = solenoids.frequency();
  cfg["tapMs"] = party.tapMs();
  cfg["textRow"] = textRow;
  cfg["textAlign"] = textAlign == 0 ? "left" : textAlign == 1 ? "center" : "right";
  cfg["runCurrent"] = stepper.runCurrent();
  cfg["holdPct"] = stepper.holdFraction() * 100.0f;
  cfg["stealth"] = stepper.stealthChop();
  cfg["dirInverted"] = stepper.directionInverted();
  cfg["holdIdle"] = stepper.holdWhenIdle();
  cfg["esHigh"] = endstopActiveHigh;
  cfg["esPull"] = endstopPull == INPUT_PULLUP ? "pullup" : endstopPull == INPUT_PULLDOWN ? "pulldown" : "nopull";
  cfg["esAnalog"] = endstopAnalog;
  cfg["clockAlign"] = clockAlign == 0 ? "left" : clockAlign == 1 ? "center" : "right";
  cfg["buttonLed"] = buttonLedMode == BTN_LED_ON ? "on" : buttonLedMode == BTN_LED_OFF ? "off" : "printing";
  JsonObject startup = doc["startup"].to<JsonObject>();
  startup["test"] = startupTest;
  startup["message"] = startupMessage;
  startup["clock"] = startupClock;
  startup["text"] = startupText;
  startup["running"] = startupActive;
  startup["activated"] = buttonActivated;       // false while the button's LED is still flashing, waiting to be pressed
  cfg["dateFormat"] = clk.dateFormat();
  cfg["tempUnit"] = clk.fahrenheit() ? "F" : "C";
  cfg["latitude"] = clk.latitude();
  cfg["longitude"] = clk.longitude();
  JsonObject timeObj = doc["time"].to<JsonObject>();
  struct tm t;
  bool synced = clk.now(t);
  char now[12] = "";
  if (synced) snprintf(now, sizeof(now), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  timeObj["on"] = timeMode;
  timeObj["synced"] = synced;
  timeObj["now"] = now;                        // the local time, empty until the clock has been set
  String shownText = clk.text();                 // what is on the display (or being drawn), with a real degree sign
  shownText.replace("*", "\xC2\xB0");
  timeObj["shown"] = shownText;
  timeObj["tz"] = clk.timeZone();
  timeObj["updating"] = timeUpdating;
  timeObj["from"] = timeFromCol;               // first column of the update under way; 0 = the whole display
  timeObj["showDate"] = clk.showDate();
  timeObj["showTime"] = clk.showTime();
  timeObj["showTemp"] = clk.showTemperature();
  timeObj["needCols"] = clk.layoutWidth();
  JsonObject widths = timeObj["widths"].to<JsonObject>();      // columns each part takes, so the page can tell what fits
  widths["date"] = clk.dateCols();
  widths["dateFull"] = clk.dateColsFor(false);           // the date in the chosen format, and compact, so the page can tell what fits
  widths["dateCompact"] = Clock::COMPACT_COLS;
  widths["time"] = Clock::TIME_COLS;
  widths["temp"] = Clock::TEMP_COLS;
  widths["gap"] = Clock::SEG_GAP;
  widths["compactGap"] = Clock::COMPACT_GAP;             // the gap after a compact date
  timeObj["compact"] = clk.compact();
  timeObj["wifi"] = Clock::wifiJoined();              // the temperature can only be fetched when this is true
  int shownTemp = 0;
  bool haveTemp = clk.temperature(shownTemp);
  timeObj["tempOk"] = haveTemp;
  timeObj["temp"] = haveTemp ? shownTemp : 0;  // the latest reading in the chosen unit
  timeObj["tempFetching"] = clk.fetching();
  timeObj["tempError"] = clk.temperatureError();            // 0 = fine, 1 = the request failed, 2 = the reply made no sense
  WebUi::broadcast(doc);
}

// The songs party mode can play, for the web page's list. Sent to each browser when it connects.
static void publishSongs() {
  JsonDocument doc;
  doc["t"] = "songs";
  JsonArray d = doc["d"].to<JsonArray>();
  for (uint8_t i = 0; i < party.songCount(); i++) {
    JsonObject o = d.add<JsonObject>();
    o["n"] = party.songName(i);
    o["bpm"] = party.songTempo(i);
  }
  WebUi::broadcast(doc);
}

static void publishPattern() {
  JsonDocument doc;
  doc["t"] = "pattern";
  doc["cols"] = numCols;
  doc["rows"] = NUM_ROWS;
  JsonArray d = doc["d"].to<JsonArray>();
  for (uint8_t c = 0; c < numCols; c++) d.add(pattern[c]);
  WebUi::broadcast(doc);
}

static uint32_t patternHash() {
  uint32_t h = 2166136261u ^ numCols;       // FNV-1a
  for (uint8_t c = 0; c < numCols; c++) h = (h ^ pattern[c]) * 16777619u;
  return h;
}

// Runs the commands that browsers sent, and keeps the open pages up to date.
void serviceWeb() {
  WebUi::service();

  char line[WebUi::COMMAND_LENGTH];
  while (WebUi::nextCommand(line, sizeof(line))) {
    if (strncasecmp(line, "draw", 4)) Console.printf("> %s\n", line);      // a drawing is a long line of hex: not worth echoing
    runCommand(line);
  }

  bool fresh = WebUi::takeNewClient();
  if (WebUi::clientCount() == 0) return;

  // Building and sending the JSON takes a moment, so while a run is firing solenoids it is done only once a second.
  static unsigned long lastStatusMs = 0;
  static uint32_t lastPatternHash = 0;
  unsigned long interval = runActive ? 1000 : 250;
  if (fresh) publishSongs();
  if (fresh || millis() - lastStatusMs >= interval) {
    lastStatusMs = millis();
    publishStatus();
  }
  uint32_t h = patternHash();
  if (fresh || (h != lastPatternHash && !runActive)) {
    lastPatternHash = h;
    publishPattern();
  }
}
