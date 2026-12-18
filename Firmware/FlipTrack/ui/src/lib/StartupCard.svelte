<script lang="ts">
  import { device } from './device.svelte'

  const online = $derived(device.connected && device.status !== null)
  const startup = $derived(device.status?.startup)
  const cols = $derived(device.status?.cfg.cols ?? 0)

  // The message box starts from what the board has saved, once; after that it is the user's to edit until it is applied.
  let message = $state('')
  let seeded = false
  $effect(() => {
    if (startup && !seeded) {
      seeded = true
      message = startup.text
    }
  })

  const STEPS = [
    { id: 'test', label: 'Print test pattern', hint: 'Diagonal stripes' },
    { id: 'message', label: 'Print message', hint: 'Centred' },
    { id: 'clock', label: 'Display clock', hint: 'What the Clock card is set to show' },
  ] as const

  function toggle(id: (typeof STEPS)[number]['id']) {
    if (startup) device.send(`startup ${id} ${startup[id] ? 'off' : 'on'}`)
  }

  function applyMessage() {
    const text = message.trim()
    if (text && text !== startup?.text) device.send(`startuptext ${text}`)
  }

  const messageSaved = $derived(!!startup && message.trim().toUpperCase() === startup.text)
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <div class="flex items-center gap-2">
      <h2 class="card-title text-base">Startup</h2>
      {#if startup?.running}
        <span class="badge badge-warning">Running</span>
      {:else if startup && !startup.activated}
        <span class="badge badge-info">Waiting for the button</span>
      {/if}
    </div>

    <p class="text-xs opacity-70">
      After power-up the button's LED flashes. Pressing the button runs these steps, in this order. Holding it for 3 seconds restarts the board.
    </p>

    <div class="flex flex-col gap-2">
      {#each STEPS as s}
        <label class="flex cursor-pointer items-center gap-3">
          <input class="toggle toggle-sm toggle-primary" type="checkbox" checked={!!startup?.[s.id]} disabled={!online} onchange={() => toggle(s.id)} />
          <span class="label-text">{s.label}</span>
          <span class="text-xs opacity-60">{s.hint}</span>
        </label>
      {/each}
    </div>

    <label class="form-control">
      <span class="label-text text-xs opacity-70">Message</span>
      <input
        class="input input-sm input-bordered w-full font-mono uppercase"
        type="text"
        maxlength="31"
        placeholder="FLIPTRACK"
        disabled={!online}
        bind:value={message}
        onchange={applyMessage}
        onkeydown={(e) => {
          if (e.key === 'Enter') applyMessage()
        }}
      />
    </label>
    <p class="text-xs opacity-60">
      A-Z 0-9 space . , ! ? - : '  Up to 31 characters; the display is {cols} columns wide.
      {#if message.trim() && !messageSaved}Press Enter or click away to save the message.{/if}
    </p>

    <p class="text-xs opacity-60">
      The clock starts 5 seconds after the last print has finished (or as soon as the time is known, if that is later). It uses the
      parts, date format and alignment set in the Clock card and Settings.
    </p>

    <div class="flex flex-wrap gap-2">
      <button class="btn btn-sm btn-secondary" disabled={!online || startup?.running} onclick={() => device.send('startup')}>Run startup now</button>
    </div>
  </div>
</div>
