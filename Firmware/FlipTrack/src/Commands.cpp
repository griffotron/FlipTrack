// Commands.cpp
//
// The console commands: the parser, and the commands for the pattern, text, party show and the board in general. The commands for
// the carriage and motor are in MotionCommands.cpp, and those for the clock and startup sequence in ClockCommands.cpp.

#include <Commands.h>
#include <Machine.h>
#include <Settings.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// ---------------------------- Command parser --------------------------------
bool rowOk(long r) { if (r < 1 || r > NUM_ROWS) { Console.printf("Row must be 1-%u\n", NUM_ROWS); return false; } return true; }
bool colOk(long c) { if (c < 1 || c > MAX_COLS) { Console.printf("Column must be 1-%u\n", MAX_COLS); return false; } return true; }

bool onOff(const char* s, bool& out) {
  if (!s) return false;
  if (!strcasecmp(s, "on") || !strcmp(s, "1")) { out = true; return true; }
  if (!strcasecmp(s, "off") || !strcmp(s, "0")) { out = false; return true; }
  return false;
}

void showStatus() {
  float eff = effectiveSpeedMmS();
  Console.println(F("--- settings ---"));
  Console.printf("speed        %.2f mm/s (max %.1f at %.0f pulses/s)\n", eff, maxSpeedMmS(), Stepper::maxStepsPerSec());
  Console.printf("ramp         %.0f mm/s^2 from %.1f mm/s -> %.1f mm run-up needed before column 1\n",
                accelMmS2, startSpeedMmS, rampDistanceMm());
  Console.printf("pitch        %.2f mm (block width)\n", pitchMm);
  Console.printf("steps/mm     %.2f full steps  x %u microsteps = %.1f pulses/mm\n", stepsPerMm, stepper.microsteps(), pulsesPerMm());
  Console.printf("pulse scale  %.0f %%  ->  solenoid on-time %.1f ms per block (cap %lu ms)%s\n", pulseScalePct, pulseUsFor(eff) / 1000.0f,
                 maxPulseUs / 1000, pulseClipped(eff) ? "   ** CLIPPED by the cap - 'maxpulse' **" : "");
  Console.printf("solenoid pwm %.0f %% duty at %lu Hz  (~%.1f V equivalent from %.0f V)\n",
                solenoids.dutyPercent(), (unsigned long)solenoids.frequency(),
                SOLENOID_SUPPLY_V * solenoids.dutyPercent() / 100.0f, SOLENOID_SUPPLY_V);
  Console.printf("origin       %.2f mm (column 1)   dead zones: left %.2f mm, right %.2f mm\n", originMm, leftOffsetMm, rightOffsetMm);
  Console.printf("columns      %u of %u\n", numCols, MAX_COLS);
  Console.printf("idle         coils %s, direction %s, stall stop %s (DIAG %d)\n",
                stepper.holdWhenIdle() ? "held (hold current)" : "released",
                stepper.directionInverted() ? "reversed" : "normal", stepper.stallStop() ? "on" : "off", stepper.diag());
  showEndstop();
  Console.printf("homing       %.1f mm/s, homed position %.2f mm%s\n", homeSpeedMmS, homePosMm,
                homing == HOMING_FAILED ? "   ** HOMING ERROR - 'stop' clears it **" : "");
  Console.printf("wipe         %.1f mm left of the homed position (to %.2f mm) at %.1f mm/s, %s\n", travelMm(),
                readyPosMm(), fminf(wipeSpeedMmS, maxSpeedMmS()), isHomed ? "homed" : "not homed");
  Console.printf("time mode    %s, zone %s\n", timeMode ? "on" : "off", clk.timeZone());
  Console.printf("position    %.2f mm   %s\n", posToMm(stepper.currentPosition()), (runActive || !stepper.done()) ? "(moving)" : "(idle)");
}

// Commands about the pattern, the text, the party show and the board itself.
bool handleGeneralCommand(const char* cmd, char* a1, char* a2, char* a3) {
  if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) { showHelp(); return true; }
  if (!strcmp(cmd, "status")) { showStatus(); return true; }
  if (!strcmp(cmd, "show"))   { showPattern(); return true; }
  if (!strcmp(cmd, "driver")) { stepper.printDriverStatus(Console); return true; }

  // ---- pattern ----
  if (!strcmp(cmd, "set")) {
    long r = a1 ? atol(a1) : 0, c = a2 ? atol(a2) : 0;
    if (!rowOk(r) || !colOk(c)) return true;
    bool on = a3 ? atoi(a3) != 0 : true;
    if (on) pattern[c - 1] |= (uint16_t)(1u << (r - 1)); else pattern[c - 1] &= (uint16_t)~(1u << (r - 1));
    showPattern(); return true;
  }
  if (!strcmp(cmd, "col")) {
    long c = a1 ? atol(a1) : 0;
    if (!colOk(c) || !a2) { Console.println(F("Usage: col <col> <mask>")); return true; }
    pattern[c - 1] = (uint16_t)(strtol(a2, nullptr, 0) & ((1u << NUM_ROWS) - 1));
    showPattern(); return true;
  }
  if (!strcmp(cmd, "clear"))   { memset(pattern, 0, sizeof(pattern)); showPattern(); return true; }
  if (!strcmp(cmd, "fill"))    {
    for (uint8_t c = 0; c < MAX_COLS; c++) pattern[c] = (uint16_t)((1u << NUM_ROWS) - 1);
    showPattern(); return true;
  }
  if (!strcmp(cmd, "checker")) {
    for (uint8_t c = 0; c < MAX_COLS; c++) {
      pattern[c] = 0;
      for (uint8_t r = 0; r < NUM_ROWS; r++) if (((r + c) & 1) == 0) pattern[c] |= (uint16_t)(1u << r);
    }
    showPattern(); return true;
  }

  if (!strcmp(cmd, "textrow")) {
    long v = a1 ? atol(a1) : 0;
    if (v < 1 || v > NUM_ROWS - TEXT_ROWS + 1) { Console.printf("Usage: textrow <1-%u>   (the row the top of the text sits on)\n", NUM_ROWS - TEXT_ROWS + 1); return true; }
    textRow = (uint8_t)v; Console.printf("Text will use rows %u-%u\n", textRow, textRow + TEXT_ROWS - 1); return true;
  }
  if (!strcmp(cmd, "textinvert")) {
    if (a1 && !strcasecmp(a1, "on"))       textInvert = true;
    else if (a1 && !strcasecmp(a1, "off")) textInvert = false;
    else { Console.println(F("Usage: textinvert on|off")); return true; }
    Console.printf("Text inverted: %s\n", textInvert ? "on" : "off"); return true;
  }
  if (!strcmp(cmd, "textalign")) {
    if (a1 && !strcasecmp(a1, "left"))   textAlign = 0;
    else if (a1 && !strcasecmp(a1, "center")) textAlign = 1;
    else if (a1 && !strcasecmp(a1, "right"))  textAlign = 2;
    else { Console.println(F("Usage: textalign left|center|right")); return true; }
    Console.printf("Text alignment: %s\n", textAlign == 0 ? "left" : textAlign == 1 ? "center" : "right"); return true;
  }
  // ---- party mode ----
  if (!strcmp(cmd, "party")) {
    if (!a1) {
      Console.println(F("Songs (solenoid 1 = lowest note ... 9 = highest):"));
      for (uint8_t i = 0; i < party.songCount(); i++)
        Console.printf("  %u  %-14s %.0f bpm\n", i + 1, party.songName(i), party.songTempo(i));
      Console.println(F("Usage: party <song> [bpm] [loop]"));
      return true;
    }
    int song = party.findSong(a1);
    if (song < 0) { Console.printf("No song '%s' - type 'party' for the list\n", a1); return true; }
    float bpm = 0;
    bool loop = false;
    for (char* arg : {a2, a3}) {
      if (!arg) continue;
      if (!strcasecmp(arg, "loop")) loop = true;
      else bpm = atof(arg);
    }
    if (bpm != 0 && (bpm < 30 || bpm > 300)) { Console.println(F("Tempo must be 30-300 bpm")); return true; }
    if (busy()) return true;
    partySong = (uint8_t)song;
    partyBpm = bpm;
    partyLoop = loop;
    buildPartyText();
    Console.printf("Party mode: printing PARTY!!! first, then \"%s\"%s, then the display is wiped and the carriage goes home.\n",
                  party.songName(song), loop ? " (looping)" : "");
    startHoming(true, true);                       // home, wipe, run: the text goes on the display
    if (homing != HOMING_OFF) partyPhase = PP_PRINTING;
    return true;
  }
  if (!strcmp(cmd, "tap")) {
    float v = a1 ? atof(a1) : 0;
    if (v < 1 || v > 100) { Console.println(F("Usage: tap <1-100 ms>")); return true; }
    party.setTapMs(v); Console.printf("Tap length %.0f ms\n", party.tapMs()); return true;
  }

  if (!strcmp(cmd, "save")) {
    int n = saveSettings();
    if (n < 0) Console.println(F("Could not write the settings to flash."));
    else Console.printf("Settings saved (%d changed)\n", n);
    return true;
  }
  if (!strcmp(cmd, "factoryreset")) {
    if (busy()) return true;
    if (!eraseSettings()) { Console.println(F("Could not erase the stored settings.")); return true; }
    Console.println(F("Stored settings erased - restarting with the built-in defaults."));
    delay(500);                // let the message reach the serial port and the browser
    ESP.restart();
    return true;
  }
  if (!strcmp(cmd, "defaults")) {
    if (busy()) return true;
    stepper.begin();
    Console.println(F("Driver reloaded with power-on defaults."));
    showStatus(); return true;
  }

  return false;
}

static void processCommand(char* line) {
  char* save = nullptr;
  char* cmd = strtok_r(line, " \t", &save);
  if (!cmd) return;
  for (char* p = cmd; *p; p++) *p = tolower(*p);

  // 'text' and 'print' take the whole rest of the line, spaces included, so handle them before it is split into arguments.
  if (!strcmp(cmd, "text") || !strcmp(cmd, "print")) {
    const char* msg = save ? save : "";
    while (*msg == ' ' || *msg == '\t') msg++;
    if (!*msg) { Console.printf("Usage: %s <message>   (A-Z 0-9 space . , ! ? - : ')\n", cmd); return; }
    if (busy()) return;
    buildText(msg);
    if (textInvert) for (uint8_t c = 0; c < numCols; c++) pattern[c] ^= (uint16_t)((1u << NUM_ROWS) - 1);
    if (!strcmp(cmd, "print")) startHoming(true, true);      // home, wipe the display clear, then flip the text in
    return;
  }

  // 'startuptext <message>' also takes the rest of the line, spaces included.
  if (!strcmp(cmd, "startuptext")) {
    const char* msg = save ? save : "";
    while (*msg == ' ' || *msg == '\t') msg++;
    if (!*msg) { Console.printf("Startup message: \"%s\"   Usage: startuptext <message>\n", startupText); return; }
    if (strlen(msg) >= sizeof(startupText)) { Console.printf("The startup message can be at most %u characters.\n", (unsigned)sizeof(startupText) - 1); return; }
    strlcpy(startupText, msg, sizeof(startupText));
    for (char* p = startupText; *p; p++) *p = toupper((unsigned char)*p);
    size_t n = strlen(startupText);
    while (n && startupText[n - 1] == ' ') startupText[--n] = 0;      // no trailing spaces
    Console.printf("Startup message: \"%s\"\n", startupText);
    return;
  }

  // 'draw [print] <hex>' replaces the whole pattern in one command: 3 hex digits per column, column 1 first.
  if (!strcmp(cmd, "draw")) {
    const char* hex = save ? save : "";
    while (*hex == ' ' || *hex == '\t') hex++;
    bool thenPrint = false;
    if (!strncasecmp(hex, "print", 5) && (hex[5] == ' ' || hex[5] == '\t' || !hex[5])) {
      thenPrint = true;
      hex += 5;
      while (*hex == ' ' || *hex == '\t') hex++;
    }
    size_t len = strlen(hex);
    bool valid = len > 0 && len % 3 == 0 && len / 3 <= MAX_COLS;
    for (size_t i = 0; valid && i < len; i++) valid = isxdigit((unsigned char)hex[i]);
    if (!valid) { Console.printf("Usage: draw [print] <3 hex digits per column, up to %u columns>\n", MAX_COLS); return; }
    if (busy()) return;
    memset(pattern, 0, sizeof(pattern));
    for (size_t c = 0; c < len / 3; c++) {
      char digits[4] = { hex[c * 3], hex[c * 3 + 1], hex[c * 3 + 2], 0 };
      pattern[c] = (uint16_t)(strtoul(digits, nullptr, 16) & ((1u << NUM_ROWS) - 1));
    }
    if (len / 3 > numCols) Console.printf("Note: the drawing is %u columns wide but the display has %u - the extra columns are ignored.\n", (unsigned)(len / 3), numCols);
    if (thenPrint) startHoming(true, true);      // home, wipe the display clear, then flip the drawing in
    else showPattern();
    return;
  }

  char* a1 = strtok_r(nullptr, " \t", &save);
  char* a2 = strtok_r(nullptr, " \t", &save);
  char* a3 = strtok_r(nullptr, " \t", &save);

  if (handleGeneralCommand(cmd, a1, a2, a3) || handleMotionCommand(cmd, a1, a2, a3) || handleClockCommand(cmd, a1, a2, a3)) return;

  Console.printf("Unknown command '%s' - type 'help'\n", cmd);
}


// Runs a command typed at the serial monitor or sent from a web page (as opposed to something the firmware does by itself).
void runCommand(char* line) {
  inUserCommand = true;
  processCommand(line);
  inUserCommand = false;
}

void readSerial() {
  static char buf[256];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (len) { buf[len] = 0; len = 0; runCommand(buf); }
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = c;
    }
  }
}
