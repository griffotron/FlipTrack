<script lang="ts">
  import { device } from './device.svelte'

  const online = $derived(device.connected && device.status !== null)
  const time = $derived(device.status?.time)
  const cols = $derived(device.status?.cfg.cols ?? 0)
  const unit = $derived(device.status?.cfg.tempUnit ?? 'C')
  const tooNarrow = $derived(!!time && cols < time.needCols)

  // The three parts, in the order they appear on the display.
  type Part = 'date' | 'time' | 'temp'
  const PARTS: { id: Part; label: string }[] = [
    { id: 'date', label: 'Date' },
    { id: 'temp', label: 'Temperature' },
    { id: 'time', label: 'Time' },
  ]

  function selected(): Record<Part, boolean> {
    return { date: !!time?.showDate, time: !!time?.showTime, temp: !!time?.showTemp }
  }

  // Columns the display needs for a set of parts.
  function columnsFor(set: Record<Part, boolean>, compact: boolean = time?.compact ?? false): number {
    if (!time) return 0
    const w = time.widths
    let total = 0
    let gap = 0                                    // what goes before the next part
    for (const p of PARTS) {
      if (!set[p.id]) continue
      const width = p.id === 'date' ? (compact ? w.dateCompact : w.dateFull) : w[p.id]
      total += (total ? gap : 0) + width
      gap = p.id === 'date' && compact ? w.compactGap : w.gap
    }
    return total
  }

  // The compact date is never wider than the ordinary one, so only switching it off can fail to fit while the clock runs.
  const compactBlocked = $derived(
    !!time && time.on && time.compact && columnsFor(selected(), false) > cols
      ? `Needs ${columnsFor(selected(), false)} columns without it; the display has ${cols}. Stop the clock to change it.`
      : '',
  )

  // Why a part cannot be switched on or off right now, or '' if it can.
  function blockedReason(id: Part): string {
    if (!time) return ''
    const now = selected()
    if (now[id]) return PARTS.filter((p) => now[p.id]).length === 1 ?'Something has to be shown - switch another part on first.' : ''
    if (id === 'temp' && !time.wifi) return 'The board is not on a Wi-Fi network.'
    // While the clock is running the display is being drawn, so only a combination that fits can be switched to. When it is
    // stopped any combination can be chosen: it just cannot be started until the display is wide enough.
    if (!time.on) return ''
    const wanted = columnsFor({ ...now, [id]: true })
    return wanted > cols ? `Needs ${wanted} columns; the display has ${cols}. Stop the clock to change what it shows.` : ''
  }

  function toggle(id: Part) {
    const next = { ...selected(), [id]: !selected()[id] }
    device.send(`timeitems ${PARTS.filter((p) => next[p.id]).map((p) => p.id).join(' ')}`)
  }

  function toggleCompact() {
    device.send(`compact ${time?.compact ? 'off' : 'on'}`)
  }

  const usDate = $derived((device.status?.cfg.dateFormat ?? 0) >= 6)

  function setClockFromDevice() {
    device.send(`clock ${Math.floor(Date.now() / 1000)}`)
  }

  const tempProblem = $derived(
    time?.tempError === 1 ? 'The weather service could not be reached.' : time?.tempError === 2 ? 'The weather service sent a reply that could not be read.' : '',
  )
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <div class="flex items-center gap-2">
      <h2 class="card-title text-base">Clock</h2>
      {#if time?.on}
        <span class="badge {time.updating ? 'badge-warning' : 'badge-success'}">{time.updating ? 'Updating' : 'On'}</span>
      {:else}
        <span class="badge badge-ghost">Off</span>
      {/if}
    </div>

    <div class="flex flex-wrap items-end gap-6">
      <div>
        <div class="text-xs opacity-60">On the display</div>
        <div class="font-mono text-2xl">{time?.shown || '--'}</div>
      </div>
      <div>
        <div class="text-xs opacity-60">Local time</div>
        <div class="font-mono text-xl opacity-80">{time?.now || '--:--:--'}</div>
      </div>
      <div>
        <div class="text-xs opacity-60">Outside</div>
        <div class="font-mono text-xl opacity-80">{time?.tempOk ? `${time.temp}°${unit}` : '--'}{#if time?.tempFetching}<span class="loading loading-spinner loading-xs ml-2"></span>{/if}</div>
      </div>
    </div>

    <div>
      <div class="mb-1 text-xs opacity-60">Show, left to right</div>
      <div class="flex flex-wrap gap-x-5 gap-y-1">
        {#each PARTS as p}
          {@const checked = selected()[p.id]}
          {@const reason = blockedReason(p.id)}
          <label class="flex items-center gap-2 {reason ? 'opacity-60' : 'cursor-pointer'}">
            <input class="toggle toggle-sm toggle-primary" type="checkbox" {checked} disabled={!online || !!reason} onchange={() => toggle(p.id)} />
            <span class="label-text">{p.label}</span>
          </label>
        {/each}
      </div>
      {#each PARTS as p}
        {@const reason = blockedReason(p.id)}
        {#if online && reason}
          <p class="mt-1 text-xs opacity-70">{p.label}: {reason}</p>
        {/if}
      {/each}
      <label class="mt-2 flex items-center gap-2 {compactBlocked ? 'opacity-60' : 'cursor-pointer'}">
        <input class="toggle toggle-sm toggle-primary" type="checkbox" checked={!!time?.compact} disabled={!online || !!compactBlocked} onchange={toggleCompact} />
        <span class="label-text">Compact date</span>
        <span class="text-xs opacity-60">{usDate ? 'MM.DD' : 'DD.MM'}, {time?.widths.dateCompact ?? 19} columns</span>
      </label>
      <label class="mt-2 flex items-center gap-2">
        <span class="label-text text-xs opacity-70">Align</span>
        <select
          class="select select-xs select-bordered"
          disabled={!online}
          value={device.status?.cfg.clockAlign ?? 'center'}
          onchange={(e) => device.send(`clockalign ${e.currentTarget.value}`)}
        >
          <option value="left">Left</option>
          <option value="center">Centre</option>
          <option value="right">Right</option>
        </select>
      </label>
      {#if online && compactBlocked}
        <p class="mt-1 text-xs opacity-70">Compact date: {compactBlocked}</p>
      {/if}
      {#if online && time && !time.wifi}
        <p class="mt-1 text-xs opacity-70">
          The temperature comes from the internet, so it is only available when the board has joined a Wi-Fi network
          {#if device.status?.ap}(it is running its own access point){/if}.
        </p>
      {/if}
    </div>

    <div class="flex flex-wrap gap-2">
      {#if time?.on}
        <button class="btn btn-sm btn-warning" disabled={!online} onclick={() => device.send('time off')}>Stop clock mode</button>
        <button class="btn btn-sm btn-outline" disabled={!online || time.updating} onclick={() => device.send('time redraw')}>Redraw all</button>
      {:else}
        <button class="btn btn-sm btn-primary" disabled={!online || tooNarrow} onclick={() => device.send('time on')}>Start clock mode</button>
      {/if}
    </div>

    {#if time?.on && time.updating}
      <p class="text-xs opacity-70">
        {time.from === 0 ? 'Redrawing the whole display.' : `Redrawing from column ${time.from + 1} to the end only.`}
      </p>
    {/if}
    {#if tooNarrow && online}
      <div class="alert alert-warning py-2 text-sm">What is switched on needs {time?.needCols} columns; the display is set to {cols}.</div>
    {/if}
    {#if time?.showTemp && tempProblem}
      <div class="alert alert-warning py-2 text-sm">{tempProblem} It will try again shortly.</div>
    {/if}
    {#if time && !time.synced && (time.showDate || time.showTime)}
      <div class="alert alert-warning flex-wrap py-2 text-sm">
        <span>
          The board's clock has not been set. It sets itself over Wi-Fi (NTP) when it can reach the internet
          {#if device.status?.ap}— it is running its own access point, so it cannot{/if}.
        </span>
        <button class="btn btn-xs" disabled={!online} onclick={setClockFromDevice}>Set from this device</button>
      </div>
    {/if}
    <p class="text-xs opacity-60">
      Shows the date, temperature and time at the text row and the alignment chosen here. Which parts are shown, the alignment and the
      compact date are saved, and the Startup card can start the clock when the button is pressed. After the first full draw, only the part of the display from
      the first changed column to the right-hand end is wiped and redrawn, so a new temperature redraws just the temperature. The time
      zone, date format, temperature unit and location are in Settings. The temperature is read from Open-Meteo every 15 minutes.
      The compact date replaces the chosen format with light-on-dark digits 5 pixels high, DD.MM (or MM.DD when a US date format is
      chosen), so the date and the time fit on 42 columns.
    </p>
  </div>
</div>
