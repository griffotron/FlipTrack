// Party.h

#ifndef _PARTY_h
#define _PARTY_h

#include <Arduino.h>
#include <Solenoids.h>

// "Party mode": taps out the tune of a public-domain song on the solenoids.
//
// The nine solenoids stand in for nine notes of a C major scale, lowest note on solenoid 1
// (G3 A3 B3 C4 D4 E4 F4 G4 A4). Each note fires its own solenoid for a short tap, so you hear
// both the rhythm and the rise and fall of the tune. Rests just leave a gap.
//
// Playback is non-blocking: call update() from loop().
class Party{
    public:
        Party(Solenoids& solenoids);

        uint8_t     songCount();
        const char* songName(uint8_t song);
        float       songTempo(uint8_t song);               // default quarter notes per minute
        int         findSong(const char* numberOrName);    // 1-based number or name prefix; -1 if unknown

        // bpm <= 0 uses the song's own tempo.
        bool start(uint8_t song, float bpm, bool loop);
        void stop();
        bool active();
        void update();

        float tempo();                                     // bpm of the song now playing
        uint8_t song() const { return _song; }             // 0-based index of the song playing (or last played)
        bool    looping() const { return _loop; }
        void  setTapMs(float ms);                          // how long each tap holds the solenoid on
        float tapMs();

    private:
        Solenoids& _solenoids;
        bool _active = false;
        bool _loop = false;
        uint8_t _song = 0;
        uint16_t _index = 0;
        float _bpm = 100;
        float _startBpm = 100;
        unsigned long _nextAtUs = 0;
        unsigned long _tapUs = 20000;
};

#endif
