// ClockCommands.cpp
//
// Console commands for the clock (time mode, what it shows, the date format, the temperature and the time zone), and for the
// button and the startup sequence.

#include <Commands.h>
#include <Machine.h>
#include <Settings.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

bool handleClockCommand(const char* cmd, char* a1, char* a2, char* a3) {
  if (!strcmp(cmd, "clockalign")) {
    if (a1 && !strcasecmp(a1, "left"))   clockAlign = 0;
    else if (a1 && !strcasecmp(a1, "center")) clockAlign = 1;
    else if (a1 && !strcasecmp(a1, "right"))  clockAlign = 2;
    else { Console.println(F("Usage: clockalign left|center|right")); return true; }
    Console.printf("Clock alignment: %s\n", clockAlign == 0 ? "left" : clockAlign == 1 ? "center" : "right"); return true;
  }
  if (!strcmp(cmd, "btnled")) {
    if (a1 && !strcasecmp(a1, "on"))            buttonLedMode = BTN_LED_ON;
    else if (a1 && !strcasecmp(a1, "off"))      buttonLedMode = BTN_LED_OFF;
    else if (a1 && !strcasecmp(a1, "printing")) buttonLedMode = BTN_LED_PRINTING;
    else { Console.println(F("Usage: btnled on|off|printing   (the button's LED once the startup sequence is over: always on, off, or on while printing)")); return true; }
    Console.printf("Button LED: %s\n", buttonLedMode == BTN_LED_ON ? "on" : buttonLedMode == BTN_LED_OFF ? "off" : "on when printing"); return true;
  }
  if (!strcmp(cmd, "startup")) {
    bool* step = a1 && !strcasecmp(a1, "test") ? &startupTest : a1 && !strcasecmp(a1, "message") ? &startupMessage :
                 a1 && !strcasecmp(a1, "clock") ? &startupClock : nullptr;
    if (step) {
      bool on;
      if (!onOff(a2, on)) { Console.printf("Startup %s is %s.  Usage: startup test|message|clock on|off\n", a1, *step ? "on" : "off"); return true; }
      *step = on;
      Console.printf("Startup %s: %s\n", a1, on ? "on" : "off");
      return true;
    }
    if (a1 && strcasecmp(a1, "run")) { Console.println(F("Usage: startup [run]   or   startup test|message|clock on|off   (and 'startuptext <message>')")); return true; }
    startStartup();
    return true;
  }
  if (!strcmp(cmd, "time")) {
    if (!a1) { showTime(); return true; }
    if (!strcasecmp(a1, "on")) {
      if (timeMode) Console.println(F("Time mode is already on."));
      else startTimeMode();
      return true;
    }
    if (!strcasecmp(a1, "off")) {
      if (!timeMode) { Console.println(F("Time mode is already off.")); return true; }
      timeMode = false;
      Console.println(F("Time mode off (an update that has started will finish; 'stop' halts it)."));
      return true;
    }
    if (!strcasecmp(a1, "redraw")) {
      if (!timeMode) { Console.println(F("Time mode is not on.")); return true; }
      shownValid = false;       // forget what is on the display: the next update homes, wipes and redraws everything
      timeSig[0] = 0;
      Console.println(F("The whole display will be redrawn at the next check."));
      return true;
    }
    Console.println(F("Usage: time [on|off|redraw]"));
    return true;
  }
  if (!strcmp(cmd, "timeitems")) {
    bool d = false, t = false, w = false, bad = false;
    for (const char* a : {a1, a2, a3}) {
      if (!a) continue;
      if (!strcasecmp(a, "date")) d = true;
      else if (!strcasecmp(a, "time")) t = true;
      else if (!strcasecmp(a, "temp")) w = true;
      else bad = true;
    }
    if (bad || (!d && !t && !w)) { Console.println(F("Usage: timeitems <date|time|temp> [...]   what time mode shows, left to right: date, temperature, time")); return true; }
    bool wasD = clk.showDate(), wasT = clk.showTime(), wasW = clk.showTemperature();
    if (w && !wasW && !Clock::wifiJoined()) {
      Console.println(F("The temperature comes from the internet, so it needs the board to be joined to a Wi-Fi network (it is on its own access point, or not connected)."));
      return true;
    }
    clk.setItems(d, t, w);
    // While time mode is running only a combination that fits can be switched to. When it is stopped any can be chosen,
    // and 'time on' checks the width.
    if (timeMode && numCols < clk.layoutWidth()) {
      Console.printf("That needs %u columns and the display has %u.\n", clk.layoutWidth(), numCols);
      clk.setItems(wasD, wasT, wasW);
      return true;
    }
    if (w && !wasW) clk.refreshTemperature();      // fetch the temperature straight away
    Console.printf("Time mode shows: %s%s%s\n", d ? "date " : "", t ? "time " : "", w ? "temperature" : "");
    return true;
  }
  if (!strcmp(cmd, "datefmt")) {
    long n = a1 ? atol(a1) : -1;
    if (!a1 || n < 0 || n >= Clock::NUM_DATE_FORMATS) { Console.printf("Usage: datefmt <0-%u>   (0 = 25 NOV, 1 = WED 25, 2 = WED 25 NOV, 3 = NOV 25, 4 = 25/11, 5 = 25/11/26, 6 = 11/25, 7 = 11/25/26)\n", Clock::NUM_DATE_FORMATS - 1); return true; }
    clk.setDateFormat((uint8_t)n);
    if (clk.showDate() && numCols < clk.layoutWidth()) Console.printf("Note: the date now needs %u columns in all and the display has %u - time mode will stop.\n", clk.layoutWidth(), numCols);
    Console.printf("Date format %ld (%u columns wide)\n", n, clk.dateCols());
    return true;
  }
  if (!strcmp(cmd, "compact")) {
    bool on;
    if (!onOff(a1, on)) { Console.printf("Compact date is %s.  Usage: compact on|off\n", clk.compact() ? "on" : "off"); return true; }
    bool was = clk.compact();
    clk.setCompact(on);
    if (timeMode && numCols < clk.layoutWidth()) {      // only turning it off can make the date wider
      Console.printf("That needs %u columns and the display has %u.\n", clk.layoutWidth(), numCols);
      clk.setCompact(was);
      return true;
    }
    Console.printf("Compact date %s (the date takes %u columns)\n", on ? "on" : "off", clk.dateCols());
    return true;
  }
  if (!strcmp(cmd, "tempunit")) {
    if (a1 && !strcasecmp(a1, "c")) clk.setFahrenheit(false);
    else if (a1 && !strcasecmp(a1, "f")) clk.setFahrenheit(true);
    else { Console.println(F("Usage: tempunit c|f")); return true; }
    Console.printf("Temperature in degrees %c\n", clk.fahrenheit() ? 'F' : 'C');
    return true;
  }
  if (!strcmp(cmd, "lat") || !strcmp(cmd, "lon")) {
    bool isLat = !strcmp(cmd, "lat");
    float v = a1 ? atof(a1) : NAN;
    float lim = isLat ? 90.0f : 180.0f;
    if (!a1 || !isfinite(v) || fabsf(v) > lim) { Console.printf("Usage: %s <degrees, %g to %g>   (the place to take the temperature for)\n", cmd, -lim, lim); return true; }
    if (isLat) clk.setLocation(v, clk.longitude()); else clk.setLocation(clk.latitude(), v);
    Console.printf("Location %.4f, %.4f\n", clk.latitude(), clk.longitude());
    return true;
  }
  if (!strcmp(cmd, "tz")) {
    if (!a1) { Console.printf("Time zone: %s  (POSIX format, e.g. GMT0BST,M3.5.0/1,M10.5.0 for the UK)\n", clk.timeZone()); return true; }
    if (!Clock::validTimeZone(a1)) { Console.println(F("Usage: tz <POSIX time zone, no spaces>   e.g. tz GMT0BST,M3.5.0/1,M10.5.0   or   tz EST5EDT,M3.2.0,M11.1.0")); return true; }
    clk.setTimeZone(a1);
    showTime(); return true;
  }
  if (!strcmp(cmd, "clock")) {
    long long secs = a1 ? atoll(a1) : 0;
    if (!clk.setTime((time_t)secs)) { Console.println(F("Usage: clock <unix time in seconds>   (normally the clock is set over Wi-Fi by NTP)")); return true; }
    showTime(); return true;
  }
  return false;
}
