#include <Arduino.h>
#include <Stepper.h>
#include <math.h>
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "esp_rom_sys.h"

#define DEBUG false  //set to true for debug output, false for no debug output
#define DEBUG_PRINT if(DEBUG)Serial

#define TMC_UART_BAUD 115200      // the TMC2209 auto-detects the baud rate from the first datagram
#define STALL_BLANK_MS 250        // ignore DIAG this long after a move starts (it is unreliable while accelerating)

// Step-rate ceiling in STEP pulses per second. Raise at runtime with setMaxStepsPerSec(),
// but never beyond HARD_MAX_RATE (each pulse costs the timer interrupt a few microseconds).
#define HARD_MAX_RATE 20000.0f
static float gMaxRate = 10000.0f;

// The timer counts microseconds. While no move is under way its alarm is set this far ahead (about 17 minutes), so the
// interrupt is not needlessly fired.
#define TIMER_HZ 1000000
#define IDLE_ALARM_TICKS 1000000000ULL

Stepper* Stepper::_self = nullptr;


Stepper::Stepper(byte pinStep, byte pinDirection, byte pinEnable, byte pinDiag,
                 HardwareSerial& uart, int8_t pinUartRx, int8_t pinUartTx,
                 float senseResistor, uint8_t driverAddress)
    : _pinStep(pinStep), _pinDirection(pinDirection), _pinEnable(pinEnable), _pinDiag(pinDiag),
      _uart(uart), _pinUartRx(pinUartRx), _pinUartTx(pinUartTx),
      _driver(&uart, senseResistor, driverAddress), _driverAddress(driverAddress){
    this->_stepsToGo = 0;
    this->_emergencyStop = false;
}

bool Stepper::begin(){
    DEBUG_PRINT.println("Setting motor pins");
    pinMode(_pinStep, OUTPUT);
    digitalWrite(_pinStep, LOW);
    pinMode(_pinDirection, OUTPUT);
    pinMode(_pinEnable, OUTPUT);
    pinMode(_pinDiag, INPUT);

    disable();
    setForward();

    if (!_timer) {                  // 'defaults' calls begin() again: the timer is created only once
        _self = this;
        _alarmApplied = 0;
        _timer = timerBegin(TIMER_HZ);
        timerAttachInterrupt(_timer, &Stepper::isr);
        parkTimer();
    }

    _uart.begin(TMC_UART_BAUD, SERIAL_8N1, _pinUartRx, _pinUartTx);
    _driver.begin();
    applyDefaults();
    return testConnection() == 0;
}

// Power-on configuration. Everything here can be changed afterwards with the setters below.
void Stepper::applyDefaults(){
    _driver.pdn_disable(true);          // PDN_UART pin is the UART, not power-down
    _driver.mstep_reg_select(true);     // microstepping from the MRES register, not the MS1/MS2 pins
    _driver.I_scale_analog(false);      // run current from the IRUN register, not the VREF pin
    _driver.internal_Rsense(false);     // external sense resistors

    _driver.toff(4);
    _driver.blank_time(24);
    _driver.en_spreadCycle(false);      // stealthChop
    _stealth = true;
    _driver.pwm_autoscale(true);        // needed for stealthChop
    _driver.pwm_autograd(true);
    _driver.intpol(true);
    _driver.TPWMTHRS(0);                // stay in stealthChop at all speeds
    _driver.iholddelay(10);
    _driver.TPOWERDOWN(20);

    _driver.TCOOLTHRS(0xFFFFF);         // StallGuard active at all speeds
    _driver.SGTHRS(0);

    setMicrosteps(16);                  // rescales the stored position if this is a reload
    setCurrent(600, 0.5f);
}

// ---------------------------------------------------------------------------
//  Motion
// ---------------------------------------------------------------------------

void Stepper::setTarget(int32_t targetPosition, byte speed, bool hold){
    // speed is treated as a percentage of max speed. e.g. speed 90 = 90% of max speed
    if(speed > 100){
        speed = 100;
    }
    if(speed == 0){
        speed = 1;
    }
    startMove(targetPosition, maxStepsPerSec() * (float)speed / 100.0f);
}

void Stepper::setMotion(float accelStepsPerSec2, float startStepsPerSec){
    _accel = accelStepsPerSec2 > 0 ? accelStepsPerSec2 : 0;
    _startSpeed = startStepsPerSec < 1 ? 1 : startStepsPerSec;
}

void Stepper::moveTo(int32_t targetPosition, float cruiseStepsPerSec){
    startMove(targetPosition, cruiseStepsPerSec);
}

float Stepper::maxStepsPerSec(){
    return gMaxRate;
}

void Stepper::setMaxStepsPerSec(float stepsPerSec){
    if (stepsPerSec > HARD_MAX_RATE) stepsPerSec = HARD_MAX_RATE;
    if (stepsPerSec < 100.0f) stepsPerSec = 100.0f;
    gMaxRate = stepsPerSec;
}

// Cancels the move in progress. Call with _mux held, so the interrupt cannot make a step half way through.
void Stepper::stopMotion(){
    _stepsToGo = 0;
    _targetPosition = _currentPosition;
    _finishPending = false;
    parkTimer();
}

// Stops the timer firing at the step rate. Call with _mux held (or before any move has started).
void Stepper::parkTimer(){
    if (!_timer) return;
    _isrInterval = 0;
    _alarmApplied = 0;
    timerAlarm(_timer, IDLE_ALARM_TICKS, true, 0);
}

void Stepper::halt(){
    portENTER_CRITICAL(&_mux);
    stopMotion();
    portEXIT_CRITICAL(&_mux);
    finishMove();
}

void Stepper::startMove(int32_t targetPosition, float cruiseStepsPerSec){
    if (_emergencyStop) {
        return;
    }
    if (_targetPosition == targetPosition || targetPosition == _currentPosition) {
        return;
    }

    if (cruiseStepsPerSec > maxStepsPerSec()) cruiseStepsPerSec = maxStepsPerSec();
    if (cruiseStepsPerSec < 1) cruiseStepsPerSec = 1;

    if (!_enabled) {
        enable();
        delayMicroseconds(100);     // let the driver outputs come up before the first step
    }

    portENTER_CRITICAL(&_mux);
    long current = _currentPosition;
    this->_targetPosition = targetPosition;

    if (_targetPosition < current) {
        setReverse();
        _totalSteps = (current - _targetPosition);
    }
    else {
        setForward();
        _totalSteps = (_targetPosition - current);
    }

    _stallFlag = false;
    _moveStartMs = millis();
    _cruiseSpeed = cruiseStepsPerSec;
    _finishPending = false;

    uint32_t interval = computeInterval(_totalSteps);
    _isrInterval = interval;
    _alarmApplied = interval;
    _stepsToGo = _totalSteps;
    timerWrite(_timer, 0);                          // the first pulse comes one interval from now
    timerAlarm(_timer, interval, true, 0);
    portEXIT_CRITICAL(&_mux);
}

// Work out the time to the next step from where we are in the trapezoid.
uint32_t Stepper::computeInterval(int32_t stepsToGo){
    float v = _cruiseSpeed;
    if (_accel > 0) {
        float done = (float)(_totalSteps - stepsToGo);
        float v0sq = _startSpeed * _startSpeed;
        float vAccel = sqrtf(v0sq + 2.0f * _accel * done);                  // speeding up
        float vDecel = sqrtf(v0sq + 2.0f * _accel * (float)stepsToGo);      // must be able to stop
        if (vAccel < v) v = vAccel;
        if (vDecel < v) v = vDecel;
    }
    if (v < 1.0f) v = 1.0f;
    uint32_t iv = (uint32_t)(1000000.0f / v);
    uint32_t minIv = (uint32_t)(1000000.0f / gMaxRate);
    if (iv < minIv) iv = minIv;
    return iv;
}

bool Stepper::done(){
    return _stepsToGo == 0;
}

// Called from loop(). The pulses are made by the timer interrupt; this keeps it supplied with the right interval.
void Stepper::step(){
    if (_emergencyStop)
        return;

    int32_t togo = _stepsToGo;
    if (togo == 0) {
        if (_finishPending) {               // the interrupt made the last step since we last looked
            _finishPending = false;
            finishMove();
        }
        return;
    }

    if (_stallStop && millis() - _moveStartMs > STALL_BLANK_MS && digitalRead(_pinDiag)) {
        _stallFlag = true;
        stalled();
        return;
    }

    _isrInterval = computeInterval(togo);   // the interrupt applies it at its next pulse
}

// The interrupt: one STEP pulse per call, at whatever interval step() last set. Integer maths only, because floating
// point must not be used in an interrupt on the ESP32.
void IRAM_ATTR Stepper::isr(){
    Stepper* s = _self;
    portENTER_CRITICAL_ISR(&s->_mux);

    int32_t togo = s->_stepsToGo;
    if (togo <= 0 || s->_emergencyStop) {
        if (s->_alarmApplied != 0) {                    // nothing to do: stop being woken
            s->_alarmApplied = 0;
            timerAlarm(s->_timer, IDLE_ALARM_TICKS, true, 0);
        }
        portEXIT_CRITICAL_ISR(&s->_mux);
        return;
    }

    // one complete STEP pulse (TMC2209 needs >= ~100 ns each way)
    gpio_ll_set_level(&GPIO, (gpio_num_t)s->_pinStep, 1);
    esp_rom_delay_us(2);
    gpio_ll_set_level(&GPIO, (gpio_num_t)s->_pinStep, 0);

    s->_currentPosition = s->_currentPosition + s->_stepDelta;
    togo--;
    s->_stepsToGo = togo;

    if (togo == 0) {
        s->_finishPending = true;
        s->_alarmApplied = 0;
        timerAlarm(s->_timer, IDLE_ALARM_TICKS, true, 0);
    } else {
        uint32_t interval = s->_isrInterval;
        if (interval != 0 && interval != s->_alarmApplied) {
            s->_alarmApplied = interval;
            timerAlarm(s->_timer, interval, true, 0);
        }
    }
    portEXIT_CRITICAL_ISR(&s->_mux);
}

void Stepper::finishMove(){
    if (!_holdWhenIdle)
        disable();
}

void Stepper::setForward() {
    _currentDirection = _forwardSignal;
    _stepDelta = 1;
    digitalWrite(_pinDirection, _forwardSignal);
}

void Stepper::setReverse() {
    _currentDirection = _reverseSignal;
    _stepDelta = -1;
    digitalWrite(_pinDirection, _reverseSignal);
}

void Stepper::enable(){
    _enabled = true;
    digitalWrite(_pinEnable, LOW);      // TMC2209 ENN is active low
}

void Stepper::disable() {
    _enabled = false;
    digitalWrite(_pinEnable, HIGH);
}

void Stepper::emergencyStop() {
    DEBUG_PRINT.print("Emergency stop!");
    portENTER_CRITICAL(&_mux);
    _emergencyStop = true;
    stopMotion();
    portEXIT_CRITICAL(&_mux);
    disable();
}

void Stepper::stalled(){
    DEBUG_PRINT.print("Stalled!");
    halt();
}

void Stepper::emergencyStopReset(){
    DEBUG_PRINT.print("Emergency stop reset");
    portENTER_CRITICAL(&_mux);
    _emergencyStop = false;
    stopMotion();
    portEXIT_CRITICAL(&_mux);
}

long Stepper::currentPosition(){
    return _currentPosition;
}

void Stepper::resetCurrentPosition(){
    setCurrentPosition(0);
}

void Stepper::setCurrentPosition(long position){
    portENTER_CRITICAL(&_mux);      // not in the middle of a pulse
    _currentPosition = position;
    _targetPosition = position;
    portEXIT_CRITICAL(&_mux);
}

void Stepper::setHoldWhenIdle(bool hold){
    _holdWhenIdle = hold;
    if (done()) {
        if (hold) enable(); else disable();
    }
}

bool Stepper::holdWhenIdle(){
    return _holdWhenIdle;
}

void Stepper::setDirectionInverted(bool inverted){
    _forwardSignal = inverted ? LOW : HIGH;
    _reverseSignal = inverted ? HIGH : LOW;
    if (done()) setForward();
}

bool Stepper::directionInverted(){
    return _forwardSignal == LOW;
}

// ---------------------------------------------------------------------------
//  TMC2209 configuration
// ---------------------------------------------------------------------------

uint8_t Stepper::testConnection(){
    return _driver.test_connection();
}

void Stepper::setCurrent(uint16_t rmsMilliamps, float holdFraction){
    if (holdFraction < 0.0f) holdFraction = 0.0f;
    if (holdFraction > 1.0f) holdFraction = 1.0f;
    _runMa = rmsMilliamps;
    _holdFraction = holdFraction;
    _driver.rms_current(_runMa, _holdFraction);
}

uint16_t Stepper::runCurrent(){
    return _runMa;
}

float Stepper::holdFraction(){
    return _holdFraction;
}

void Stepper::setCurrentFromUart(bool fromUart){
    _driver.I_scale_analog(!fromUart);
}

bool Stepper::setMicrosteps(uint16_t microsteps){
    bool validPowerOfTwo = microsteps >= 1 && microsteps <= 256 && (microsteps & (microsteps - 1)) == 0;
    if (!validPowerOfTwo || !done())
        return false;

    // Keep the same physical position: pulses change size, so rescale the count.
    _currentPosition = lroundf((float)_currentPosition * (float)microsteps / (float)_microsteps);
    _targetPosition = _currentPosition;
    _microsteps = microsteps;
    _driver.microsteps(_microsteps == 1 ? 0 : _microsteps);   // TMCStepper takes 0, not 1, for full steps
    return true;
}

uint16_t Stepper::microsteps(){
    return _microsteps;
}

void Stepper::setStealthChop(bool on){
    _stealth = on;
    _driver.en_spreadCycle(!on);
}

bool Stepper::stealthChop(){
    return _stealth;
}

void Stepper::setInterpolation(bool on){
    _driver.intpol(on);
}

void Stepper::setToff(uint8_t toff){
    _driver.toff(toff);
}

void Stepper::setBlankTime(uint8_t clocks){
    _driver.blank_time(clocks);
}

void Stepper::setTpwmthrs(uint32_t tstep){
    _driver.TPWMTHRS(tstep);
}

void Stepper::setTcoolthrs(uint32_t tstep){
    _driver.TCOOLTHRS(tstep);
}

void Stepper::setStallThreshold(uint8_t sgthrs){
    _driver.SGTHRS(sgthrs);
}

void Stepper::setHoldDelay(uint8_t iholddelay){
    _driver.iholddelay(iholddelay);
}

void Stepper::setPowerDownDelay(uint8_t tpowerdown){
    _driver.TPOWERDOWN(tpowerdown);
}

uint16_t Stepper::stallResult(){
    return _driver.SG_RESULT();
}

uint32_t Stepper::tstep(){
    return _driver.TSTEP();
}

bool Stepper::diag(){
    return digitalRead(_pinDiag);
}

void Stepper::setStallStop(bool on){
    _stallStop = on;
}

bool Stepper::stallStop(){
    return _stallStop;
}

bool Stepper::wasStalled(){
    bool s = _stallFlag;
    _stallFlag = false;
    return s;
}

TMC2209Stepper& Stepper::driver(){
    return _driver;
}

void Stepper::printDriverStatus(Print& out){
    uint8_t conn = _driver.test_connection();
    out.printf("TMC2209 address %u: ", _driverAddress);
    if (conn != 0) {
        out.println(conn == 1 ? "NO REPLY (check UART TX/RX wiring, motor supply, driver address)"
                              : "UART line stuck low (short, or driver unpowered)");
        return;
    }
    out.println("connected");

    uint8_t version = _driver.version();
    out.printf("  chip version   0x%02X %s\n", version, version == 0x21 ? "(TMC2209)" : "(unexpected - expected 0x21)");

    uint8_t gstat = _driver.GSTAT();
    out.printf("  GSTAT          reset=%d drv_err=%d uv_cp=%d  (flags now cleared)\n",
               (gstat & 1) != 0, (gstat & 2) != 0, (gstat & 4) != 0);
    _driver.GSTAT(0b111);
    out.printf("  IFCNT          %u  (UART writes accepted)\n", _driver.IFCNT());

    out.printf("  current        run %u mA RMS, hold %.0f %%  (IRUN %u, IHOLD %u, source %s)\n",
               _driver.rms_current(), _holdFraction * 100.0f, _driver.irun(), _driver.ihold(),
               _driver.I_scale_analog() ? "VREF pin - UART value ignored" : "UART");
    out.printf("  hold delay     IHOLDDELAY %u, TPOWERDOWN %u\n", _driver.iholddelay(), _driver.TPOWERDOWN());
    uint16_t liveMicrosteps = _driver.microsteps();    // the library reports full-step mode as 0
    out.printf("  microsteps     %u in the driver, %u assumed by the firmware (interpolation %s)\n",
               liveMicrosteps == 0 ? 1 : liveMicrosteps, _microsteps, _driver.intpol() ? "on" : "off");
    out.printf("  chopper        %s, TOFF %u, blank %u clocks\n",
               _driver.en_spreadCycle() ? "spreadCycle" : "stealthChop", _driver.toff(), _driver.blank_time());
    out.printf("  thresholds     TPWMTHRS %lu, TCOOLTHRS %lu, SGTHRS %u\n",
               (unsigned long)_driver.TPWMTHRS(), (unsigned long)_driver.TCOOLTHRS(), _driver.SGTHRS());
    out.printf("  live           TSTEP %lu, SG_RESULT %u, DIAG pin %d\n",
               (unsigned long)_driver.TSTEP(), _driver.SG_RESULT(), diag());

    out.printf("  DRV_STATUS     0x%08lX  CS_ACTUAL %u (~%u mA RMS)", (unsigned long)_driver.DRV_STATUS(),
               _driver.cs_actual(), _driver.cs2rms(_driver.cs_actual()));
    out.printf("%s%s", _driver.stst() ? "  standstill" : "", _driver.stealth() ? "  stealth-mode" : "");
    out.println();

    bool anyFault = false;
    auto flag = [&](const char* name, bool set) {
        if (set) { out.printf("  FAULT/WARN     %s\n", name); anyFault = true; }
    };
    flag("overtemperature warning (otpw)", _driver.otpw());
    flag("OVERTEMPERATURE SHUTDOWN (ot)", _driver.ot());
    flag("short to GND phase A (s2ga)", _driver.s2ga());
    flag("short to GND phase B (s2gb)", _driver.s2gb());
    flag("short to supply phase A (s2vsa)", _driver.s2vsa());
    flag("short to supply phase B (s2vsb)", _driver.s2vsb());
    flag("open load phase A (ola) - motor wiring?", _driver.ola());
    flag("open load phase B (olb) - motor wiring?", _driver.olb());
    if (!anyFault) out.println("  faults         none");
}
