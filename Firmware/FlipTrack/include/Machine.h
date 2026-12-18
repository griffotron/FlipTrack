// Machine.h
//
// What main.cpp shares with the other source files: the pins, the machine's tunable values and state, and the functions that
// drive the carriage. Everything declared here is defined in main.cpp.
//
// This is an interim arrangement. The commands, the saved settings and the web status all need to read and change nearly
// everything, so for now they see the same variables main.cpp does. As the carriage, the end stop and the modes (time, party,
// startup) become classes of their own, what is listed here shrinks into their interfaces.

#ifndef _MACHINE_h
#define _MACHINE_h

#include <Arduino.h>
#include <Stepper.h>
#include <Solenoids.h>
#include <Party.h>
#include <Console.h>
#include <Clock.h>
#include <PixelFont.h>

// ---------------------------- Pins ------------------------------------------
#define LED_STATUS 4
#define PIN_UART_TX 17      // ESP32 -> TMC2209 PDN_UART (via the series resistor)
#define PIN_UART_RX 18      // TMC2209 PDN_UART -> ESP32
#define PIN_STEP 39
#define PIN_DIR 40
#define PIN_ENABLE 41
#define PIN_DIAG 42
#define PIN_ENDSTOP 6       // optical end stop (3D-printer style), signal line; this is the OPTICAL2 net, J15 pin 3
#define PIN_BUTTON_LED 1    // the LED inside the push button (high = lit)
#define PIN_BUTTON 2        // the push button: pulls the pin to ground when pressed

// ---------------------------- Constants -------------------------------------
static const uint8_t NUM_ROWS = 9;                       // one solenoid per row, solenoid 1 first
static const uint8_t MAX_COLS = 64;                      // columns the pattern can hold
static const unsigned long FIRE_LIMIT_US = 1000000UL;    // hard limit on one 'fire' test pulse (1 s), whatever 'maxpulse' is set to
static const float SOLENOID_SUPPLY_V = 12.0f;            // only used to show the equivalent voltage
static const long SPIN_DISTANCE = 1000000000L;           // 'spin' is just a very long move

// ---------------------------- Types -----------------------------------------
// Homing: jog right until the end stop triggers, backing off to the left first if it is already triggered.
enum HomingState : uint8_t { HOMING_OFF, HOMING_BACKOFF, HOMING_SEEK, HOMING_RELEASE, HOMING_WIPE,
                             CAL_SEEK_STRIP, CAL_BACKOFF, CAL_PAUSE, CAL_SEEK_STOP,    // 'calibrate' (steps/mm from a strip of known length)
                             HOMING_FAILED };

// Party mode with the display: print PARTY!!! as many times as fit (home, wipe, run), play the song, then wipe the display
// and take the carriage back home.
enum PartyPhase : uint8_t { PP_OFF, PP_PRINTING, PP_PLAYING, PP_CLEARING, PP_RETURNING };

enum ButtonLedMode : uint8_t { BTN_LED_ON, BTN_LED_OFF, BTN_LED_PRINTING };      // what the LED does once the startup sequence is over

// ---------------------------- Hardware --------------------------------------
extern Stepper   stepper;
extern Solenoids solenoids;
extern Party     party;

// ---------------------------- Tunable values --------------------------------
extern unsigned long maxPulseUs;      // coil safety cap on one pulse; 'maxpulse <ms>' changes it
extern float   stepsPerMm;            // FULL steps per mm of carriage travel
extern float   pitchMm;               // width of one block / column
extern float   speedMmS;              // carriage cruise speed while running
extern float   accelMmS2;             // acceleration / deceleration (0 = no ramp)
extern float   startSpeedMmS;         // speed the ramp starts from
extern float   pulseScalePct;         // 100 = solenoid on for exactly one block-width of travel
extern float   originMm;              // carriage position that lines up with the start of column 1
extern float   leftOffsetMm;          // dead zone at the left
extern float   rightOffsetMm;         // dead zone at the right
extern uint8_t numCols;               // columns covered by a run
extern float   fullStepsPerRev;

extern float   homeSpeedMmS;
extern float   homePosMm;
extern float   calStripMm;            // length of the calibration strip
extern float   wipeSpeedMmS;
extern float   wiperOffsetMm;
extern uint8_t wipeMarginCols;

// ---------------------------- Carriage state --------------------------------
extern uint16_t     pattern[MAX_COLS];    // bit r set => flip row r+1 in this column
extern bool         runActive;
extern HomingState  homing;
extern bool         isHomed;
extern bool         shownValid;           // the record of what is on the display can be trusted
extern bool         inUserCommand;        // set while a console / web command is being run
extern bool         watchSg;              // 'watch on': print the stall-detection values while moving

// ---------------------------- End stop --------------------------------------
extern bool    endstopActiveHigh;
extern uint8_t endstopPull;
extern bool    endstopTriggered;
extern bool    endstopAnalog;
extern bool    endstopWatch;

// ---------------------------- Text and clock --------------------------------
extern uint8_t textRow;               // pattern row the top of the text sits on
extern uint8_t textAlign;             // 0 = left, 1 = centre, 2 = right
extern bool    textInvert;
extern uint8_t clockAlign;            // same values as textAlign, for the clock
extern bool    timeMode;
extern bool    timeUpdating;
extern uint8_t timeFromCol;
extern char    timeSig[96];
extern Clock   clk;

// ---------------------------- Party show ------------------------------------
extern PartyPhase partyPhase;
extern uint8_t    partySong;
extern float      partyBpm;
extern bool       partyLoop;

// ---------------------------- Button and startup ----------------------------
extern uint8_t buttonLedMode;
extern bool    buttonActivated;
extern bool    startupTest;
extern bool    startupMessage;
extern bool    startupClock;
extern char    startupText[32];
extern bool    startupActive;

// ---------------------------- Unit helpers and motion -----------------------
float         ms();
float         pulsesPerMm();
long          mmToPos(float mm);
float         posToMm(long pos);
long          fsToPos(float fs);
float         maxSpeedMmS();
float         effectiveSpeedMmS();
float         rampDistanceMm();
void          moveAtRate(long pos, float cruiseMmS);
void          moveAt(long pos);
float         pulseUsWanted(float speed);
bool          pulseClipped(float speed);
unsigned long pulseUsFor(float speed);
float         travelMm();
float         readyPosMm();

// ---------------------------- Carriage control ------------------------------
bool busy();                                          // true (and says so) if a command cannot start something now
void startRun(uint8_t firstCol = 0);
void stopAll();
void startWipe();
void startHoming(bool thenWipe, bool thenRun = false, uint8_t wipeFromCol = 0);
void startCalibration(float stripMm);
void showPattern();
void buildText(const char* msg);
void buildPartyText();
void showTime();
void startTimeMode();
void showEndstop();
void syncEndstop();
void startStartup();

#endif
