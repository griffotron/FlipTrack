// Messages the board sends over the WebSocket (one JSON object per text frame).

export interface Config {
  speed: number        // mm/s
  accel: number        // mm/s^2
  startSpeed: number   // mm/s
  pitch: number        // mm
  scale: number        // %
  duty: number         // %
  maxPulse: number     // ms, safety cap on one solenoid pulse
  pulseMs: number      // ms, the solenoid on-time per block at the current speed
  pulseClipped: boolean // the cap is shortening the pulse below the block's passing time
  spmm: number         // full steps per mm
  microsteps: number
  cols: number
  leftOffset: number   // mm
  rightOffset: number  // mm
  origin: number       // mm
  homeSpeed: number    // mm/s
  homePos: number      // mm
  wipeSpeed: number    // mm/s
  wiperOffset: number  // mm, how far the wiper head is to the right of the flipper head
  wipeMargin: number   // columns left of the first change that time mode also wipes and redraws
  travel: number       // mm, total wipe / run travel
  // advanced settings
  spr: number          // full steps per motor revolution
  maxRate: number      // pulses/s, step-rate ceiling
  pwmFreq: number      // Hz, solenoid PWM
  tapMs: number        // ms, party-mode tap length
  textRow: number      // row the top of printed text sits on
  textAlign: 'left' | 'center' | 'right'
  runCurrent: number   // mA RMS
  holdPct: number      // % of the run current
  stealth: boolean     // stealthChop (true) or spreadCycle (false)
  dirInverted: boolean
  holdIdle: boolean    // keep the coils energised between moves
  esHigh: boolean      // end stop triggers when the pin reads high
  esPull: 'pullup' | 'pulldown' | 'nopull'
  esAnalog: boolean    // detect by pin voltage rather than the digital input
  clockAlign: 'left' | 'center' | 'right'   // where the clock sits in the columns
  buttonLed: 'on' | 'off' | 'printing'      // the push button's LED once the startup sequence is over
  dateFormat: number   // index into DATE_FORMATS
  tempUnit: 'C' | 'F'
  latitude: number     // degrees, where the temperature is taken for
  longitude: number
}

export interface StartupInfo {
  test: boolean        // print the diagonal stripes test pattern
  message: boolean     // print the message, centred
  clock: boolean       // start the clock
  text: string         // the message
  running: boolean     // the sequence is under way
  activated: boolean   // the button has been pressed (or the sequence run) since power-up; the button flashes until then
}

export interface TimeInfo {
  on: boolean          // time mode is running
  synced: boolean      // the board's clock has been set
  now: string          // local time HH:MM:SS, empty until synced
  shown: string        // what is on the display (or being drawn) as text, e.g. "25 NOV  12°C  14:05"; empty before the first update
  tz: string           // POSIX time zone string
  updating: boolean    // the display is being wiped and redrawn
  from: number         // first column of the update under way, 0 = the whole display
  showDate: boolean    // which parts time mode shows, left to right: date, temperature, time
  showTime: boolean
  showTemp: boolean
  needCols: number     // columns the parts that are switched on take
  compact: boolean     // the date is drawn compact: DD.MM in 3 x 5 pixel digits
  widths: {            // columns each part takes, and between parts
    date: number       // the date as it is drawn now
    dateFull: number   // the date in the chosen format
    dateCompact: number
    time: number
    temp: number
    gap: number
    compactGap: number // the gap after a compact date
  }
  wifi: boolean        // joined to a Wi-Fi network (the temperature needs the internet)
  tempOk: boolean      // there is a recent temperature reading
  temp: number         // the reading, in the chosen unit
  tempFetching: boolean
  tempError: 0 | 1 | 2 // 0 fine, 1 the request failed, 2 the reply made no sense
}

export interface Status {
  t: 'status'
  pos: number          // mm
  moving: boolean
  running: boolean     // a run is in progress
  party: boolean
  partySong: number    // index into the songs list while playing, -1 otherwise
  partyBpm: number     // tempo of the song playing
  partyLoop: boolean
  partyPhase: 'off' | 'print' | 'play' | 'clear' | 'return'   // printing PARTY!!!, playing, wiping, returning home
  homing: string       // off | backoff | seek | release | wipe | cal-strip | cal-backoff | cal-pause | cal-stop | failed
  homed: boolean
  endstop: boolean
  saved: boolean       // false while a changed setting is waiting to be written to flash
  ip: string
  ap: boolean          // true when the board is running its own access point
  time: TimeInfo
  startup: StartupInfo
  cfg: Config
}

export interface PatternMsg {
  t: 'pattern'
  cols: number
  rows: number
  d: number[]          // one bitmask per column, bit 0 = row 1 (top)
}

export interface SongInfo {
  n: string            // name
  bpm: number          // the song's own tempo
}

export interface SongsMsg {
  t: 'songs'
  d: SongInfo[]
}

export interface LogMsg {
  t: 'log'
  m: string
}

export type BoardMessage = Status | PatternMsg | SongsMsg | LogMsg
