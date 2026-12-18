<script lang="ts">
  import { device } from './device.svelte'

  let song = $state(0)            // index into the song list
  let bpm = $state('')            // empty = the song's own tempo
  let loop = $state(false)

  const status = $derived(device.status)
  const online = $derived(device.connected && status !== null)
  const songs = $derived(device.songs)
  const phase = $derived(status?.partyPhase ?? 'off')
  const underway = $derived(phase !== 'off')
  const playing = $derived(phase === 'play')
  const PHASES = { print: 'Printing PARTY!!!', play: 'Playing', clear: 'Wiping', return: 'Returning home' } as const
  // The carriage has to be idle (and time mode off) for the board to start a song.
  const blocked = $derived(!!status && !underway && (status.running || status.moving || status.homing !== 'off' || status.time.on))
  const defaultBpm = $derived(songs[song]?.bpm ?? 0)
  const nowPlaying = $derived(playing && status && status.partySong >= 0 ? songs[status.partySong]?.n : undefined)

  function start() {
    const tempo = parseFloat(bpm)
    const parts = ['party', String(song + 1)]
    if (Number.isFinite(tempo) && tempo > 0) parts.push(String(tempo))
    if (loop) parts.push('loop')
    device.send(parts.join(' '))
  }
</script>

<details class="collapse collapse-arrow self-start rounded-box bg-base-200 shadow">
  <summary class="collapse-title flex items-center gap-2 text-base font-semibold">
    Party mode
    {#if phase !== 'off'}
      <span class="badge {playing ? 'badge-success' : 'badge-warning'}">{PHASES[phase]}</span>
    {/if}
  </summary>
  <div class="collapse-content flex flex-col gap-3">

    <div class="flex flex-wrap items-end gap-2">
      <label class="form-control">
        <span class="label-text text-xs opacity-70">Song</span>
        <select class="select select-sm select-bordered" disabled={!online || songs.length === 0} bind:value={song} onchange={() => (bpm = '')}>
          {#each songs as s, i}
            <option value={i}>{s.n}</option>
          {/each}
        </select>
      </label>
      <label class="form-control w-28">
        <span class="label-text text-xs opacity-70">Tempo (bpm)</span>
        <input
          class="input input-sm input-bordered"
          type="number"
          min="30"
          max="300"
          placeholder={defaultBpm ? String(Math.round(defaultBpm)) : ''}
          disabled={!online}
          bind:value={bpm}
        />
      </label>
      <label class="label cursor-pointer gap-2">
        <input class="checkbox checkbox-sm" type="checkbox" disabled={!online} bind:checked={loop} />
        <span class="label-text">Loop</span>
      </label>
    </div>

    <div class="flex flex-wrap items-center gap-2">
      <button class="btn btn-sm btn-primary" disabled={!online || underway || blocked || songs.length === 0} onclick={start}>Play</button>
      <button class="btn btn-sm btn-error" disabled={!online || !underway} onclick={() => device.send('stop')}>{playing ? 'Stop song' : 'Stop'}</button>
      {#if playing && status}
        <span class="text-sm opacity-80">
          {nowPlaying ?? 'Playing'} at {Math.round(status.partyBpm)} bpm{status.partyLoop ? ', looping' : ''}
        </span>
      {/if}
    </div>

    {#if blocked}
      <p class="text-xs opacity-60">
        {status?.time.on ? 'Time mode is on - stop it first.' : 'The carriage is busy - wait for it to finish, or press Stop.'}
      </p>
    {/if}
    <p class="text-xs opacity-60">
      Prints PARTY!!! across the display (as many times as fit), taps the tune out on the solenoids, then wipes the display and
      sends the carriage home. Stopping the song does the same clean-up; Stop at any other point halts the carriage where it is.
      Solenoid 1 plays the lowest note up to solenoid 9 for the highest. Leave tempo blank to use the song's own. The tap length
      is in Settings, and a higher PWM duty makes the taps louder.
    </p>
  </div>
</details>
