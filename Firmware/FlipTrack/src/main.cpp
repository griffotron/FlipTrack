#include <Arduino.h>
#include <Machine.h>
#include <Settings.h>
#include <Commands.h>
#include <WebStatus.h>
#include <Stepper.h>
#include <Solenoids.h>
#include <Party.h>
#include <Console.h>
#include <WebUi.h>
#include <Clock.h>
#include <PixelFont.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>

// ============================================================================
//  FlipTrack! Brace yourselves, there's a lot of code here.
//  hopefully it's tidy enough for you to work out what's going on, and there
//  are tons of comments to help, but running it through an LLM will give you a
//  good breakdown I reckon. I really must add some tests as the sound of the
//  carriage slamming into the end of the track at high speed and the pulley
//  spinning on the bel is not a nice one, haha!
//  
//  So, fetch a coffee and get stuck in. Here goes...
//
//  The carriage travels left -> right (increasing position). Each column of
//  pixel blocks is 'pitchMm' wide. When the carriage reaches a column, the
//  solenoids for the rows that need flipping are pulsed for exactly the time
//  the carriage takes to travel one block width:
//
//        pulse time = (block width / carriage speed) * pulseScalePct / 100
//
//  so a faster carriage automatically gives a shorter pulse. Everything is
//  tuned over the serial port - type "help". The TMC2209 stepper driver is
//  configured over its UART from the same prompt.
// ============================================================================

static const float   R_SENSE = 0.10f;       // ohms, the two 100 mOhm sense resistors on the board
static const uint8_t DRIVER_ADDRESS = 0;    // set by MS1/MS2 at power-up: 0 when both are low

// One entry per row, solenoid 1 first.
static const uint8_t SOLENOID_PINS[NUM_ROWS] = {9, 10, 11, 12, 13, 14, 21, 47, 48};
unsigned long maxPulseUs = 1000000UL;           // coil safety cap on one pulse (1 s); 'maxpulse <ms>' changes it

// ---------------------------- Tunable settings ------------------------------
float stepsPerMm    = 2.5f;  // FULL steps per mm of carriage travel (tune with jog)
float pitchMm       = 17.0f;   // width of one block / column
float speedMmS      = 20.0f;   // carriage cruise speed while running
float accelMmS2     = 500.0f;  // acceleration / deceleration (0 = no ramp)
float startSpeedMmS = 10.0f;   // speed the ramp starts from
float pulseScalePct = 100.0f;  // 100 = solenoid on for exactly one block-width of travel
float originMm      = 0.0f;    // carriage position that lines up with the start of column 1
float leftOffsetMm  = 20.0f;   // dead zone at the left: from where the carriage starts a run to the start of column 1
float rightOffsetMm = 0.0f;    // dead zone at the right: from the end of the last column to where the run ends
uint8_t numCols     = 40;       // columns covered by a run

float fullStepsPerRev = 200.0f;          // 1.8 degree motor, used by 'rev'

// ---------------------------- State -----------------------------------------
Stepper stepper(PIN_STEP, PIN_DIR, PIN_ENABLE, PIN_DIAG, Serial1, PIN_UART_RX, PIN_UART_TX, R_SENSE, DRIVER_ADDRESS);
Solenoids solenoids(SOLENOID_PINS, NUM_ROWS);
Party party(solenoids);

uint16_t pattern[MAX_COLS];     // bit r set => flip row r+1 in this column (up to 16 rows)

bool          runActive = false;
static uint16_t      runMasks[MAX_COLS];     // the pattern as it was when the run started
static unsigned long runPulseUs = 0;

static bool          wasMoving = false;
static bool          partyWasActive = false;
bool          watchSg = false;
static unsigned long lastWatchMs = 0;

static const unsigned long ENDSTOP_DEBOUNCE_MS = 5;
bool          endstopActiveHigh = true;   // level the sensor outputs when triggered; 'endstop high|low' flips it
uint8_t       endstopPull = INPUT_PULLUP; // the PCB has no resistor on this line, and open-collector sensors need one
bool          endstopTriggered = false;   // debounced state
static bool          endstopRaw = false;         // latest reading, waiting out the debounce
static unsigned long endstopChangedMs = 0;
bool          endstopAnalog = false;      // judge by voltage instead of the digital input ('endstop analog|digital')
static bool          endstopAnalogHigh = false;  // last level seen in analog mode (the Schmitt trigger's memory)
static unsigned long endstopSampleUs = 0;
bool          endstopWatch = false;       // 'endstop watch on': print the pin voltage continuously
static unsigned long endstopWatchMs = 0;
static const int     ENDSTOP_ANALOG_HIGH_MV = 1400;   // analog mode: at or above this the line counts as high...
static const int     ENDSTOP_ANALOG_LOW_MV  = 1000;   // ...at or below this as low

// Homing: jog right until the end stop triggers, backing off to the left first if it is already triggered.
HomingState   homing = HOMING_OFF;
float         homeSpeedMmS = 10.0f;       // slow, so the carriage stops promptly when the end stop triggers
float         homePosMm = 0.0f;           // position the carriage reports when homed: at rest, just clear of the end stop
static const float   HOME_BACKOFF_MM = 10.0f;
static const float   HOME_RELEASE_MM = 2.0f;     // after the trigger, back off this far so it rests with the sensor clear

// Calibration: a strip of known length fitted to the end stop makes it trigger that far early. The carriage seeks the
// strip's trigger point, backs off and waits for the strip to be removed, then seeks the real end stop. The steps counted
// between the two trigger points are the steps for the strip's length.
static const float         CAL_STRIP_MM  = 150.0f;   // default strip length ('calibrate <mm>' overrides it)
static const float         CAL_BACKOFF_MM = 5.0f;    // back off this far after the first trigger so the sensor is clear
static const unsigned long CAL_PAUSE_MS  = 3000;     // time allowed to remove the strip
float         calStripMm = CAL_STRIP_MM;
static long          calStripPos = 0;                // position (pulses) at the strip's trigger point
static unsigned long calPauseEndMs = 0;
static bool calibrating() { return homing >= CAL_SEEK_STRIP && homing <= CAL_SEEK_STOP; }

// Wipe: from the homed position, sweep rapidly left to a fixed point. The sweep resets every pixel, clearing the display,
// and leaves the carriage at the left ready for a run. 'ready' does home + wipe in one go.
bool          isHomed = false;            // true once homing has fixed the position (lost on a stall, 'zero' or a new homing)
static bool          wipeAfterHome = false;      // the current homing was started by 'ready' or 'go' and ends with a wipe
static uint8_t       wipeAfterHomeCol = 0;       // ...a wipe of the whole display (0), or only from this column on (time mode)
static bool          runAfterWipe = false;       // ...and, for 'go', the wipe is followed by a run
static long          wipeTargetPos = 0;          // where the wipe in progress ends, in pulses
float         wipeSpeedMmS = 100.0f;      // rapid, so the pixels are flipped over by the sweep
float         wiperOffsetMm = 5.0f;       // the wiper head sits this far to the right of the flipper head ('wiperoffset <mm>')
uint8_t       wipeMarginCols = 1;         // time mode wipes and redraws this many columns left of the first one that changed
static bool          wipePartial = false;        // the wipe in progress stops at column wipeFirstCol instead of going all the way left
static uint8_t       wipeFirstCol = 0;
static uint8_t       runFirstCol = 0;            // the run in progress starts at this column (0 = the whole display)
static long          runStartPos = 0;            // where it started, in pulses: the pulse lengths follow the acceleration from here

// What the display is showing. A sweep to the left clears every pixel it passes and a run sets the ones it fires, so after a
// full wipe the display is known to be blank, and every pixel set since then is recorded here. That lets time mode wipe and
// redraw only the part of the display that has changed. Anything that might have disturbed the pixels (a manual move, a
// stop, a stall) forgets it, and the next update then does a full redraw.
struct DisplayLayout { float origin, pitch, leftOffset, rightOffset, home, spmm; uint8_t cols; uint16_t micro; };
static uint16_t      shown[MAX_COLS];
bool          shownValid = false;
static DisplayLayout shownLayout;                // the geometry the record is valid for
bool          inUserCommand = false;      // set while a console / web command is being run

// Time mode: shows the local time and keeps it up to date.
bool          timeMode = false;
bool          timeUpdating = false;       // an update (wipe and redraw) is under way
uint8_t       timeFromCol = 0;            // the first column of the update under way (0 = the whole display)
Clock         clk;                        // the date, time and temperature (Clock.cpp)

// Party mode with the display: print PARTY!!! as many times as fit (home, wipe, run), play the song, then wipe the display
// and take the carriage back home.
PartyPhase    partyPhase = PP_OFF;
uint8_t       partySong = 0;              // what to play once the text is on the display
float         partyBpm = 0;
bool          partyLoop = false;

// The push button and the startup sequence. After power-up the button's LED flashes until the button is pressed; the press
// runs the startup sequence (the steps below that are switched on). Holding the button for 3 seconds restarts the board.
uint8_t       buttonLedMode = BTN_LED_PRINTING;
bool          buttonActivated = false;    // the button (or the 'startup' command) has been used since power-up
static unsigned long buttonHeldMs = 0;           // how long the button has been held down
bool          startupTest = false;        // print the diagonal stripes test pattern
bool          startupMessage = true;      // print startupText, centred
bool          startupClock = true;        // start time mode (shows what the Clock card is set to show)
char          startupText[32] = "FLIPTRACK";
bool          startupActive = false;      // the sequence is under way
static bool          startupPrinting = false;    // ...and a print it started has not finished yet
static uint8_t       startupStage = 0;           // 0 test pattern, 1 message, 2 clock, 3 finished
static unsigned long startupDoneMs = 0;          // when the last print finished
static bool          startupHadPrint = false;    // ...and there was one, so the clock waits 5 seconds after it
static const unsigned long STARTUP_CLOCK_DELAY_MS = 5000;
static const unsigned long BUTTON_RESET_MS = 3000;

// ---------------------------- Unit helpers ----------------------------------
// Stepper position units are STEP PULSES = microsteps; the settings above are in mm / full steps.
float ms()                { return (float)stepper.microsteps(); }
float pulsesPerMm()       { return stepsPerMm * ms(); }
long  mmToPos(float mm)   { return lroundf(mm * pulsesPerMm()); }
float posToMm(long pos)   { return pos / pulsesPerMm(); }
long  fsToPos(float fs)   { return lroundf(fs * ms()); }
float maxSpeedMmS()       { return Stepper::maxStepsPerSec() / pulsesPerMm(); }
float effectiveSpeedMmS() { return fminf(speedMmS, maxSpeedMmS()); }

// Distance needed to accelerate to cruise speed (and, equally, to stop again).
float rampDistanceMm() {
  if (accelMmS2 <= 0) return 0;
  float v = effectiveSpeedMmS();
  float v0 = fminf(startSpeedMmS, v);
  return (v * v - v0 * v0) / (2.0f * accelMmS2);
}

void moveAtRate(long pos, float cruiseMmS) {
  stepper.setMotion(accelMmS2 * pulsesPerMm(), startSpeedMmS * pulsesPerMm());
  stepper.moveTo(pos, cruiseMmS * pulsesPerMm());
}

void moveAt(long pos) { moveAtRate(pos, effectiveSpeedMmS()); }

// Solenoid on-time for one block at the current speed, in microseconds.
float pulseUsWanted(float speed) { return (pitchMm / speed) * 1e6f * (pulseScalePct / 100.0f); }
bool pulseClipped(float speed) { return pulseUsWanted(speed) > (float)maxPulseUs; }
unsigned long pulseUsFor(float speed) {
  float us = pulseUsWanted(speed);
  if (us > (float)maxPulseUs) us = (float)maxPulseUs;      // the safety cap: the solenoid is then on for less than the block takes to pass
  return (unsigned long)us;
}
static long columnTriggerPos(uint8_t col) { return mmToPos(originMm + col * pitchMm); }

static DisplayLayout currentLayout() {
  return {originMm, pitchMm, leftOffsetMm, rightOffsetMm, homePosMm, stepsPerMm, numCols, stepper.microsteps()};
}
static bool sameLayout(const DisplayLayout& a, const DisplayLayout& b) {
  return a.origin == b.origin && a.pitch == b.pitch && a.leftOffset == b.leftOffset && a.rightOffset == b.rightOffset &&
         a.home == b.home && a.spmm == b.spmm && a.cols == b.cols && a.micro == b.micro;
}

// Seconds the carriage takes to cover the first dMm of a move that starts from rest: it accelerates from the start speed up
// to the cruise speed, then holds that.
static float moveTimeS(float dMm, float cruise) {
  if (dMm <= 0) return 0;
  float v0 = fminf(startSpeedMmS, cruise);
  if (accelMmS2 <= 0 || v0 >= cruise) return dMm / cruise;
  float dRamp = (cruise * cruise - v0 * v0) / (2.0f * accelMmS2);
  if (dMm <= dRamp) return (sqrtf(v0 * v0 + 2.0f * accelMmS2 * dMm) - v0) / accelMmS2;
  return (cruise - v0) / accelMmS2 + (dMm - dRamp) / cruise;
}

// Solenoid on-time for one column of the run in progress: the time the carriage takes to cross a block at that point of the
// move, so a column fired while the carriage is still accelerating gets a proportionally longer pulse. At cruise speed this is
// just pitch / speed. A run that starts part way along the display (time mode's partial update) has no run-up of its own.
static unsigned long columnPulseUs(uint8_t col) {
  float eff = effectiveSpeedMmS();
  float d = fmaxf(0.0f, posToMm(columnTriggerPos(col) - runStartPos));
  float t = moveTimeS(d + pitchMm, eff) - moveTimeS(d, eff);
  if (!(t > 0)) t = pitchMm / eff;
  float us = t * 1e6f * (pulseScalePct / 100.0f);
  if (us > (float)maxPulseUs) us = (float)maxPulseUs;
  return (unsigned long)us;
}

// The whole track: left dead zone + the columns + right dead zone. A run covers it left to right, and the wipe covers it
// right to left from the homed position, so a run that starts at the ready position ends back at the homed position.
float travelMm()      { return leftOffsetMm + numCols * pitchMm + rightOffsetMm; }
float readyPosMm()    { return homePosMm - travelMm(); }       // where the carriage waits to start a run

// Called before a command starts something. Time mode's own moves are not commands, so they are not stopped by it.
bool busy() {
  if (inUserCommand && timeMode) {
    Console.println(F("Time mode is on - 'time off' (or 'stop') first."));
    return true;
  }
  if (inUserCommand && partyPhase != PP_OFF) {
    Console.println(F("Party mode is under way - 'stop' ends it."));
    return true;
  }
  if (!runActive && stepper.done() && !party.active() && (homing == HOMING_OFF || homing == HOMING_FAILED)) {
    if (inUserCommand) shownValid = false;      // a manual move or run can change pixels, so the record of the display is lost
    return false;
  }
  Console.println(F("Busy - 'stop' first."));
  return true;
}

// ---------------------------- Run control -----------------------------------
// The solenoids are fired by their own timer interrupt: startRun() hands it every column's trigger position, pulse length
// and rows, and it fires each one as the carriage reaches it. All that is left here is noticing that the run has finished.
static void serviceRun() {
  if (!runActive) return;
  if (solenoids.runRemaining() == 0 && stepper.done()) {
    runActive = false;
    wasMoving = false;          // 'Run complete' replaces the generic 'Move complete' message
    for (uint8_t c = runFirstCol; c < numCols; c++) shown[c] |= runMasks[c];      // those pixels are now flipped
    Console.println(F("Run complete."));
  }
}

// Runs from column firstCol (0-based) to the end of the display. Time mode starts part way along when only the right-hand
// end of the display needs redrawing.
void startRun(uint8_t firstCol) {
  if (busy()) return;
  if (stepper.currentPosition() > columnTriggerPos(firstCol) + 1) {     // +1 pulse of rounding slack
    Console.printf("Carriage is already past column %u. Use 'return' (or 'jog') first.\n", firstCol + 1);
    return;
  }
  float eff = effectiveSpeedMmS();
  runPulseUs = pulseUsFor(eff);
  runFirstCol = firstCol;
  runStartPos = stepper.currentPosition();
  runActive = true;

  // Work out every column's trigger position and pulse now (floating point is fine here), then let the interrupt do the firing.
  // Blank columns are left out.
  Solenoids::RunColumn columns[Solenoids::MAX_RUN_COLUMNS];
  uint8_t n = 0;
  for (uint8_t c = 0; c < MAX_COLS; c++) runMasks[c] = pattern[c];
  for (uint8_t c = firstCol; c < numCols && n < Solenoids::MAX_RUN_COLUMNS; c++) {
    if (!runMasks[c]) continue;
    columns[n++] = {(int32_t)columnTriggerPos(c), (uint32_t)columnPulseUs(c), runMasks[c]};
  }
  solenoids.armRun(columns, n, stepper.positionPointer());
  if (firstCol == 0) Console.printf("Running %u column(s) at %.1f mm/s, pulse %.1f ms\n", numCols, eff, runPulseUs / 1000.0f);
  else Console.printf("Running columns %u-%u at %.1f mm/s, pulse %.1f ms at full speed\n", firstCol + 1, numCols, eff, runPulseUs / 1000.0f);
  if (pulseClipped(eff))
    Console.printf("WARNING: a block takes %.0f ms to pass but pulses are capped at %lu ms, so the solenoids will be on for too short "
                   "a time. Raise 'maxpulse' (ms), or run faster.\n", pulseUsWanted(eff) / 1000.0f, maxPulseUs / 1000);
  float ramp = rampDistanceMm();
  float leadIn = posToMm(columnTriggerPos(firstCol) - stepper.currentPosition());
  if (leadIn + 0.01f < ramp && firstCol == 0)
    Console.printf("Note: only %.1f mm run-up before column 1 but %.1f mm needed to reach full speed - "
                  "the early columns' pulses are lengthened to match the speed the carriage actually has. "
                  "Increase 'leftoffset' for an even run.\n", leadIn, ramp);
  if (rightOffsetMm + 0.01f < ramp)
    Console.printf("WARNING: the %.1f mm right dead zone is shorter than the %.1f mm braking distance - "
                  "the carriage will be slowing down before the last column is done. Increase 'rightoffset'.\n", rightOffsetMm, ramp);
  // The run ends at the far side of the right dead zone, which is also where the carriage brakes.
  moveAt(mmToPos(originMm + numCols * pitchMm + rightOffsetMm));
}

void stopAll() {
  stepper.halt();
  party.stop();
  partyWasActive = false;
  runActive = false;
  homing = HOMING_OFF;          // also clears a homing error
  wipeAfterHome = false;
  runAfterWipe = false;
  wipePartial = false;
  wasMoving = false;
  solenoids.disarmRun();
  solenoids.allOff();
  shownValid = false;           // it may have been stopped part way through a wipe or a run
  timeUpdating = false;
  partyPhase = PP_OFF;
  startupActive = false;
  startupPrinting = false;
  if (timeMode) { timeMode = false; Console.println(F("Time mode off.")); }
}

// ---------------------------- Homing ----------------------------------------
static void failHoming(float backedOffMm) {
  stepper.halt();
  homing = HOMING_FAILED;
  wasMoving = false;
  Console.printf("HOMING ERROR: the end stop is still triggered after backing off %.1f mm. "
                "The carriage has stopped; 'stop' clears the error, 'home' tries again.\n", backedOffMm);
}

static void beginHomingSeek() {
  homing = HOMING_SEEK;
  Console.printf("Homing: moving right at %.1f mm/s until the end stop triggers\n", fminf(homeSpeedMmS, maxSpeedMmS()));
  moveAtRate(stepper.currentPosition() + SPIN_DISTANCE, homeSpeedMmS);
}

// firstCol = 0 wipes the whole display and ends at the ready position. A larger firstCol (time mode only) sweeps just far
// enough left to clear that column and everything to its right. The wiper head is wiperOffsetMm to the right of the flipper
// head, so the carriage has to go that much further left for the wiper to reach the start of the column; the run that
// follows begins from rest there.
static void beginWipe(uint8_t firstCol = 0) {
  wipePartial = firstCol > 0;
  wipeFirstCol = firstCol;
  wipeTargetPos = wipePartial ? columnTriggerPos(firstCol) - mmToPos(wiperOffsetMm) : mmToPos(readyPosMm());
  float speed = fminf(wipeSpeedMmS, maxSpeedMmS());
  homing = HOMING_WIPE;
  if (wipePartial)
    Console.printf("Wiping columns %u-%u: moving %.1f mm left to %.2f mm at %.1f mm/s\n", firstCol + 1, numCols,
                  homePosMm - posToMm(wipeTargetPos), posToMm(wipeTargetPos), speed);
  else
    Console.printf("Wiping: moving %.1f mm left (%u columns x %.1f mm + %.1f mm + %.1f mm dead zones) to %.2f mm at %.1f mm/s\n",
                  travelMm(), numCols, pitchMm, leftOffsetMm, rightOffsetMm, posToMm(wipeTargetPos), speed);
  moveAtRate(wipeTargetPos, wipeSpeedMmS);
}

// Absolute wipe, so the end point is the same every time. Needs a known position, i.e. homed first.
void startWipe() {
  if (busy()) return;
  if (!isHomed) { Console.println(F("Not homed - run 'home' first so the carriage position is known.")); return; }
  wipeAfterHome = false;
  runAfterWipe = false;
  beginWipe();
}

// Homing (find the end stop, back off 1 mm), optionally followed by a wipe and a run. wipeFromCol > 0 (time mode) makes the
// wipe only go as far as that column, leaving the columns before it alone.
void startHoming(bool thenWipe, bool thenRun, uint8_t wipeFromCol) {
  if (busy()) return;
  wipeAfterHome = thenWipe;
  wipeAfterHomeCol = wipeFromCol;
  runAfterWipe = thenRun;
  isHomed = false;
  if (endstopTriggered) {
    shownValid = false;         // backing off to the left sweeps the wiper over the right-hand end of the display
    homing = HOMING_BACKOFF;
    Console.printf("Homing: the end stop is already triggered - backing off %.0f mm to the left first\n", HOME_BACKOFF_MM);
    moveAtRate(stepper.currentPosition() - mmToPos(HOME_BACKOFF_MM), homeSpeedMmS);
  } else {
    beginHomingSeek();
  }
}

void startCalibration(float stripMm) {
  if (busy()) return;
  if (stripMm <= 0) { Console.println(F("Usage: calibrate [strip length in mm]")); return; }
  if (endstopTriggered) {
    Console.println(F("The end stop is triggered - move the carriage about 10 mm further left of it than the strip's length, "
                     "with the strip not yet fitted, then try again."));
    return;
  }
  calStripMm = stripMm;
  wipeAfterHome = false;
  runAfterWipe = false;
  isHomed = false;
  homing = CAL_SEEK_STRIP;
  Console.printf("Calibrating with a %.1f mm strip: moving right at %.1f mm/s until the strip triggers the end stop\n",
                calStripMm, fminf(homeSpeedMmS, maxSpeedMmS()));
  moveAtRate(stepper.currentPosition() + SPIN_DISTANCE, homeSpeedMmS);
}

// Both seeks run at the same speed and stop the instant the (debounced) trigger is seen, so the detection delay is the same
// at both points and cancels out of the measured distance.
static void serviceCalibration() {
  if (homing == CAL_SEEK_STRIP) {
    if (endstopTriggered) {
      stepper.halt();
      calStripPos = stepper.currentPosition();
      homing = CAL_BACKOFF;
      Console.printf("Strip trigger found - backing off %.1f mm\n", CAL_BACKOFF_MM);
      moveAtRate(calStripPos - mmToPos(CAL_BACKOFF_MM), homeSpeedMmS);
    } else if (stepper.done()) {
      homing = HOMING_OFF;
      Console.println(F("Calibration stopped before the end stop was reached."));
    }
  } else if (homing == CAL_BACKOFF) {
    if (!stepper.done()) return;
    if (endstopTriggered) { failHoming(CAL_BACKOFF_MM); return; }
    homing = CAL_PAUSE;
    wasMoving = false;
    calPauseEndMs = millis() + CAL_PAUSE_MS;
    Console.printf("REMOVE THE STRIP NOW - continuing in %lu s\n", CAL_PAUSE_MS / 1000);
  } else if (homing == CAL_PAUSE) {
    if ((long)(millis() - calPauseEndMs) < 0) return;
    if (endstopTriggered) { failHoming(CAL_BACKOFF_MM); return; }       // the sensor should be clear by now
    homing = CAL_SEEK_STOP;
    Console.println(F("Moving right to the end stop"));
    moveAtRate(stepper.currentPosition() + SPIN_DISTANCE, homeSpeedMmS);
  } else if (homing == CAL_SEEK_STOP) {
    if (endstopTriggered) {
      stepper.halt();
      long pulses = stepper.currentPosition() - calStripPos;
      if (pulses <= mmToPos(5.0f)) {         // the strip cannot have been fitted: both triggers were the same spot
        homing = HOMING_OFF;
        wasMoving = false;
        Console.printf("CALIBRATION FAILED: only %ld pulses between the two triggers. Was the strip fitted? Nothing changed.\n", pulses);
        return;
      }
      float oldSpmm = stepsPerMm;
      stepsPerMm = (float)pulses / (calStripMm * ms());
      Console.printf("Calibration: %ld pulses (%.0f full steps at %u microsteps) = %.1f mm\n",
                    pulses, pulses / ms(), stepper.microsteps(), calStripMm);
      Console.printf("Steps/mm %.3f (was %.3f) - applied. Note it down if you want it as the default.\n", stepsPerMm, oldSpmm);
      // The carriage is now at the real end stop: finish like a normal homing.
      stepper.setCurrentPosition(mmToPos(homePosMm + HOME_RELEASE_MM));
      homing = HOMING_RELEASE;
      Console.printf("End stop reached - backing off %.1f mm so the carriage rests clear of the sensor\n", HOME_RELEASE_MM);
      moveAtRate(mmToPos(homePosMm), homeSpeedMmS);
    } else if (stepper.done()) {
      homing = HOMING_OFF;
      Console.println(F("Calibration stopped before the end stop was reached."));
    }
  }
}

static void serviceHoming() {
  if (homing >= CAL_SEEK_STRIP && homing <= CAL_SEEK_STOP) { serviceCalibration(); return; }
  if (homing == HOMING_BACKOFF) {
    if (!stepper.done()) return;
    if (endstopTriggered) failHoming(HOME_BACKOFF_MM);
    else beginHomingSeek();
  } else if (homing == HOMING_SEEK) {
    if (endstopTriggered) {
      stepper.halt();
      stepper.setCurrentPosition(mmToPos(homePosMm + HOME_RELEASE_MM));    // this is the trigger point
      homing = HOMING_RELEASE;
      Console.printf("Homing: end stop reached - backing off %.1f mm so the carriage rests clear of the sensor\n", HOME_RELEASE_MM);
      moveAtRate(mmToPos(homePosMm), homeSpeedMmS);
    } else if (stepper.done()) {            // stopped by something else, e.g. stall detection
      homing = HOMING_OFF;
      Console.println(F("Homing stopped before the end stop was reached."));
    }
  } else if (homing == HOMING_RELEASE) {
    if (!stepper.done()) return;
    if (endstopTriggered) {
      failHoming(HOME_RELEASE_MM);
    } else {
      isHomed = true;
      Console.printf("Homed: resting %.1f mm clear of the end stop, position %.2f mm\n", HOME_RELEASE_MM, homePosMm);
      if (wipeAfterHome) {
        beginWipe(wipeAfterHomeCol);
      } else {
        homing = HOMING_OFF;
        wasMoving = false;      // 'Homed' replaces the generic 'Move complete' message
      }
    }
  } else if (homing == HOMING_WIPE) {
    if (!stepper.done()) return;
    homing = HOMING_OFF;
    long target = wipeTargetPos;
    if (stepper.currentPosition() != target) {      // stopped short, e.g. by stall detection: the loop reports it
      isHomed = false;
      shownValid = false;
      wipePartial = false;
      Console.println(F("Wipe stopped before it finished."));
      return;
    }
    wasMoving = false;          // 'Ready' replaces the generic 'Move complete' message
    if (wipePartial) {          // time mode: columns wipeFirstCol onwards are now blank, the ones before it are untouched
      wipePartial = false;
      for (uint8_t c = wipeFirstCol; c < MAX_COLS; c++) shown[c] = 0;
      if (runAfterWipe) {
        runAfterWipe = false;
        Console.printf("Columns %u-%u cleared. Redrawing them.\n", wipeFirstCol + 1, numCols);
        startRun(wipeFirstCol);
      } else {
        Console.printf("Columns %u-%u cleared.\n", wipeFirstCol + 1, numCols);
      }
      return;
    }
    originMm = posToMm(target) + leftOffsetMm;      // column 1 starts one left dead zone in from the ready position
    memset(shown, 0, sizeof(shown));                // the whole display is blank, so what is on it is known
    shownValid = true;
    shownLayout = currentLayout();
    if (runAfterWipe) {
      runAfterWipe = false;
      Console.printf("Ready: carriage at %.2f mm, display cleared, column 1 at %.2f mm. Starting the run.\n", posToMm(target), originMm);
      startRun();
    } else {
      Console.printf("Ready: carriage at %.2f mm, display cleared, column 1 at %.2f mm - use 'run'.\n", posToMm(target), originMm);
    }
  }
}

// ---------------------------- Pattern ---------------------------------------
void showPattern() {
  Console.printf("Pattern (%u columns, row 1 at top; X = flip):\n", numCols);
  Console.print(F("     "));
  for (uint8_t c = 0; c < numCols; c++) Console.printf("%u", (c + 1) % 10);
  Console.println();
  for (uint8_t r = 0; r < NUM_ROWS; r++) {
    Console.printf("  r%u ", r + 1);
    for (uint8_t c = 0; c < numCols; c++) Console.print((pattern[c] & (1 << r)) ? 'X' : '.');
    Console.println();
  }
}

// ---------------------------- Text ------------------------------------------
// The font is in PixelFont.cpp: every character is 7 rows tall and up to 4 columns wide; one blank column goes between them.
uint8_t textRow   = 2;     // pattern row the top of the text sits on (the display has 9 rows, so 1-3; 2 centres it)
uint8_t textAlign = 0;     // 0 = left, 1 = centre, 2 = right
bool    textInvert = false;    // 'text' / 'print' light the whole display and leave the letters unlit (not saved)
uint8_t clockAlign = 1;    // where the clock sits in the columns (time mode), same values as textAlign; centred until set

// Replaces the pattern with the message, as many characters as fit in the current number of columns.
void buildText(const char* msg) {
  const Glyph* seq[MAX_COLS];
  uint8_t n = 0;
  uint16_t width = 0;
  bool truncated = false, unknown = false;
  for (const char* p = msg; *p; p++) {
    const Glyph* g = findGlyph(*p);
    if (!g) { g = findGlyph('?'); unknown = true; }
    uint16_t add = glyphWidth(g) + (n ? 1 : 0);
    if (width + add > numCols || n >= MAX_COLS) { truncated = true; break; }
    seq[n++] = g;
    width += add;
  }

  for (uint8_t c = 0; c < MAX_COLS; c++) pattern[c] = 0;
  uint8_t start = textAlign == 1 ? (numCols - width) / 2 : textAlign == 2 ? numCols - width : 0;
  uint8_t col = start;
  for (uint8_t i = 0; i < n; i++) {
    uint8_t w = glyphWidth(seq[i]);
    for (uint8_t x = 0; x < w; x++)
      for (uint8_t r = 0; r < TEXT_ROWS; r++)
        if (seq[i]->rows[r][x] == '#' && textRow - 1 + r < NUM_ROWS) pattern[col + x] |= (uint16_t)(1u << (textRow - 1 + r));
    col += w + 1;
  }
  Console.printf("Text uses %u of %u columns, rows %u-%u\n", width, numCols, textRow, textRow + TEXT_ROWS - 1);
  if (truncated) Console.printf("WARNING: the text is too long for %u columns and was cut short. Raise 'cols' (max %u) to fit more.\n", numCols, MAX_COLS);
  if (unknown)   Console.println(F("Some characters are not in the font and were shown as '?'. Available: A-Z 0-9 space . , ! ? - : '"));
  showPattern();
}

// ---------------------------- Time mode -------------------------------------
// Draws the Clock's date, time and temperature (what is shown and how it is laid out is in Clock.cpp) and redraws whatever
// changes. The display can only be cleared by sweeping left from the right-hand end, so an update wipes from the right-hand
// end as far as the first column that differs from what is shown, then redraws everything from there to the right. When only
// the last minute digit changes that is just that digit; when only the temperature changes it is just the temperature.
char timeSig[96] = "";                         // what the last update was for, so an unchanged display is left alone

void showTime() {
  struct tm t;
  if (clk.now(t)) Console.printf("Time %02d:%02d:%02d   zone %s\n", t.tm_hour, t.tm_min, t.tm_sec, clk.timeZone());
  else Console.printf("The clock has not been set yet   zone %s\n", clk.timeZone());
  Console.printf("Time mode %s%s%s\n", timeMode ? "on" : "off", clk.text()[0] ? ", display shows " : "", clk.text());
  Console.printf("Showing: %s%s%s (needs %u columns, the display has %u)\n", clk.showDate() ? "date " : "", clk.showTemperature() ? "temperature " : "",
                 clk.showTime() ? "time" : "", clk.layoutWidth(), numCols);
}

void startTimeMode() {
  if (numCols < clk.layoutWidth()) {
    Console.printf("Time mode needs at least %u columns for what it shows (it is set to %u) - try 'cols %u'.\n", clk.layoutWidth(), numCols, clk.layoutWidth());
    return;
  }
  if (busy()) return;
  shownValid = false;           // start from a known blank display
  timeSig[0] = 0;
  clk.refreshTemperature();     // fetch the temperature straight away
  timeUpdating = false;
  timeMode = true;
  Console.println(F("Time mode on. The first update homes, wipes and draws the whole display; after that only what changes is redrawn."));
}

static void serviceTime() {
  static unsigned long lastCheckMs = 0;
  static bool waitingNoted = false;

  // The temperature request goes only while the carriage is idle, and only when time mode wants it.
  clk.service(timeMode, stepper.done() && !runActive && homing == HOMING_OFF);

  if (!timeMode) { waitingNoted = false; return; }
  if (homing == HOMING_FAILED) { timeMode = false; Console.println(F("Time mode off: homing failed.")); return; }
  if (!stepper.done() || runActive || party.active() || homing != HOMING_OFF) return;      // an update is under way
  if (timeUpdating) {
    timeUpdating = false;
    Console.printf("Time mode: showing %s\n", clk.text());
  }
  if (millis() - lastCheckMs < 250) return;
  lastCheckMs = millis();
  if (clk.fetching()) return;     // let the weather request finish first, so its radio traffic is not during a run

  struct tm t = {};
  bool clockOk = clk.now(t);
  if ((clk.showDate() || clk.showTime()) && !clockOk) {
    if (!waitingNoted) Console.println(F("Time mode: waiting for the clock - it is set over Wi-Fi (NTP), or with 'clock <unix time>'."));
    waitingNoted = true;
    return;
  }
  waitingNoted = false;

  if (numCols < clk.layoutWidth()) { timeMode = false; Console.println(F("Time mode off: too few columns for what it shows.")); return; }
  clk.render(t, pattern, MAX_COLS, numCols, NUM_ROWS, textRow, clockAlign);

  // Only act when what is to be shown (or where it goes) has changed since the last update.
  char sig[sizeof(timeSig)];
  snprintf(sig, sizeof(sig), "%s|%u|%u|%u", clk.text(), numCols, clockAlign, textRow);
  if (!strcmp(sig, timeSig)) return;
  strlcpy(timeSig, sig, sizeof(timeSig));

  // Decide how much has to be redrawn. Every update starts with the short homing routine, which finds the end stop again so
  // the position is exact, so only the record of what is on the display matters here.
  uint8_t first = 0;
  bool partial = shownValid && sameLayout(shownLayout, currentLayout());
  if (partial) {
    int diff = -1;
    for (uint8_t c = 0; c < numCols; c++) if (pattern[c] != shown[c]) { diff = c; break; }
    if (diff < 0) { Console.printf("Time mode: %s needs no change\n", clk.text()); return; }
    first = (uint8_t)(diff > wipeMarginCols ? diff - wipeMarginCols : 0);     // start a little to the left of the change
  }

  timeUpdating = true;
  timeFromCol = first;
  if (first == 0) Console.printf("Time mode: %s - redrawing the whole display\n", clk.text());
  else Console.printf("Time mode: %s - redrawing columns %u-%u only\n", clk.text(), first + 1, numCols);

  startHoming(true, true, first);   // home, wipe (the whole display or from column `first`), run
}

// ---------------------------- Party show ------------------------------------
static uint16_t textWidth(const char* msg) {
  uint16_t width = 0;
  bool first = true;
  for (const char* p = msg; *p; p++) {
    const Glyph* g = findGlyph(*p);
    if (!g) g = findGlyph('?');
    width += glyphWidth(g) + (first ? 0 : 1);
    first = false;
  }
  return width;
}

// "PARTY!!!" repeated as many times as the display is wide enough for, centred.
void buildPartyText() {
  char msg[96] = "PARTY!!!";
  for (;;) {
    char next[96];
    snprintf(next, sizeof(next), "%s PARTY!!!", msg);
    if (strlen(next) >= sizeof(next) - 1 || textWidth(next) > numCols) break;
    strcpy(msg, next);
  }
  uint8_t savedAlign = textAlign;
  textAlign = 1;
  buildText(msg);
  textAlign = savedAlign;
}

static void servicePartyShow() {
  if (partyPhase == PP_OFF) return;
  if (homing == HOMING_FAILED) { partyPhase = PP_OFF; Console.println(F("Party mode off: homing failed.")); return; }
  if (!stepper.done() || runActive || homing != HOMING_OFF || party.active()) return;      // something is still under way

  if (partyPhase == PP_PRINTING) {                  // the text is on the display
    if (party.start(partySong, partyBpm, partyLoop)) {
      partyPhase = PP_PLAYING;
      Console.printf("Party time! \"%s\" at %.0f bpm%s - 'stop' to end it\n", party.songName(partySong), party.tempo(), partyLoop ? ", looping" : "");
      return;
    }
    partyPhase = PP_PLAYING;                        // could not start the song: carry straight on to the clean-up
  }
  if (partyPhase == PP_PLAYING) {                   // the song has finished (or was stopped)
    partyPhase = PP_CLEARING;
    Console.println(F("Party over - wiping the display."));
    wipeAfterHome = false;
    runAfterWipe = false;
    beginWipe(0);
    return;
  }
  if (partyPhase == PP_CLEARING) {                  // wiped: the carriage is at the left, take it back home
    partyPhase = PP_RETURNING;
    Console.printf("Returning the carriage home to %.2f mm\n", homePosMm);
    moveAtRate(mmToPos(homePosMm), wipeSpeedMmS);
    if (stepper.done()) partyPhase = PP_OFF;        // already there
    return;
  }
  if (partyPhase == PP_RETURNING) {
    partyPhase = PP_OFF;
    Console.println(F("Party finished: display cleared, carriage home."));
  }
}

// ---------------------------- End stop --------------------------------------
// The pin's voltage in mV. Reading it as an ADC leaves the pin in analog mode, so give it back to the digital input.
static int endstopMilliVolts() {
  int mv = analogReadMilliVolts(PIN_ENDSTOP);
  if (!endstopAnalog) pinMode(PIN_ENDSTOP, endstopPull);
  return mv;
}

// This sensor's output is a transistor emitter follower, so its high level is only about VCC - 0.7 V (~2.6 V on 3.3 V),
// which is marginal for the digital input. Analog mode judges by voltage with a Schmitt trigger instead.
static bool endstopLevelHigh() {
  if (!endstopAnalog) return digitalRead(PIN_ENDSTOP) == HIGH;
  int mv = analogReadMilliVolts(PIN_ENDSTOP);
  if (mv >= ENDSTOP_ANALOG_HIGH_MV) endstopAnalogHigh = true;
  else if (mv <= ENDSTOP_ANALOG_LOW_MV) endstopAnalogHigh = false;
  return endstopAnalogHigh;
}

static bool endstopReading() { return endstopLevelHigh() == endstopActiveHigh; }

// Follow the sensor's current state without announcing it (start-up, and after the polarity changes).
void syncEndstop() {
  endstopRaw = endstopTriggered = endstopReading();
  endstopChangedMs = millis();
}

// Debounced: a reading has to hold for ENDSTOP_DEBOUNCE_MS before it counts, then the change is announced.
static void serviceEndstop() {
  if (endstopAnalog) {                          // an ADC read takes a while: sample about once a millisecond
    if (micros() - endstopSampleUs < 1000) return;
    endstopSampleUs = micros();
  }
  bool reading = endstopReading();
  if (reading != endstopRaw) { endstopRaw = reading; endstopChangedMs = millis(); }
  if (endstopRaw != endstopTriggered && millis() - endstopChangedMs >= ENDSTOP_DEBOUNCE_MS) {
    endstopTriggered = endstopRaw;
    if (endstopTriggered) Console.printf("ENDSTOP triggered at %.2f mm\n", posToMm(stepper.currentPosition()));
    else                  Console.println(F("Endstop released"));
  }
}

void showEndstop() {
  Console.printf("endstop      %s - pin at %d mV, ", endstopTriggered ? "TRIGGERED" : "clear", endstopMilliVolts());
  if (endstopAnalog) Console.printf("analog mode (high from %d mV, low to %d mV)", ENDSTOP_ANALOG_HIGH_MV, ENDSTOP_ANALOG_LOW_MV);
  else Console.printf("digital reads %d, %s", digitalRead(PIN_ENDSTOP),
                     endstopPull == INPUT_PULLUP ? "pull-up on" : endstopPull == INPUT_PULLDOWN ? "pull-down on" : "no pull");
  Console.printf(", triggered when %s\n", endstopActiveHigh ? "high" : "low");
}

// ---------------------------- Button and startup ----------------------------
// True while something is being printed: from just before the home-and-wipe that leads into a run, until the run has finished.
// (A wipe or a homing on its own is not a print.)
static bool printingNow() {
  return runActive || (runAfterWipe && homing != HOMING_OFF && homing != HOMING_FAILED);
}

static bool carriageIdle() {
  return stepper.done() && !runActive && homing == HOMING_OFF && !party.active() && partyPhase == PP_OFF && !timeMode;
}

// The diagonal stripes pattern (the same as the web page's Patterns card): two columns lit, two dark, shifting a row at a time.
static void buildTestPattern() {
  for (uint8_t c = 0; c < MAX_COLS; c++) pattern[c] = 0;
  for (uint8_t c = 0; c < numCols; c++)
    for (uint8_t r = 0; r < NUM_ROWS; r++)
      if (((c + r) & 3) < 2) pattern[c] |= (uint16_t)(1u << r);
}

// Starts the startup sequence (the button does this; so does the 'startup' command). Anything running is stopped first.
void startStartup() {
  buttonActivated = true;
  if (!carriageIdle() || homing == HOMING_FAILED) stopAll();
  startupActive = true;
  startupPrinting = false;
  startupStage = 0;
  startupHadPrint = false;
  startupDoneMs = millis();
  Console.printf("Startup sequence: %s%s%s%s\n", startupTest ? "test pattern, " : "", startupMessage && startupText[0] ? "message, " : "",
                 startupClock ? "clock" : "", (!startupTest && !(startupMessage && startupText[0]) && !startupClock) ? "nothing is switched on" : "");
}

// Home, wipe and print what is in `pattern`; gives the sequence up if that could not be started.
static void startupPrint() {
  startHoming(true, true);
  startupPrinting = homing != HOMING_OFF;
  if (!startupPrinting) { startupActive = false; Console.println(F("Startup sequence stopped: the print could not be started.")); }
}

// One step at a time, each when the carriage is idle: the test pattern, the message, then the clock, which waits 5 seconds
// after the last print (and for the time to be known) before it starts.
static void serviceStartup() {
  if (!startupActive) return;
  if (homing == HOMING_FAILED) { startupActive = false; startupPrinting = false; Console.println(F("Startup sequence stopped: homing failed.")); return; }
  if (!carriageIdle()) return;
  if (startupPrinting) {                // the print it started has finished
    startupPrinting = false;
    startupHadPrint = true;
    startupDoneMs = millis();
  }
  while (startupActive) {
    if (startupStage == 0) {
      startupStage = 1;
      if (startupTest) { buildTestPattern(); Console.println(F("Startup: printing the test pattern")); startupPrint(); return; }
    } else if (startupStage == 1) {
      startupStage = 2;
      if (startupMessage && startupText[0]) {
        uint8_t savedAlign = textAlign;
        textAlign = 1;                  // the message is always centred
        Console.printf("Startup: printing \"%s\"\n", startupText);
        buildText(startupText);
        textAlign = savedAlign;
        startupPrint();
        return;
      }
    } else if (startupStage == 2) {
      if (!startupClock) { startupStage = 3; continue; }
      if (startupHadPrint && millis() - startupDoneMs < STARTUP_CLOCK_DELAY_MS) return;      // 5 seconds after the last print
      struct tm t;
      if ((clk.showDate() || clk.showTime()) && !clk.now(t)) return;                          // and as soon as the time is known
      startupStage = 3;
      Console.println(F("Startup: starting the clock"));
      startTimeMode();
    } else {
      startupActive = false;
      Console.println(F("Startup sequence finished."));
    }
  }
}

// The button's LED and the button itself. Called every time round loop().
static void serviceButton() {
  static bool pressed = false;           // debounced
  static bool raw = false;
  static unsigned long rawChangedMs = 0, pressedMs = 0;
  unsigned long now = millis();

  bool r = digitalRead(PIN_BUTTON) == LOW;
  if (r != raw) { raw = r; rawChangedMs = now; }
  if (raw != pressed && now - rawChangedMs >= 30) {
    pressed = raw;
    if (pressed) {
      pressedMs = now;
    } else if (!buttonActivated) {       // released before the reset time: a press
      Console.println(F("Button pressed."));
      startStartup();
    }
  }
  buttonHeldMs = pressed ? now - pressedMs : 0;

  if (pressed && buttonHeldMs >= BUTTON_RESET_MS) {
    Console.println(F("Button held for 3 seconds - restarting."));
    stepper.halt();
    solenoids.disarmRun();
    solenoids.allOff();
    saveSettings();                      // keep any change that is still waiting to be written
    digitalWrite(PIN_BUTTON_LED, HIGH);
    delay(200);
    ESP.restart();
  }

  bool on;
  if (buttonHeldMs > 1000) on = (now / 60) & 1;                 // about to restart: flicker quickly
  else if (!buttonActivated) on = (now / 500) & 1;              // waiting to be pressed: flash
  else if (startupActive && buttonLedMode != BTN_LED_PRINTING) on = true;
  else on = buttonLedMode == BTN_LED_ON ? true : buttonLedMode == BTN_LED_OFF ? false : printingNow();
  digitalWrite(PIN_BUTTON_LED, on ? HIGH : LOW);
}

// ---------------------------- Arduino entry points --------------------------
void setup() {
  Serial.begin(115200);
  pinMode(LED_STATUS, OUTPUT);
  pinMode(PIN_BUTTON_LED, OUTPUT);
  digitalWrite(PIN_BUTTON_LED, HIGH);       // lit from the start; loop() flashes it until the button is pressed
  pinMode(PIN_BUTTON, INPUT_PULLUP);        // the button pulls the pin to ground
  pinMode(PIN_ENDSTOP, endstopPull);
  syncEndstop();
  solenoids.begin();            // pins low before anything else, so no coil is left energised

  pattern[0] = 0b111;           // simple default so 'run' does something visible
  pattern[2] = 0b101;
  pattern[4] = 0b010;

  delay(2000);                  // give the USB serial monitor a moment to attach
  Console.println(F("\nFlipTrack carriage tester - type 'help'"));
  bool ok = stepper.begin();
  loadSettings();               // after the driver has its defaults, so the saved values replace them
  stepper.printDriverStatus(Console);
  if (!ok) Console.println(F("WARNING: no reply from the TMC2209 - UART settings will have no effect."));
  WebUi::begin("fliptrack");
  clk.begin();                  // sets the time zone and keeps the clock in step over Wi-Fi
  showStatus();
}

void loop() {
  stepper.step();               // follows the speed ramp; the pulses come from a timer interrupt, so loop() may be slow
  party.update();
  serviceRun();
  serviceEndstop();
  serviceHoming();
  serviceTime();
  servicePartyShow();
  serviceStartup();
  serviceButton();
  readSerial();
  serviceWeb();
  serviceSettings();

  if (endstopWatch && millis() - endstopWatchMs >= 200) {
    endstopWatchMs = millis();
    int mv = endstopMilliVolts();
    if (endstopAnalog) Console.printf("endstop pin: %d mV\n", mv);
    else Console.printf("endstop pin: %d mV, digital %d\n", mv, digitalRead(PIN_ENDSTOP));
  }

  if (partyWasActive && !party.active()) Console.println(F("Party over."));
  partyWasActive = party.active();

  bool moving = !stepper.done();

  // While a song plays the LED blinks once per beat: lit for the first half of each beat, starting on the first note.
  // The phase is accumulated rather than derived from millis() so that songs whose tempo changes stay in step.
  static bool beatWasPlaying = false;
  static float beatPhase = 0;
  static uint32_t beatLastMs = 0;
  bool beatPlaying = party.active();
  uint32_t beatNowMs = millis();
  if (beatPlaying) {
    if (!beatWasPlaying) beatPhase = 0;
    else {
      beatPhase += (beatNowMs - beatLastMs) * party.tempo() / 60000.0f;
      beatPhase -= floorf(beatPhase);
    }
  }
  beatWasPlaying = beatPlaying;
  beatLastMs = beatNowMs;

  if (homing == HOMING_FAILED) digitalWrite(LED_STATUS, (millis() / 100) & 1);   // rapid flash (5 Hz) until cleared
  else if (calibrating()) digitalWrite(LED_STATUS, (millis() / 50) & 1);         // 10 Hz for the whole calibration
  else if (beatPlaying) digitalWrite(LED_STATUS, beatPhase < 0.5f ? HIGH : LOW); // once per beat while a song plays
  else digitalWrite(LED_STATUS, moving ? HIGH : LOW);
  if (wasMoving && !moving) {
    if (stepper.wasStalled()) {
      Console.printf("STALL detected (DIAG high) at %.2f mm\n", posToMm(stepper.currentPosition()));
      runActive = false;
      isHomed = false;          // steps may have been lost
      shownValid = false;       // and the display may be part drawn
      timeUpdating = false;
      if (timeMode) { timeMode = false; Console.println(F("Time mode off.")); }
      partyPhase = PP_OFF;
      startupActive = false;
      startupPrinting = false;
      solenoids.disarmRun();
      solenoids.allOff();
    } else if (!runActive) {
      Console.printf("Move complete at %.2f mm\n", posToMm(stepper.currentPosition()));
    }
  }
  wasMoving = moving;

  if (watchSg && moving && millis() - lastWatchMs >= 100) {
    lastWatchMs = millis();
    Console.printf("SG_RESULT %u  TSTEP %lu  DIAG %d\n", stepper.stallResult(), (unsigned long)stepper.tstep(), stepper.diag());
  }
}
