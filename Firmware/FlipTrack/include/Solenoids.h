// Solenoids.h

#ifndef _SOLENOIDS_h
#define _SOLENOIDS_h

#include <Arduino.h>

// A bank of solenoid drivers (logic-level MOSFET on each GPIO) sharing ONE PWM signal.
//
// The ESP32-S3 has only 8 PWM channels, so all solenoid pins share a single one. A pin is
// connected to that PWM signal (through the GPIO matrix) only while its solenoid is
// firing; the rest of the time it is a plain GPIO output held low. At duty 100 no PWM is
// used at all - the pin is simply held high.
//
// Timing is done by a hardware timer interrupt, so it is exact whatever the main loop is busy with: it switches each
// solenoid off when its time is up, and during a run it fires each column as the carriage reaches it. The interrupt only
// ticks (every 100 us) while a solenoid is on or a run is armed; otherwise it is parked.
class Solenoids{
    public:
        static const uint8_t MAX_SOLENOIDS = 16;
        static const uint8_t MAX_RUN_COLUMNS = 64;

        // One column of a run: fire the rows in `mask` (bit 0 = row 1) for pulseUs once the position reaches `trigger`.
        struct RunColumn {
            int32_t  trigger;
            uint32_t pulseUs;
            uint16_t mask;
        };

        Solenoids(const uint8_t* pins, uint8_t count);

        void begin();

        // Switch row (0-based) on for durationUs; the timer interrupt switches it off again.
        void fire(uint8_t row, unsigned long durationUs);
        void off(uint8_t row);
        void allOff();
        bool isOn(uint8_t row);

        // Fire the columns in order as the value at `position` reaches each trigger (it only increases during a run).
        // The columns are copied, so the array need not outlive the call. Replaces any run already armed.
        void    armRun(const RunColumn* columns, uint8_t count, const volatile long* position);
        void    disarmRun();                // forget the rest of the run (solenoids already on stay on until their time is up)
        uint8_t runRemaining();             // columns armed but not yet fired

        // Duty applied while a solenoid is on, 0-100 (100 = steady on, no PWM).
        void  setDutyPercent(float percent);
        float dutyPercent();
        // PWM frequency; returns false if the hardware rejects it.
        bool     setFrequency(uint32_t hz);
        uint32_t frequency();

        uint8_t count();

    private:
        bool     isFull();
        uint32_t dutyValue();
        void     applyDuty();
        void     pinLow(uint8_t pin);
        void     pinHigh(uint8_t pin);
        void     pinToPwm(uint8_t pin);
        // The next three are for use with _mux held (or from the interrupt, which holds it).
        void     fireLocked(uint8_t row, uint32_t durationUs, uint32_t now);
        void     offLocked(uint8_t row);
        void     wakeLocked();              // start the timer ticking if it is parked
        static void isr();                  // the timer interrupt

        static Solenoids* _self;
        hw_timer_t* _timer = nullptr;
        portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;

        const uint8_t* _pins;
        uint8_t _count;
        float _dutyPct = 50.0f;
        volatile bool _full = false;        // duty is 100: hold the pin high instead of using the PWM (kept as a flag so the
                                            // interrupt need not use floating point)
        uint32_t _freqHz = 20000;           // above hearing
        volatile bool _on[MAX_SOLENOIDS];
        uint32_t _offAt[MAX_SOLENOIDS];
        volatile bool _ticking = false;     // the timer is running at the tick rate rather than parked

        RunColumn _run[MAX_RUN_COLUMNS];
        volatile uint8_t _runCount = 0;
        volatile uint8_t _runNext = 0;
        const volatile long* _runPos = nullptr;
};

#endif
