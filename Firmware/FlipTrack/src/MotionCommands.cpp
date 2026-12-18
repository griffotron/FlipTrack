// MotionCommands.cpp
//
// Console commands for the carriage: tuning it, moving it, the raw motor tests, the TMC2209 driver and the end stop.

#include <Commands.h>
#include <Machine.h>
#include <Settings.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

bool handleMotionCommand(const char* cmd, char* a1, char* a2, char* a3) {
  bool flag = false;

  // ---- carriage tuning ----
  if (!strcmp(cmd, "speed")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: speed <mm/s>")); return true; }
    if (v > maxSpeedMmS()) { v = maxSpeedMmS(); Console.printf("Limited to max speed %.1f mm/s\n", v); }
    speedMmS = v;
    showStatus();
    return true;
  }
  if (!strcmp(cmd, "accel")) {
    if (!a1) { Console.println(F("Usage: accel <mm/s^2>  (0 = no ramp)")); return true; }
    accelMmS2 = fmaxf(0.0f, (float)atof(a1)); showStatus(); return true;
  }
  if (!strcmp(cmd, "maxrate")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: maxrate <pulses/s>")); return true; }
    Stepper::setMaxStepsPerSec(v);
    Console.printf("Step-rate ceiling now %.0f pulses/s\n", Stepper::maxStepsPerSec());
    showStatus(); return true;
  }
  if (!strcmp(cmd, "startspeed")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: startspeed <mm/s>")); return true; }
    startSpeedMmS = v; showStatus(); return true;
  }
  if (!strcmp(cmd, "pitch")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: pitch <mm>")); return true; }
    pitchMm = v; showStatus(); return true;
  }
  if (!strcmp(cmd, "scale")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: scale <percent>")); return true; }
    pulseScalePct = v; showStatus(); return true;
  }
  if (!strcmp(cmd, "maxpulse")) {
    float v = a1 ? atof(a1) : 0;
    if (v < 1) { Console.println(F("Usage: maxpulse <ms>   (longest time a solenoid may be left on for one pulse)")); return true; }
    maxPulseUs = (unsigned long)(fminf(v, 10000.0f) * 1000.0f); showStatus(); return true;
  }
  if (!strcmp(cmd, "duty")) {
    float v = a1 ? atof(a1) : 0;
    if (v < 10 || v > 100) { Console.println(F("Usage: duty <10-100>")); return true; }
    solenoids.setDutyPercent(v); showStatus(); return true;
  }
  if (!strcmp(cmd, "pwmfreq")) {
    long v = a1 ? atol(a1) : 0;
    if (v < 1000 || v > 40000) { Console.println(F("Usage: pwmfreq <1000-40000 Hz>")); return true; }
    if (runActive) { Console.println(F("Busy - 'stop' first.")); return true; }
    solenoids.setFrequency(v); showStatus(); return true;
  }
  if (!strcmp(cmd, "spmm")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: spmm <full steps per mm>")); return true; }
    stepsPerMm = v;
    Console.println(F("Steps/mm changed - run 'zero' with the carriage at a known point."));
    showStatus(); return true;
  }
  if (!strcmp(cmd, "leftoffset") || !strcmp(cmd, "rightoffset")) {
    bool left = !strcmp(cmd, "leftoffset");
    if (!a1 || atof(a1) < 0) { Console.printf("Usage: %s <mm>   (0 or more)\n", cmd); return true; }
    (left ? leftOffsetMm : rightOffsetMm) = atof(a1);
    showStatus(); return true;
  }
  if (!strcmp(cmd, "origin")) { if (!a1) { Console.println(F("Usage: origin <mm>")); return true; } originMm = atof(a1); showStatus(); return true; }
  if (!strcmp(cmd, "cols")) {
    long n = a1 ? atol(a1) : 0;
    if (!colOk(n)) return true;
    numCols = n; showPattern(); return true;
  }

  if (!strcmp(cmd, "run"))  { startRun(); return true; }
  if (!strcmp(cmd, "home")) { startHoming(false); return true; }
  if (!strcmp(cmd, "calibrate")) { startCalibration(a1 ? atof(a1) : calStripMm); return true; }
  if (!strcmp(cmd, "ready")) { startHoming(true); return true; }
  if (!strcmp(cmd, "go"))    { startHoming(true, true); return true; }
  if (!strcmp(cmd, "wipe")) { startWipe(); return true; }
  if (!strcmp(cmd, "wipespeed")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: wipespeed <mm/s>")); return true; }
    wipeSpeedMmS = v;
    Console.printf("Wipe speed %.1f mm/s%s\n", wipeSpeedMmS, v > maxSpeedMmS() ? " (limited by 'maxrate')" : ""); return true;
  }
  if (!strcmp(cmd, "wiperoffset")) {
    if (!a1 || atof(a1) < 0) { Console.println(F("Usage: wiperoffset <mm>   (how far the wiper head is to the right of the flipper head)")); return true; }
    wiperOffsetMm = atof(a1);
    Console.printf("Wiper offset %.1f mm: a partial wipe now stops %.1f mm further left\n", wiperOffsetMm, wiperOffsetMm);
    if (wiperOffsetMm > leftOffsetMm) Console.println(F("Note: this is more than the left dead zone, so a full wipe may not clear column 1 - raise 'leftoffset'."));
    return true;
  }
  if (!strcmp(cmd, "wipemargin")) {
    long n = a1 ? atol(a1) : -1;
    if (n < 0 || n > 10) { Console.println(F("Usage: wipemargin <0-10>   (columns left of the first change that time mode also wipes and redraws)")); return true; }
    wipeMarginCols = (uint8_t)n;
    Console.printf("Time mode will wipe and redraw %ld column(s) to the left of the first change\n", n);
    return true;
  }
  if (!strcmp(cmd, "return")) { if (busy()) return true; moveAt(0); return true; }
  if (!strcmp(cmd, "homespeed")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: homespeed <mm/s>")); return true; }
    homeSpeedMmS = v; Console.printf("Homing speed %.1f mm/s\n", homeSpeedMmS); return true;
  }
  if (!strcmp(cmd, "homepos")) {
    if (!a1) { Console.println(F("Usage: homepos <mm>")); return true; }
    homePosMm = atof(a1); Console.printf("The homed position will be %.2f mm\n", homePosMm); return true;
  }
  if (!strcmp(cmd, "jog")) {
    if (!a1) { Console.println(F("Usage: jog <mm>")); return true; }
    if (busy()) return true;
    moveAt(stepper.currentPosition() + mmToPos(atof(a1))); return true;
  }
  if (!strcmp(cmd, "zero")) {
    if (busy()) return true;
    stepper.resetCurrentPosition(); isHomed = false; Console.println(F("Position set to 0 (no longer homed).")); return true;
  }
  if (!strcmp(cmd, "stop")) {
    if (partyPhase == PP_PLAYING) {                // end the song, then the display is wiped and the carriage sent home
      party.stop();
      Console.println(F("Song stopped - the display will be wiped."));
      return true;
    }
    stopAll(); Console.println(F("Stopped.")); return true;
  }
  if (!strcmp(cmd, "fire")) {
    long r = a1 ? atol(a1) : 0;
    if (!rowOk(r)) return true;
    if (busy()) return true;       // not while the carriage is moving, a run or show is under way, and it can change the pixels
    unsigned long us = a2 ? (unsigned long)(atof(a2) * 1000.0f) : pulseUsFor(effectiveSpeedMmS());
    if (us > maxPulseUs) { us = maxPulseUs; Console.printf("Limited to %lu ms ('maxpulse' changes this)\n", maxPulseUs / 1000); }
    if (us > FIRE_LIMIT_US) { us = FIRE_LIMIT_US; Console.println(F("Limited to 1000 ms (the most 'fire' will pulse a solenoid for)")); }
    solenoids.fire(r - 1, us);
    Console.printf("Row %ld fired for %.1f ms\n", r, us / 1000.0f);
    return true;
  }

  // ---- raw motor tests (full steps) ----
  if (!strcmp(cmd, "move")) {
    if (!a1) { Console.println(F("Usage: move <full steps>")); return true; }
    if (busy()) return true;
    stepper.setMotion(accelMmS2 * pulsesPerMm(), startSpeedMmS * pulsesPerMm());
    stepper.moveTo(stepper.currentPosition() + fsToPos(atof(a1)), effectiveSpeedMmS() * pulsesPerMm());
    return true;
  }
  if (!strcmp(cmd, "moveto")) {
    if (!a1) { Console.println(F("Usage: moveto <full steps>")); return true; }
    if (busy()) return true;
    moveAt(fsToPos(atof(a1)));
    return true;
  }
  if (!strcmp(cmd, "rev")) {
    if (!a1) { Console.println(F("Usage: rev <revolutions>")); return true; }
    if (busy()) return true;
    moveAt(stepper.currentPosition() + fsToPos(atof(a1) * fullStepsPerRev));
    return true;
  }
  if (!strcmp(cmd, "spin")) {
    float v = a1 ? atof(a1) : 0;
    if (v == 0) { Console.println(F("Usage: spin <full steps/s>  (negative = reverse)")); return true; }
    if (busy()) return true;
    float mmS = fabsf(v) / stepsPerMm;
    if (mmS > maxSpeedMmS()) { mmS = maxSpeedMmS(); Console.printf("Limited to %.1f full steps/s\n", mmS * stepsPerMm); }
    moveAtRate(stepper.currentPosition() + (v > 0 ? SPIN_DISTANCE : -SPIN_DISTANCE), mmS);
    return true;
  }
  if (!strcmp(cmd, "spr")) {
    float v = a1 ? atof(a1) : 0;
    if (v <= 0) { Console.println(F("Usage: spr <full steps per rev>")); return true; }
    fullStepsPerRev = v; Console.printf("%.0f full steps per revolution\n", v); return true;
  }
  if (!strcmp(cmd, "en"))  { stepper.enable();  Console.println(F("Motor enabled (will drop out at the end of the next move unless 'hold on').")); return true; }
  if (!strcmp(cmd, "dis")) { stepper.disable(); Console.println(F("Motor released.")); return true; }
  if (!strcmp(cmd, "hold")) {
    if (!onOff(a1, flag)) { Console.println(F("Usage: hold on|off")); return true; }
    stepper.setHoldWhenIdle(flag); showStatus(); return true;
  }
  if (!strcmp(cmd, "dir")) {
    if (a1 && !strcasecmp(a1, "normal"))       stepper.setDirectionInverted(false);
    else if (a1 && !strcasecmp(a1, "reverse")) stepper.setDirectionInverted(true);
    else { Console.println(F("Usage: dir normal|reverse")); return true; }
    showStatus(); return true;
  }

  // ---- TMC2209 driver ----
  if (!strcmp(cmd, "current")) {
    long mA = a1 ? atol(a1) : 0;
    if (mA < 50 || mA > 2000) { Console.println(F("Usage: current <50-2000 mA RMS> [hold %]")); return true; }
    float hold = a2 ? atof(a2) : stepper.holdFraction() * 100.0f;
    stepper.setCurrent((uint16_t)mA, hold / 100.0f);
    Console.printf("Run current %u mA RMS, hold %.0f %%\n", stepper.runCurrent(), stepper.holdFraction() * 100.0f);
    return true;
  }
  if (!strcmp(cmd, "iscale")) {
    if (a1 && !strcasecmp(a1, "uart"))      stepper.setCurrentFromUart(true);
    else if (a1 && !strcasecmp(a1, "vref")) stepper.setCurrentFromUart(false);
    else { Console.println(F("Usage: iscale uart|vref")); return true; }
    Console.println(F("Done - 'driver' shows the current source."));
    return true;
  }
  if (!strcmp(cmd, "micro")) {
    long n = a1 ? atol(a1) : 0;
    if (busy()) return true;
    if (!stepper.setMicrosteps((uint16_t)n)) { Console.println(F("Usage: micro <1,2,4,8,16,32,64,128,256>")); return true; }
    showStatus(); return true;
  }
  if (!strcmp(cmd, "mode")) {
    if (a1 && !strcasecmp(a1, "stealth"))     stepper.setStealthChop(true);
    else if (a1 && !strcasecmp(a1, "spread")) stepper.setStealthChop(false);
    else { Console.println(F("Usage: mode stealth|spread")); return true; }
    Console.printf("Chopper mode: %s\n", a1); return true;
  }
  if (!strcmp(cmd, "interp")) {
    if (!onOff(a1, flag)) { Console.println(F("Usage: interp on|off")); return true; }
    stepper.setInterpolation(flag); Console.printf("Interpolation %s\n", flag ? "on" : "off"); return true;
  }
  if (!strcmp(cmd, "toff")) {
    long n = a1 ? atol(a1) : -1;
    if (n < 0 || n > 15) { Console.println(F("Usage: toff <0-15>")); return true; }
    stepper.setToff((uint8_t)n); Console.printf("TOFF %ld%s\n", n, n == 0 ? " (driver outputs OFF)" : ""); return true;
  }
  if (!strcmp(cmd, "blank")) {
    long n = a1 ? atol(a1) : 0;
    if (n != 16 && n != 24 && n != 32 && n != 36) { Console.println(F("Usage: blank <16|24|32|36>")); return true; }
    stepper.setBlankTime((uint8_t)n); Console.printf("Blank time %ld clocks\n", n); return true;
  }
  if (!strcmp(cmd, "tpwmthrs")) {
    if (!a1) { Console.println(F("Usage: tpwmthrs <0-1048575>")); return true; }
    stepper.setTpwmthrs((uint32_t)strtoul(a1, nullptr, 0)); Console.println(F("OK")); return true;
  }
  if (!strcmp(cmd, "tcoolthrs")) {
    if (!a1) { Console.println(F("Usage: tcoolthrs <0-1048575>")); return true; }
    stepper.setTcoolthrs((uint32_t)strtoul(a1, nullptr, 0)); Console.println(F("OK")); return true;
  }
  if (!strcmp(cmd, "sgthrs")) {
    long n = a1 ? atol(a1) : -1;
    if (n < 0 || n > 255) { Console.println(F("Usage: sgthrs <0-255>")); return true; }
    stepper.setStallThreshold((uint8_t)n); Console.printf("SGTHRS %ld (DIAG when SG_RESULT <= %ld)\n", n, 2 * n); return true;
  }
  if (!strcmp(cmd, "holddelay")) {
    long n = a1 ? atol(a1) : -1;
    if (n < 0 || n > 15) { Console.println(F("Usage: holddelay <0-15>")); return true; }
    stepper.setHoldDelay((uint8_t)n); Console.println(F("OK")); return true;
  }
  if (!strcmp(cmd, "powerdown")) {
    long n = a1 ? atol(a1) : -1;
    if (n < 0 || n > 255) { Console.println(F("Usage: powerdown <0-255>")); return true; }
    stepper.setPowerDownDelay((uint8_t)n); Console.println(F("OK")); return true;
  }
  if (!strcmp(cmd, "stall")) {
    if (!onOff(a1, flag)) { Console.println(F("Usage: stall on|off")); return true; }
    stepper.setStallStop(flag); Console.printf("Stall stop %s\n", flag ? "on" : "off"); return true;
  }
  if (!strcmp(cmd, "sg")) {
    Console.printf("SG_RESULT %u   TSTEP %lu   DIAG %d\n", stepper.stallResult(), (unsigned long)stepper.tstep(), stepper.diag());
    return true;
  }
  if (!strcmp(cmd, "watch")) {
    if (!onOff(a1, flag)) { Console.println(F("Usage: watch on|off")); return true; }
    watchSg = flag; Console.printf("Watch %s\n", flag ? "on" : "off"); return true;
  }
  if (!strcmp(cmd, "endstop")) {
    if (a1 && !strcasecmp(a1, "watch")) {
      if (!onOff(a2, flag)) { Console.println(F("Usage: endstop watch on|off")); return true; }
      endstopWatch = flag; Console.printf("Endstop watch %s\n", flag ? "on" : "off"); return true;
    }
    if (a1) {
      if (!strcasecmp(a1, "high"))          endstopActiveHigh = true;
      else if (!strcasecmp(a1, "low"))      endstopActiveHigh = false;
      else if (!strcasecmp(a1, "pullup"))   endstopPull = INPUT_PULLUP;
      else if (!strcasecmp(a1, "pulldown")) endstopPull = INPUT_PULLDOWN;
      else if (!strcasecmp(a1, "nopull"))   endstopPull = INPUT;
      else if (!strcasecmp(a1, "analog"))   endstopAnalog = true;
      else if (!strcasecmp(a1, "digital"))  endstopAnalog = false;
      else { Console.println(F("Usage: endstop [high|low|pullup|pulldown|nopull|analog|digital|watch on|off]")); return true; }
      pinMode(PIN_ENDSTOP, endstopPull);
      syncEndstop();
    }
    showEndstop(); return true;
  }
  return false;
}
