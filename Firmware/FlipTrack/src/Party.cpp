#include <Arduino.h>
#include <Party.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define MAX_TAP_US 100000UL     // a party tap never holds a coil longer than 100 ms

namespace {

// Pitch = solenoid index (0-based) on a C major scale.
const int8_t G3 = 0, A3 = 1, B3 = 2, C4 = 3, D4 = 4, E4 = 5, F4 = 6, G4 = 7, A4 = 8;
const int8_t REST = -1;
const int8_t TEMPO = -2;        // not a note: sets the tempo from here on, units = bpm / 2, takes no time

// Durations are in units of `division` per eighth note. With the usual division of 1 a unit is an
// eighth: 1 = eighth, 2 = quarter, 3 = dotted quarter, 4 = half, 8 = whole. With division 2 a unit
// is a sixteenth, for tunes with fast gallops. A note with 0 units sounds together with the note after it.
struct Note { int8_t pitch; uint8_t units; };

struct Song {
    const char* name;
    const Note* notes;
    uint16_t length;
    float bpm;                  // quarter notes per minute
    uint8_t division;           // note units per eighth note
};

// Beethoven, "Ode to Joy" (Symphony No. 9, 1824) - the main theme.
const Note ODE_TO_JOY[] = {
    {E4,2},{E4,2},{F4,2},{G4,2},  {G4,2},{F4,2},{E4,2},{D4,2},  {C4,2},{C4,2},{D4,2},{E4,2},  {E4,3},{D4,1},{D4,4},
    {E4,2},{E4,2},{F4,2},{G4,2},  {G4,2},{F4,2},{E4,2},{D4,2},  {C4,2},{C4,2},{D4,2},{E4,2},  {D4,3},{C4,1},{C4,4},
    {D4,2},{D4,2},{E4,2},{C4,2},  {D4,2},{E4,1},{F4,1},{E4,2},{C4,2},  {D4,2},{E4,1},{F4,1},{E4,2},{D4,2},  {C4,2},{D4,2},{G3,4},
    {E4,2},{E4,2},{F4,2},{G4,2},  {G4,2},{F4,2},{E4,2},{D4,2},  {C4,2},{C4,2},{D4,2},{E4,2},  {D4,3},{C4,1},{C4,4},
};

// "Twinkle, Twinkle, Little Star" - traditional French melody, 18th century.
const Note TWINKLE[] = {
    {C4,2},{C4,2},{G4,2},{G4,2},  {A4,2},{A4,2},{G4,4},
    {F4,2},{F4,2},{E4,2},{E4,2},  {D4,2},{D4,2},{C4,4},
    {G4,2},{G4,2},{F4,2},{F4,2},  {E4,2},{E4,2},{D4,4},
    {G4,2},{G4,2},{F4,2},{F4,2},  {E4,2},{E4,2},{D4,4},
    {C4,2},{C4,2},{G4,2},{G4,2},  {A4,2},{A4,2},{G4,4},
    {F4,2},{F4,2},{E4,2},{E4,2},  {D4,2},{D4,2},{C4,4},
};

// "Jingle Bells" - James Lord Pierpont, 1857 - the chorus.
const Note JINGLE_BELLS[] = {
    {E4,2},{E4,2},{E4,4},  {E4,2},{E4,2},{E4,4},
    {E4,2},{G4,2},{C4,3},{D4,1},  {E4,8},
    {F4,2},{F4,2},{F4,3},{F4,1},  {F4,2},{E4,2},{E4,2},{E4,1},{E4,1},
    {E4,2},{D4,2},{D4,2},{E4,2},  {D4,4},{G4,4},
};

// Offenbach, "Can-Can" (Galop infernal, Orpheus in the Underworld, 1858): the 0:33-1:13 stretch of a MIDI file, from
// the orchestra's entry to the end of the fourth galop statement. Sixteenth-note units. The two parts (the opening call
// and answer, then the galop) are each spread over the nine solenoids; where a part has more than nine pitches, the
// neighbours the tune moves between least often share a solenoid (A4/B4/C5 and E5/F5 in the call, A5/A#5 in the galop).
const Note CAN_CAN[] = {
    // opening call and answer
    {3,4},{2,4},{1,4},{0,4},{8,2},{6,2},{7,2},{8,2},{7,2},{6,2},{5,4},{3,4},{2,4},{1,4},
    {0,4},{3,2},{3,2},{4,2},{5,2},{6,2},{5,2},{5,4},{3,4},{2,4},{1,4},{0,4},{8,2},{6,2},
    {7,2},{8,2},{7,2},{6,2},{5,4},{7,4},{5,4},{4,4},{3,4},{3,2},{3,2},{4,2},{5,2},{5,2},
    {3,2},{5,2},{3,2},{5,2},{3,2},{5,2},{3,2},{5,2},{3,2},{5,2},{3,2},{5,16},
    // the galop
    {0,4},{0,4},{1,2},{3,2},{2,2},{1,2},{4,4},{4,4},{4,2},{5,2},{2,2},{3,2},{1,4},{1,4},
    {1,2},{3,2},{2,2},{1,2},{0,2},{8,2},{7,2},{6,2},{6,2},{5,2},{4,2},{3,2},{0,4},{0,4},
    {1,2},{3,2},{2,2},{1,2},{4,4},{4,4},{4,2},{5,2},{2,2},{3,2},{1,4},{1,4},{1,2},{3,2},
    {2,2},{1,2},{0,2},{8,2},{7,2},{6,2},{6,2},{5,2},{4,2},{3,2},{0,4},{0,4},{1,2},{3,2},
    {2,2},{1,2},{4,4},{4,4},{4,2},{5,2},{2,2},{3,2},{1,4},{1,4},{1,2},{3,2},{2,2},{1,2},
    {0,2},{8,2},{7,2},{6,2},{6,2},{5,2},{4,2},{3,2},{0,4},{0,4},{1,2},{3,2},{2,2},{1,2},
    {4,4},{4,4},{4,2},{5,2},{2,2},{3,2},{1,4},{1,4},{1,2},{3,2},{2,2},{1,2},{0,2},{4,2},
    {1,2},{2,2},{0,8},
};

// Rossini, "William Tell" Overture finale (1829): the whole finale, taken from a MIDI file. Sixteenth-note units.
// The tune spans C4-D6, wider than nine solenoids, so each section is shifted by whole scale steps to fit
// (solenoid number = F-major scale step, low C = solenoid 1, so every phrase keeps its shape). The closing
// run uses a compressed table so the final arpeggio still climbs from solenoid 1 to solenoid 9.
const Note WILLIAM_TELL[] = {
    // from sixteenth 0
    {5,6},{5,1},{5,1},{5,6},{5,1},{5,1},{5,2},{3,2},{1,2},{3,2},{5,2},{3,2},{5,2},{8,2},
    {5,2},{3,2},{1,2},{3,2},{5,2},{3,2},{5,2},{8,2},{5,6},{5,1},{5,1},{5,6},{5,1},{5,1},
    {5,2},{5,1},{5,1},{5,2},{5,2},{5,2},{5,1},{5,1},{5,2},{5,2},{5,8},{5,6},
    // from sixteenth 94
    {0,1},{0,1},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{3,2},{4,2},{5,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{5,1},{5,1},{4,2},{2,2},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{4,2},{5,2},{3,1},{5,1},{7,5},{6,1},{5,1},{4,1},{3,2},{5,2},{3,2},
    // from sixteenth 158
    {0,1},{0,1},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{3,2},{4,2},{5,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{5,1},{5,1},{4,2},{2,2},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{4,2},{5,2},{3,1},{5,1},{7,5},{6,1},{5,1},{4,1},{3,2},{5,2},{3,2},
    {5,1},{5,1},{5,2},{5,1},{5,1},{5,2},{5,1},{5,1},{5,2},{8,2},{5,2},{8,2},{5,2},{8,2},
    {5,2},{4,2},{3,2},{2,2},{1,2},{5,1},{5,1},{5,2},{5,1},{5,1},{5,2},{5,1},{5,1},{5,2},
    {8,2},{5,2},{8,2},{5,2},{8,2},{7,2},{6,2},{7,2},{6,2},{7,2},{5,1},{5,1},{5,2},{5,1},
    {5,1},{5,2},{5,1},{5,1},{5,2},{8,2},{5,2},{8,2},{5,2},{8,2},{5,2},{4,2},{3,2},{2,2},
    {1,2},{5,1},{5,1},{5,2},{5,1},{5,1},{5,2},{5,1},{5,1},{5,2},{8,2},{5,2},{8,2},{5,2},
    {8,2},{7,2},{6,2},{7,6},
    // from sixteenth 350
    {4,1},{4,1},{4,2},{4,1},{4,1},{4,2},{5,2},{6,2},{4,4},{6,2},{5,2},{3,4},{5,2},{4,2},
    {4,2},{4,2},{4,1},{4,1},{4,2},{4,1},{4,1},{4,2},{5,2},{6,2},{4,4},{6,2},{5,2},{3,4},
    {5,2},{4,6},{0,1},{0,1},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{3,2},{4,2},{5,2},{0,1},
    {0,1},{0,2},{0,1},{0,1},{3,2},{5,1},{5,1},{4,2},{2,2},{0,2},{0,1},{0,1},{0,2},{0,1},
    {0,1},{0,2},{0,1},{0,1},{3,2},{4,2},{5,2},{3,1},{5,1},{7,5},{6,1},{5,1},{4,1},{3,2},
    {5,2},{3,2},
    // from sixteenth 478
    {0,1},{0,1},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{3,2},{4,2},{5,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{5,1},{5,1},{4,2},{2,2},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{0,2},
    {0,1},{0,1},{3,2},{4,2},{5,2},{3,1},{5,1},{7,5},{6,1},{5,1},{4,1},{3,2},{5,2},{3,2},
    {0,1},{2,1},{3,2},{3,1},{3,1},{3,2},{3,2},{5,6},{4,2},
    // from sixteenth 560
    {7,2},{6,2},{7,2},{5,2},{4,1},{5,1},{4,1},{5,1},{4,1},{5,1},{6,1},{7,1},{3,1},{4,1},
    {3,1},{4,1},{3,1},{4,1},{5,1},{6,1},{2,1},{3,1},{2,1},{3,1},{2,1},{3,1},{4,1},{5,1},
    {1,1},{2,1},{1,1},{2,1},{1,1},{2,1},{1,1},{2,1},{1,1},{2,1},{1,1},{2,1},{1,1},{4,1},
    {5,1},{6,1},{7,2},{7,1},{7,1},{7,2},{7,2},{8,6},{8,2},{7,2},{6,2},{7,2},{5,2},{4,1},
    {5,1},{4,1},{5,1},{4,1},{5,1},{6,1},{7,1},{3,1},{4,1},{3,1},{4,1},{3,1},{4,1},{5,1},
    {6,1},{2,1},{3,1},{2,1},{3,1},{2,1},{3,1},{4,1},{5,1},{1,1},{2,1},{1,1},{2,1},{1,1},
    {3,1},{2,1},{1,1},{0,1},{0,1},{0,1},{0,1},{0,2},
    // from sixteenth 670
    {4,1},{4,1},{4,2},{4,1},{4,1},{4,2},{4,1},{4,1},{5,2},{6,2},{7,2},{4,1},{4,1},{4,2},
    {4,1},{4,1},{4,2},{4,1},{4,1},{7,2},{7,2},{8,4},{5,2},{6,2},{7,4},{2,2},{3,2},{4,4},
    {5,2},{5,1},{5,1},{5,2},{5,2},{5,2},{4,1},{4,1},{4,2},{4,2},{4,2},{2,1},{2,1},{2,2},
    {2,2},{2,2},{1,1},{1,1},{1,2},{1,2},{1,2},{0,2},{1,2},{0,2},{2,2},{1,2},{4,2},{2,2},
    {5,2},{4,2},{5,2},{4,2},{7,2},{5,2},{8,2},{7,2},{5,6},{5,1},{5,1},{5,2},{5,2},{5,2},
    {5,2},{5,6},{5,2},{5,6},{1,2},{1,14},
};

// Grieg, "In the Hall of the Mountain King" (Peer Gynt, 1875): the whole piece, taken from a piano MIDI file.
// Sixteenth-note units. The theme comes round in 64-unit statements, each mapped onto the nine solenoids by the
// interval above its own first note, so every B-minor statement uses the same solenoids whatever its octave.
// The left-hand accompaniment is left out. TEMPO items carry the piece's long accelerando (units = bpm / 2).
const Note MOUNTAIN_KING[] = {
    // from sixteenth 0
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 64
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 128
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,8},
    // from sixteenth 192
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,8},{TEMPO,71},
    // from sixteenth 256
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 320
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{6,2},{3,2},{6,2},{8,2},{0,8},
    // from sixteenth 384
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 448
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 512
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,4},{3,4},
    // from sixteenth 576
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,4},{3,4},{TEMPO,73},
    // from sixteenth 640
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,4},{3,4},{TEMPO,74},
    // from sixteenth 704
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{TEMPO,75},
    {0,2},{TEMPO,77},{2,2},{TEMPO,78},{3,2},{TEMPO,80},{4,2},{TEMPO,82},{6,2},{TEMPO,83},{3,2},{TEMPO,85},{6,2},{TEMPO,87},
    {8,2},{TEMPO,88},{6,2},{TEMPO,90},{3,2},{TEMPO,92},{6,2},{TEMPO,93},{8,2},{TEMPO,95},{0,8},
    // from sixteenth 768
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 832
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},
    // from sixteenth 896
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{7,2},{3,2},{7,4},{6,8},
    // from sixteenth 960
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{8,2},{3,2},{8,4},{6,2},{3,2},{6,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{8,2},{3,2},{8,4},{6,8},{TEMPO,100},
    // from sixteenth 1024
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{6,2},{3,2},{6,2},{8,2},{7,2},{6,2},{3,2},{6,2},{7,8},{TEMPO,103},
    // from sixteenth 1088
    {0,2},{2,2},{3,2},{4,2},{6,2},{3,2},{6,4},{5,2},{2,2},{5,4},{4,2},{1,2},{4,4},{0,2},
    {2,2},{3,2},{4,2},{TEMPO,105},{6,2},{3,2},{TEMPO,108},{6,2},{8,2},{TEMPO,110},{6,2},{3,2},{6,2},{8,2},
    {0,9},{TEMPO,130},
    // rising-run flourish
    {5,1},{6,1},{7,1},{8,13},{5,1},{6,1},{7,1},{8,12},
    // coda statement at 1184
    {0,2},{1,2},{2,2},{3,2},{4,2},{2,2},{4,2},{7,2},{6,2},{4,2},{6,2},{8,2},{7,9},
    // rising-run flourish
    {5,1},{6,1},{7,1},{8,13},{5,1},{6,1},{7,1},{8,12},
    // coda statement at 1248
    {0,2},{1,2},{2,2},{3,2},{4,2},{2,2},{4,2},{7,2},{6,2},{4,2},{6,2},{8,2},{7,9},
    // rising-run flourish
    {5,1},{6,1},{7,1},{8,13},{5,1},{6,1},{7,1},{8,13},{5,1},{6,1},{7,1},{8,1},{5,1},{6,1},
    {7,1},{8,1},{5,1},{6,1},{7,1},{8,4},{5,1},{5,1},{6,1},{7,1},{8,1},{5,1},{6,1},{7,1},
    {8,1},{5,1},{6,1},{7,1},{8,12},
    // low roll
    {0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,1},
    {0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,1},{0,1},{1,2},
    // rising-run flourish
    {5,1},{6,1},{7,1},{8,4},
};

#define SONG(name, notes, bpm) { name, notes, (uint16_t)(sizeof(notes) / sizeof(notes[0])), bpm, 1 }
#define SONG_FINE(name, notes, bpm) { name, notes, (uint16_t)(sizeof(notes) / sizeof(notes[0])), bpm, 2 }

const Song SONGS[] = {
    SONG("Ode to Joy",   ODE_TO_JOY,   110),
    SONG("Twinkle",      TWINKLE,      100),
    SONG("Jingle Bells", JINGLE_BELLS, 130),
    SONG_FINE("Can-Can",       CAN_CAN,       154),
    SONG_FINE("William Tell",  WILLIAM_TELL,  148),
    SONG_FINE("Mountain King", MOUNTAIN_KING, 138),
};
const uint8_t NUM_SONGS = sizeof(SONGS) / sizeof(SONGS[0]);

}  // namespace


Party::Party(Solenoids& solenoids) : _solenoids(solenoids){
}

uint8_t Party::songCount(){
    return NUM_SONGS;
}

const char* Party::songName(uint8_t song){
    return song < NUM_SONGS ? SONGS[song].name : "";
}

float Party::songTempo(uint8_t song){
    return song < NUM_SONGS ? SONGS[song].bpm : 0;
}

int Party::findSong(const char* numberOrName){
    if (!numberOrName || !*numberOrName) return -1;
    char* end = nullptr;
    long n = strtol(numberOrName, &end, 10);
    if (*end == 0) return (n >= 1 && n <= NUM_SONGS) ? (int)(n - 1) : -1;
    for (uint8_t i = 0; i < NUM_SONGS; i++)
        if (!strncasecmp(SONGS[i].name, numberOrName, strlen(numberOrName))) return i;
    return -1;
}

bool Party::start(uint8_t song, float bpm, bool loop){
    if (song >= NUM_SONGS) return false;
    _song = song;
    _bpm = bpm > 0 ? bpm : SONGS[song].bpm;
    _startBpm = _bpm;
    _loop = loop;
    _index = 0;
    _nextAtUs = micros();
    _active = true;
    return true;
}

void Party::stop(){
    _active = false;
}

bool Party::active(){
    return _active;
}

float Party::tempo(){
    return _bpm;
}

void Party::setTapMs(float ms){
    if (ms < 1.0f) ms = 1.0f;
    unsigned long us = (unsigned long)(ms * 1000.0f);
    _tapUs = us > MAX_TAP_US ? MAX_TAP_US : us;
}

float Party::tapMs(){
    return _tapUs / 1000.0f;
}

void Party::update(){
    if (!_active) return;

    long late = (long)(micros() - _nextAtUs);
    if (late < 0) return;
    if (late > 200000L) _nextAtUs = micros();       // fell far behind (e.g. a long command): resync, don't machine-gun

    const Song& song = SONGS[_song];
    if (_index >= song.length) {
        if (!_loop) { _active = false; return; }
        _index = 0;
        _bpm = _startBpm;                               // a song that speeds up starts slow again
    }

    const Note& note = song.notes[_index++];
    if (note.pitch == TEMPO) {
        _bpm = note.units * 2.0f * _startBpm / song.bpm;    // scaled, so 'party <song> <bpm>' stretches the whole tempo map
        return;                                             // takes no time: the next note plays on the next call
    }
    unsigned long unitUs = (unsigned long)(30000000.0f / _bpm / song.division);
    unsigned long noteUs = note.units * unitUs;

    if (note.pitch != REST) {
        unsigned long tap = _tapUs;
        if (noteUs && tap > noteUs * 6 / 10) tap = noteUs * 6 / 10;   // leave a gap so repeated notes stay distinct
        _solenoids.fire(note.pitch, tap);
    }
    _nextAtUs += noteUs;
}
