#include <Arduino.h>
#include <Solenoids.h>
#include <Console.h>
#include <math.h>
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"

static const ledc_mode_t    PWM_MODE    = LEDC_LOW_SPEED_MODE;   // the S3 only has low-speed channels
static const ledc_timer_t   PWM_TIMER   = LEDC_TIMER_3;          // high numbers, clear of Arduino's auto-allocation
static const ledc_channel_t PWM_CHANNEL = LEDC_CHANNEL_7;
static const uint32_t       PWM_SIGNAL  = LEDC_LS_SIG_OUT0_IDX + PWM_CHANNEL;
static const uint8_t        PWM_BITS    = 10;                    // duty resolution (0-1023)
static_assert(PWM_BITS == 10, "PWM_BITS must match LEDC_TIMER_10_BIT");

// The timer counts microseconds. While ticking it fires every TICK_US; parked, its alarm is set about 17 minutes ahead.
static const uint32_t TIMER_HZ         = 1000000;
static const uint32_t TICK_US          = 100;
static const uint64_t IDLE_ALARM_TICKS = 1000000000ULL;

Solenoids* Solenoids::_self = nullptr;


Solenoids::Solenoids(const uint8_t* pins, uint8_t count){
    _pins = pins;
    _count = count > MAX_SOLENOIDS ? MAX_SOLENOIDS : count;
    for (uint8_t r = 0; r < MAX_SOLENOIDS; r++) {
        _on[r] = false;
        _offAt[r] = 0;
    }
}

bool Solenoids::isFull(){
    return _full;
}

uint32_t Solenoids::dutyValue(){
    return (uint32_t)lroundf(_dutyPct / 100.0f * (float)(1 << PWM_BITS));
}

void Solenoids::pinLow(uint8_t pin){            // plain GPIO, low (set level BEFORE un-routing the PWM)
    gpio_ll_set_level(&GPIO, (gpio_num_t)pin, 0);
    esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
}

void Solenoids::pinHigh(uint8_t pin){           // plain GPIO, high
    gpio_ll_set_level(&GPIO, (gpio_num_t)pin, 1);
    esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
}

void Solenoids::pinToPwm(uint8_t pin){          // connect the pin to the shared PWM signal
    esp_rom_gpio_connect_out_signal(pin, PWM_SIGNAL, false, false);
}

void Solenoids::applyDuty(){
    ledc_set_duty(PWM_MODE, PWM_CHANNEL, dutyValue());
    ledc_update_duty(PWM_MODE, PWM_CHANNEL);
}

void Solenoids::begin(){
    ledc_timer_config_t timer = {};
    timer.speed_mode = PWM_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = PWM_TIMER;
    timer.freq_hz = _freqHz;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&timer);

    // The channel has to be created on some pin; use the first solenoid pin, then un-route it below.
    ledc_channel_config_t ch = {};
    ch.gpio_num = _pins[0];
    ch.speed_mode = PWM_MODE;
    ch.channel = PWM_CHANNEL;
    ch.intr_type = LEDC_INTR_DISABLE;
    ch.timer_sel = PWM_TIMER;
    ch.duty = dutyValue();
    ch.hpoint = 0;
    ledc_channel_config(&ch);

    for (uint8_t r = 0; r < _count; r++) {
        esp_rom_gpio_pad_select_gpio(_pins[r]);
        gpio_set_direction((gpio_num_t)_pins[r], GPIO_MODE_OUTPUT);
        pinLow(_pins[r]);
        _on[r] = false;
    }

    if (!_timer) {
        _self = this;
        _timer = timerBegin(TIMER_HZ);
        timerAttachInterrupt(_timer, &Solenoids::isr);
        timerAlarm(_timer, IDLE_ALARM_TICKS, true, 0);      // parked until something is fired
    }
}

void Solenoids::fireLocked(uint8_t row, uint32_t durationUs, uint32_t now){
    if (isFull()) pinHigh(_pins[row]); else pinToPwm(_pins[row]);
    _on[row] = true;
    _offAt[row] = now + durationUs;
}

void Solenoids::offLocked(uint8_t row){
    pinLow(_pins[row]);
    _on[row] = false;
}

void Solenoids::wakeLocked(){
    if (_ticking || !_timer) return;
    _ticking = true;
    timerWrite(_timer, 0);
    timerAlarm(_timer, TICK_US, true, 0);
}

void Solenoids::fire(uint8_t row, unsigned long durationUs){
    if (row >= _count) return;
    portENTER_CRITICAL(&_mux);
    fireLocked(row, (uint32_t)durationUs, (uint32_t)micros());
    wakeLocked();
    portEXIT_CRITICAL(&_mux);
}

void Solenoids::off(uint8_t row){
    if (row >= _count) return;
    portENTER_CRITICAL(&_mux);
    offLocked(row);
    portEXIT_CRITICAL(&_mux);
}

void Solenoids::allOff(){
    portENTER_CRITICAL(&_mux);
    for (uint8_t r = 0; r < _count; r++) offLocked(r);
    portEXIT_CRITICAL(&_mux);
}

void Solenoids::armRun(const RunColumn* columns, uint8_t count, const volatile long* position){
    if (count > MAX_RUN_COLUMNS) count = MAX_RUN_COLUMNS;
    portENTER_CRITICAL(&_mux);
    for (uint8_t i = 0; i < count; i++) _run[i] = columns[i];
    _runPos = position;
    _runNext = 0;
    _runCount = count;
    if (count) wakeLocked();
    portEXIT_CRITICAL(&_mux);
}

void Solenoids::disarmRun(){
    portENTER_CRITICAL(&_mux);
    _runCount = 0;
    _runNext = 0;
    portEXIT_CRITICAL(&_mux);
}

uint8_t Solenoids::runRemaining(){
    uint8_t count = _runCount, next = _runNext;
    return count > next ? count - next : 0;
}

// The timer interrupt, every TICK_US while anything is going on: fires the columns the carriage has reached, and switches
// off the solenoids whose time is up. Integer maths only, because floating point must not be used in an interrupt.
void IRAM_ATTR Solenoids::isr(){
    Solenoids* s = _self;
    portENTER_CRITICAL_ISR(&s->_mux);
    uint32_t now = (uint32_t)micros();

    if (s->_runNext < s->_runCount) {
        long pos = *s->_runPos;
        while (s->_runNext < s->_runCount && pos >= s->_run[s->_runNext].trigger) {
            const RunColumn& col = s->_run[s->_runNext];
            s->_runNext = s->_runNext + 1;
            for (uint8_t r = 0; r < s->_count; r++)
                if (col.mask & (1u << r)) s->fireLocked(r, col.pulseUs, now);
        }
    }

    bool active = s->_runNext < s->_runCount;
    for (uint8_t r = 0; r < s->_count; r++) {
        if (!s->_on[r]) continue;
        if ((int32_t)(now - s->_offAt[r]) >= 0) s->offLocked(r);
        else active = true;
    }

    if (!active) {                                  // nothing left to time: stop being woken
        s->_ticking = false;
        timerAlarm(s->_timer, IDLE_ALARM_TICKS, true, 0);
    }
    portEXIT_CRITICAL_ISR(&s->_mux);
}

bool Solenoids::isOn(uint8_t row){
    return row < _count && _on[row];
}

void Solenoids::setDutyPercent(float percent){
    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    portENTER_CRITICAL(&_mux);
    _dutyPct = percent;
    _full = _dutyPct >= 99.5f;
    applyDuty();
    // A solenoid that is already on needs re-routing if the mode changed between steady-on and PWM.
    for (uint8_t r = 0; r < _count; r++)
        if (_on[r]) { if (isFull()) pinHigh(_pins[r]); else pinToPwm(_pins[r]); }
    portEXIT_CRITICAL(&_mux);
}

float Solenoids::dutyPercent(){
    return _dutyPct;
}

bool Solenoids::setFrequency(uint32_t hz){
    esp_err_t err = ledc_set_freq(PWM_MODE, PWM_TIMER, hz);
    if (err != ESP_OK) {
        Console.printf("PWM frequency %lu Hz was rejected (error %d)\n", (unsigned long)hz, (int)err);
        return false;
    }
    _freqHz = hz;
    return true;
}

uint32_t Solenoids::frequency(){
    return _freqHz;
}

uint8_t Solenoids::count(){
    return _count;
}
