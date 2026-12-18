// Built-in patterns for the Patterns card. Each one says whether the pixel at column c, row r is lit, for a display
// `cols` wide and `rows` tall, so it stretches to whatever width the board is set to.

export interface PatternDef {
  name: string
  lit: (c: number, r: number, cols: number, rows: number) => boolean
}

const mod = (n: number, m: number) => ((n % m) + m) % m

// A well-spread pseudo-random number for a position, so "random" patterns look the same every time.
function hash(n: number) {
  let h = n + 1
  h = Math.imul(h ^ (h >>> 16), 0x45d9f3b)
  h = Math.imul(h ^ (h >>> 16), 0x45d9f3b)
  return (h ^ (h >>> 16)) & 0xffff
}

// Pixels along a curve y(x). Each column lights everything between where the curve enters and leaves it, so steep
// sections stay joined up instead of breaking into dots.
function onCurve(y: (x: number) => number, c: number, r: number) {
  const a = Math.round(y(c - 0.5))
  const b = Math.round(y(c + 0.5))
  return r >= Math.min(a, b) && r <= Math.max(a, b)
}

const BAYER = [
  [0, 8, 2, 10],
  [12, 4, 14, 6],
  [3, 11, 1, 9],
  [15, 7, 13, 5],
]

export const PATTERNS: PatternDef[] = [
  { name: 'Chequered flag', lit: (c, r) => (Math.floor(c / 3) + Math.floor(r / 3)) % 2 === 0 },
  { name: 'Checkerboard', lit: (c, r) => (c + r) % 2 === 0 },
  { name: 'Alternating rows', lit: (_c, r) => r % 2 === 0 },
  { name: 'Alternating columns', lit: (c) => c % 2 === 0 },
  { name: 'Wide bars', lit: (c) => Math.floor(c / 3) % 2 === 0 },
  { name: 'Diagonal stripes', lit: (c, r) => mod(c + r, 4) < 2 },
  {
    name: 'Sine wave',
    lit: (c, r, _cols, rows) => {
      const mid = (rows - 1) / 2
      return onCurve((x) => mid - mid * Math.sin((2 * Math.PI * x) / 16), c, r)
    },
  },
  {
    name: 'Zig-zag',
    lit: (c, r, _cols, rows) => {
      const top = rows - 1
      return onCurve((x) => Math.abs(mod(x, 2 * top) - top), c, r)
    },
  },
  {
    name: 'Diamonds',
    lit: (c, r, _cols, rows) => Math.abs(mod(c, 8) - 4) + Math.abs(r - (rows - 1) / 2) === 4,
  },
  {
    name: 'Chevrons',
    lit: (c, r, _cols, rows) => mod(c + Math.floor(Math.abs(r - (rows - 1) / 2)), 6) < 2,
  },
  {
    name: 'Ripples',
    lit: (c, r, cols, rows) => Math.floor(Math.hypot(c - (cols - 1) / 2, r - (rows - 1) / 2) / 2) % 2 === 0,
  },
  { name: 'Frame', lit: (c, r, cols, rows) => r === 0 || r === rows - 1 || c === 0 || c === cols - 1 },
  { name: 'Dots', lit: (c, r) => c % 2 === 0 && r % 2 === 0 },
  {
    name: 'Brickwork',
    lit: (c, r) => r % 3 === 0 || mod(c + (Math.floor(r / 3) % 2) * 4, 8) === 0,
  },
  {
    name: 'Equaliser',
    lit: (c, r, _cols, rows) => c % 2 === 0 && r >= rows - 1 - (hash(c) % rows),
  },
  { name: 'Static', lit: (c, r, _cols, rows) => (hash(c * rows + r) & 1) === 1 },
  {
    name: 'Fade out',
    lit: (c, r, cols) => BAYER[mod(r, 4)][mod(c, 4)] < (16 * (cols - 1 - c)) / Math.max(1, cols - 1) + 0.5,
  },
  { name: 'Solid', lit: () => true },
]

// One bitmask per column (bit 0 = row 1, the top), the way the board holds a pattern.
export function render(def: PatternDef, cols: number, rows: number, invert: boolean): number[] {
  const out: number[] = []
  for (let c = 0; c < cols; c++) {
    let mask = 0
    for (let r = 0; r < rows; r++) if (def.lit(c, r, cols, rows) !== invert) mask |= 1 << r
    out.push(mask)
  }
  return out
}

// Three hex digits per column: the form the 'draw' command takes.
export function encodeColumns(masks: number[]): string {
  return masks.map((m) => (m & 0x1ff).toString(16).padStart(3, '0')).join('')
}
