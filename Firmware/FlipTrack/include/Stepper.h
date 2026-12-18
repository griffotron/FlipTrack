// Stepper.h

#ifndef _STEPPER_h
#define _STEPPER_h

#include <Arduino.h>
#include <TMCStepper.h>

// Drives a NEMA 17 through a TMC2209: STEP/DIR/EN for motion, UART for configuration.
//
// Position units are STEP PULSES: each call to step() that fires emits one complete
// high/low pulse on the STEP pin. With microstepping, one pulse = 1/microsteps() of a
// full step, so changing the microstep setting rescales the stored position to match.
//
// Motion is a trapezoid: accelerate from startSpeed, cruise, decelerate to a stop,
// all measured in pulses (speeds in pulses/s, acceleration in pulses/s^2).
//
// The STEP pulses themselves come from a hardware timer interrupt, so nothing the main loop does (Wi-Fi, JSON, flash
// access, serial output...) can delay one. The interrupt only counts steps and emits pulses at the interval it was last
// given, using integer maths. step(), called from loop(), does the floating-point work: it follows the trapezoid and
// hands the interrupt the interval for the current speed. A late call to step() therefore only makes the speed change
// late (by a negligible amount), never a pulse.
class Stepper{
    public:
        Stepper(byte pinStep, byte pinDirection, byte pinEnable, byte pinDiag,
                HardwareSerial& uart, int8_t pinUartRx, int8_t pinUartTx,
                float senseResistor, uint8_t driverAddress);

        // Starts the UART, loads sensible driver defaults and leaves the motor disabled.
        // Returns true if the TMC2209 answered over UART.
        bool begin();

        // ---- Motion ----------------------------------------------------------
        void setTarget(int32_t targetPosition, byte speed, bool hold);  // speed = % of max

        // Acceleration ramp. accel <= 0 disables the ramp (constant speed, instant start).
        void setMotion(float accelStepsPerSec2, float startStepsPerSec);
        // Move to targetPosition, cruising at cruiseStepsPerSec (clamped to maxStepsPerSec()).
        void moveTo(int32_t targetPosition, float cruiseStepsPerSec);
        static float maxStepsPerSec();
        static void  setMaxStepsPerSec(float stepsPerSec);   // step-rate ceiling, hard-limited

        void halt();   // stop immediately, cancel the current move
        bool done();
        void step();   // call from loop(): follows the speed ramp, checks for a stall, switches the motor off after a move
        void disable();
        void enable();
        void stalled();
        void emergencyStop();
        void emergencyStopReset();
        long currentPosition();
        const volatile long* positionPointer() const { return &_currentPosition; }   // for the solenoid interrupt to watch
        void resetCurrentPosition();
        void setCurrentPosition(long position);     // call the carriage's current spot this position

        void setHoldWhenIdle(bool hold);        // keep the coils energised (at IHOLD) between moves
        bool holdWhenIdle();
        void setDirectionInverted(bool inverted);
        bool directionInverted();

        // ---- TMC2209 configuration (UART) ------------------------------------
        uint8_t  testConnection();              // 0 = OK, 1 = no reply (line high), 2 = line stuck low
        void     setCurrent(uint16_t rmsMilliamps, float holdFraction);   // holdFraction 0..1 of run current
        uint16_t runCurrent();                  // mA RMS
        float    holdFraction();
        void     setCurrentFromUart(bool fromUart);   // false = current set by the VREF pin / pot instead
        bool     setMicrosteps(uint16_t microsteps);  // 1..256, idle only; false if refused
        uint16_t microsteps();
        void     setStealthChop(bool on);       // false = spreadCycle
        bool     stealthChop();
        void     setInterpolation(bool on);     // interpolate to 256 microsteps
        void     setToff(uint8_t toff);         // 0 disables the driver outputs, 1-15 chopper off time
        void     setBlankTime(uint8_t clocks);  // 16, 24, 32 or 36
        void     setTpwmthrs(uint32_t tstep);   // stealthChop -> spreadCycle above this speed (0 = never)
        void     setTcoolthrs(uint32_t tstep);  // StallGuard/CoolStep active below this TSTEP
        void     setStallThreshold(uint8_t sgthrs);   // 0-255, DIAG fires when SG_RESULT <= 2*sgthrs
        void     setHoldDelay(uint8_t iholddelay);    // 0-15, ramp from run to hold current
        void     setPowerDownDelay(uint8_t tpowerdown); // 0-255 (x 18.4 ms) before dropping to hold current

        uint16_t stallResult();                 // SG_RESULT (UART read)
        uint32_t tstep();                       // TSTEP (UART read)
        bool     diag();                        // DIAG pin level
        void     setStallStop(bool on);         // stop the move when DIAG goes high
        bool     stallStop();
        bool     wasStalled();                  // true once after a stall stop

        void printDriverStatus(Print& out);     // dumps the registers (and clears GSTAT)
        TMC2209Stepper& driver();               // raw access for experiments

    private:
        void setReverse();
        void setForward();
        void startMove(int32_t targetPosition, float cruiseStepsPerSec);
        uint32_t computeInterval(int32_t stepsToGo);   // microseconds between pulses at this point of the trapezoid
        void parkTimer();                       // stop the timer firing at the step rate (call with _mux held)
        void stopMotion();                      // zero the move in progress (call with _mux held)
        void finishMove();
        void applyDefaults();
        static void isr();                      // the timer interrupt: emits one STEP pulse per call

        static Stepper* _self;                  // the instance the interrupt works on
        hw_timer_t* _timer = nullptr;
        portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;     // guards changes that the interrupt must see whole

        byte _pinStep;
        byte _pinDirection;
        byte _pinEnable;
        byte _pinDiag;
        HardwareSerial& _uart;
        int8_t _pinUartRx;
        int8_t _pinUartTx;
        TMC2209Stepper _driver;
        uint8_t _driverAddress;

        bool _enabled = false;
        bool _holdWhenIdle = false;
        // Shared with the interrupt:
        volatile int32_t _stepsToGo = 0;
        volatile long _currentPosition = 0;
        volatile int8_t _stepDelta = 1;         // +1 forward, -1 reverse: what each pulse adds to the position
        volatile uint32_t _isrInterval = 0;     // microseconds between pulses, as last set by step()
        volatile bool _finishPending = false;   // the interrupt has just made the last step of a move
        volatile bool _emergencyStop = false;
        uint32_t _alarmApplied = 0;             // the interval the timer alarm is currently set to
        // Main loop only:
        int32_t _targetPosition = 0;
        int32_t _totalSteps = 0;
        byte _currentDirection = LOW;
        int _forwardSignal = HIGH;
        int _reverseSignal = LOW;
        bool _stallStop = false;
        bool _stallFlag = false;
        unsigned long _moveStartMs = 0;

        float _accel = 0;          // pulses/s^2 (0 = no ramp)
        float _startSpeed = 200;   // pulses/s
        float _cruiseSpeed = 1000; // pulses/s

        // Cached driver settings (so reading them back doesn't cost a UART round trip)
        uint16_t _microsteps = 16;
        uint16_t _runMa = 600;
        float _holdFraction = 0.5f;
        bool _stealth = true;
};

#endif
