<script lang="ts">
  import { device } from './device.svelte'

  let stripMm = $state(150)
  const online = $derived(device.connected && device.status !== null)

  // Solenoid test: one pulse on one solenoid. The board refuses anything over 1000 ms as well.
  const FIRE_MAX_MS = 1000
  const SOLENOIDS = [1, 2, 3, 4, 5, 6, 7, 8, 9]
  let fireMs = $state(200)
  const fireValid = $derived(Number.isFinite(fireMs) && fireMs >= 1)
  const fireClamped = $derived(Math.min(FIRE_MAX_MS, Math.max(1, Math.round(fireMs || 0))))

  function fire(n: number) {
    device.send(`fire ${n} ${fireClamped}`)
  }

  function calibrate() {
    const ok = confirm(
      `Calibrate with a ${stripMm} mm strip?\n\n` +
        'Fit the strip to the end stop first, with the carriage well to the left of its trigger point and the sensor clear.\n' +
        'When the carriage backs off and the LED flashes, you have 3 seconds to remove the strip.',
    )
    if (ok) device.send(`calibrate ${stripMm}`)
  }
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <h2 class="card-title text-base">Controls</h2>

    <div class="flex flex-wrap gap-2">
      <button class="btn btn-sm btn-primary" disabled={!online} onclick={() => device.send('home')}>Home</button>
      <button class="btn btn-sm btn-primary" disabled={!online} onclick={() => device.send('wipe')}>Wipe</button>
      <button class="btn btn-sm btn-primary" disabled={!online} onclick={() => device.send('ready')}>Ready</button>
      <button class="btn btn-sm btn-secondary" disabled={!online} onclick={() => device.send('go')}>Go (home + wipe + run)</button>
      <button class="btn btn-sm btn-accent" disabled={!online} onclick={() => device.send('run')}>Run</button>
      <button class="btn btn-sm btn-error ml-auto" disabled={!device.connected} onclick={() => device.send('stop')}>Stop</button>
    </div>

    <div class="flex flex-wrap items-center gap-2">
      <span class="text-xs opacity-70">Jog (mm)</span>
      {#each [-50, -10, -1, 1, 10, 50] as d}
        <button class="btn btn-xs" disabled={!online} onclick={() => device.send(`jog ${d}`)}>{d > 0 ? '+' : ''}{d}</button>
      {/each}
    </div>

    <div class="flex flex-wrap items-end gap-2">
      <label class="form-control w-28">
        <span class="label-text text-xs opacity-70">Strip length (mm)</span>
        <input class="input input-sm input-bordered" type="number" min="1" bind:value={stripMm} />
      </label>
      <button class="btn btn-sm btn-outline" disabled={!online || !(stripMm > 0)} onclick={calibrate}>Calibrate steps/mm</button>
    </div>

    <div>
      <h3 class="mb-1 text-xs font-semibold uppercase tracking-wide opacity-60">Solenoid test</h3>
      <div class="flex flex-wrap items-end gap-2">
        <label class="form-control w-28">
          <span class="label-text text-xs opacity-70">Pulse (ms)</span>
          <input
            class="input input-sm input-bordered"
            type="number"
            min="1"
            max={FIRE_MAX_MS}
            step="10"
            bind:value={fireMs}
            onchange={() => {
              if (fireValid) fireMs = fireClamped      // show the value that will actually be used
            }}
          />
        </label>
        <span class="pb-2 text-xs opacity-60">1 to {FIRE_MAX_MS} ms</span>
      </div>
      <div class="mt-2 flex flex-wrap gap-2">
        {#each SOLENOIDS as n}
          <button class="btn btn-sm btn-outline" style="padding-inline: 2em" disabled={!online || !fireValid} onclick={() => fire(n)}>Fire {n}</button>
        {/each}
      </div>
      <p class="mt-1 text-xs opacity-60">Pulses that solenoid once. Refused while the carriage is moving or a run is under way.</p>
    </div>
  </div>
</div>
