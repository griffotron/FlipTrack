<script lang="ts">
  import { device } from './device.svelte'

  const s = $derived(device.status)

  const homingText: Record<string, string> = {
    off: 'Idle',
    backoff: 'Homing: backing off the end stop',
    seek: 'Homing: seeking the end stop',
    release: 'Homing: releasing the end stop',
    wipe: 'Wiping the display',
    'cal-strip': 'Calibrating: finding the strip',
    'cal-backoff': 'Calibrating: backing off',
    'cal-pause': 'Calibrating: REMOVE THE STRIP',
    'cal-stop': 'Calibrating: finding the end stop',
    failed: 'HOMING ERROR - press Stop to clear',
  }

  const state = $derived(
    !s ? '' : s.homing !== 'off' ? (homingText[s.homing] ?? s.homing) : s.running ? 'Running' : s.party ? 'Party' : s.moving ? 'Moving' : 'Idle',
  )
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <h2 class="card-title text-base">Status</h2>
    {#if s}
      <div class="stats stats-vertical sm:stats-horizontal bg-base-100">
        <div class="stat px-4 py-2">
          <div class="stat-title">Position</div>
          <div class="stat-value text-2xl tabular-nums">{s.pos.toFixed(1)} <span class="text-sm font-normal">mm</span></div>
        </div>
        <div class="stat px-4 py-2">
          <div class="stat-title">State</div>
          <div class="stat-value text-lg {s.homing === 'failed' ? 'text-error' : ''}">{state}</div>
        </div>
      </div>
      <div class="flex flex-wrap gap-2">
        <span class="badge {s.homed ? 'badge-success' : 'badge-warning'}">{s.homed ? 'Homed' : 'Not homed'}</span>
        <span class="badge {s.endstop ? 'badge-error' : 'badge-ghost'}">End stop {s.endstop ? 'triggered' : 'clear'}</span>
        <span class="badge badge-ghost">{s.ap ? 'Access point' : 'Wi-Fi'} {s.ip}</span>
      </div>
    {:else}
      <p class="opacity-60">Waiting for the board...</p>
    {/if}
  </div>
</div>
