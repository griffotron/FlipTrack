<script lang="ts">
  import { device } from './device.svelte'

  const MAX_COLS = 64
  const STORE_KEY = 'fliptrack.drawing'

  // The drawing: one bitmask per column, bit 0 = row 1 (the top). Kept for all 64 possible columns so that changing the
  // display width does not lose anything. It is remembered in this browser, so a reload does not lose it either.
  function restore(): number[] {
    try {
      const saved = JSON.parse(localStorage.getItem(STORE_KEY) ?? 'null')
      if (Array.isArray(saved) && saved.length === MAX_COLS && saved.every((m) => Number.isInteger(m))) return saved
    } catch {
      /* no storage, or nothing saved yet */
    }
    return new Array(MAX_COLS).fill(0)
  }
  let cells = $state<number[]>(restore())

  $effect(() => {
    const snapshot = JSON.stringify(cells)
    try {
      localStorage.setItem(STORE_KEY, snapshot)
    } catch {
      /* private window or storage blocked: the drawing just isn't remembered */
    }
  })

  const online = $derived(device.connected && device.status !== null)
  const cols = $derived(Math.min(MAX_COLS, device.status?.cfg.cols ?? device.pattern?.cols ?? 40))
  const rows = $derived(device.pattern?.rows ?? 9)
  const rowList = $derived(Array.from({ length: rows }, (_, r) => r))
  const colList = $derived(Array.from({ length: cols }, (_, c) => c))
  const lit = $derived(cells.slice(0, cols).reduce((n, m) => n + bitCount(m & ((1 << rows) - 1)), 0))
  const busy = $derived(
    !!device.status && (device.status.running || device.status.moving || device.status.homing !== 'off' || device.status.time.on || device.status.partyPhase !== 'off'),
  )

  function bitCount(v: number) {
    let n = 0
    for (; v; v &= v - 1) n++
    return n
  }

  // ---- drawing with a mouse or a finger ----
  let grid: HTMLDivElement | undefined = $state()
  let painting = false
  let paintValue = true // pressing on an unlit pixel draws; pressing on a lit one rubs out
  let last: { c: number; r: number } | null = null

  function cellAt(e: PointerEvent) {
    if (!grid) return null
    const box = grid.getBoundingClientRect()
    const c = Math.floor(((e.clientX - box.left) / box.width) * cols)
    const r = Math.floor(((e.clientY - box.top) / box.height) * rows)
    return { c: Math.max(0, Math.min(cols - 1, c)), r: Math.max(0, Math.min(rows - 1, r)) }
  }

  function setPixel(c: number, r: number) {
    if (paintValue) cells[c] |= 1 << r
    else cells[c] &= ~(1 << r)
  }

  // Every pixel on the straight line between two cells, so a quick stroke leaves no gaps.
  function line(from: { c: number; r: number }, to: { c: number; r: number }) {
    let { c, r } = from
    const dc = Math.abs(to.c - c)
    const dr = -Math.abs(to.r - r)
    const sc = c < to.c ? 1 : -1
    const sr = r < to.r ? 1 : -1
    let err = dc + dr
    for (;;) {
      setPixel(c, r)
      if (c === to.c && r === to.r) break
      const e2 = 2 * err
      if (e2 >= dr) {
        err += dr
        c += sc
      }
      if (e2 <= dc) {
        err += dc
        r += sr
      }
    }
  }

  function down(e: PointerEvent) {
    if (e.pointerType === 'mouse' && e.button !== 0) return
    const cell = cellAt(e)
    if (!cell) return
    e.preventDefault()
    grid?.setPointerCapture(e.pointerId)
    painting = true
    paintValue = !(cells[cell.c] & (1 << cell.r))
    last = cell
    setPixel(cell.c, cell.r)
  }

  function move(e: PointerEvent) {
    if (!painting) return
    // Browsers batch fast pointer movement, so use every sample they kept, not just the last one.
    const events = e.getCoalescedEvents?.() ?? []
    for (const ev of events.length ? events : [e]) {
      const cell = cellAt(ev)
      if (!cell) continue
      line(last ?? cell, cell)
      last = cell
    }
  }

  function up() {
    painting = false
    last = null
  }

  // ---- whole-drawing actions ----
  function clearAll() {
    cells.fill(0)
  }
  function invert() {
    const all = (1 << rows) - 1
    for (let c = 0; c < cols; c++) cells[c] = ~cells[c] & all
  }
  function fromBoard() {
    const d = device.pattern?.d
    if (!d) return
    for (let c = 0; c < MAX_COLS; c++) cells[c] = d[c] ?? 0
  }

  // Three hex digits per column, which is how the 'draw' command takes it. Sent for the columns the display has.
  function encode() {
    return cells
      .slice(0, cols)
      .map((m) => (m & 0x1ff).toString(16).padStart(3, '0'))
      .join('')
  }
  function print() {
    device.send(`draw print ${encode()}`)
  }
  function preview() {
    device.send(`draw ${encode()}`)
  }
</script>

<details class="collapse collapse-arrow rounded-box bg-base-200 shadow">
  <summary class="collapse-title text-base font-semibold">
    Draw <span class="text-xs font-normal opacity-60">{lit} pixel{lit === 1 ? '' : 's'}</span>
  </summary>
  <div class="collapse-content flex flex-col gap-3">

    <div
      bind:this={grid}
      class="mx-auto grid w-full touch-none select-none gap-[2px] rounded bg-base-300 p-[2px]"
      style="grid-template-columns: repeat({cols}, minmax(0, 1fr)); max-width: {cols * 30}px; cursor: crosshair"
      role="application"
      aria-label="Drawing canvas: click or touch and drag to draw"
      onpointerdown={down}
      onpointermove={move}
      onpointerup={up}
      onpointercancel={up}
      onlostpointercapture={up}
    >
      {#each rowList as r}
        {#each colList as c}
          <div class="aspect-square rounded-[2px] {cells[c] & (1 << r) ? 'bg-primary' : 'bg-base-100'}"></div>
        {/each}
      {/each}
    </div>
    <p class="text-xs opacity-60">
      Click or touch and drag to draw. Starting on a lit pixel rubs out instead. The canvas matches the display's {cols} columns.
    </p>

    <div class="flex flex-wrap items-center gap-2">
      <button class="btn btn-sm btn-outline" onclick={clearAll}>Clear</button>
      <button class="btn btn-sm btn-outline" onclick={invert}>Invert</button>
      <button class="btn btn-sm btn-outline" disabled={!device.pattern} onclick={fromBoard} title="Copy the board's current pattern onto the canvas">
        Load from board
      </button>
      <button class="btn btn-sm btn-outline ml-auto" disabled={!online || busy} onclick={preview} title="Send the drawing to the board's pattern without printing">
        Send
      </button>
      <button class="btn btn-sm btn-secondary" disabled={!online || busy} onclick={print}>Print</button>
    </div>
    {#if busy}
      <p class="text-xs opacity-60">The carriage is busy (or time / party mode is on) - wait for it to finish, or press Stop.</p>
    {/if}
  </div>
</details>
