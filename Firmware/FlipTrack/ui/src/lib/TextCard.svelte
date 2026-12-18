<script lang="ts">
  import { device } from './device.svelte'

  let message = $state('FLIPTRACK')
  let align = $state('left')
  let row = $state(2)
  let invert = $state(false)

  // Start from the alignment and row the board has saved, once, then let the drop-downs here take over.
  let seeded = false
  $effect(() => {
    const cfg = device.status?.cfg
    if (cfg && !seeded) {
      seeded = true
      align = cfg.textAlign
      row = cfg.textRow
    }
  })

  const online = $derived(device.connected && device.status !== null)
  const ready = $derived(online && message.trim().length > 0)

  // The alignment and row are sent first, so the board lays the message out with them.
  function layout() {
    device.send(`textalign ${align}`)
    device.send(`textrow ${row}`)
    device.send(`textinvert ${invert ? 'on' : 'off'}`)
  }
  function preview() {
    layout()
    device.send(`text ${message}`)
  }
  function print() {
    layout()
    device.send(`print ${message}`)
  }
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <h2 class="card-title text-base">Text</h2>
    <input
      class="input input-bordered w-full font-mono uppercase"
      type="text"
      maxlength="60"
      placeholder="Message"
      bind:value={message}
      onkeydown={(e) => {
        if (e.key === 'Enter' && ready) preview()
      }}
    />
    <p class="text-xs opacity-60">A-Z 0-9 space . , ! ? - : '  Letters are 7 rows tall and up to 4 columns wide.</p>

    <div class="flex flex-wrap items-end gap-2">
      <label class="form-control">
        <span class="label-text text-xs opacity-70">Align</span>
        <select class="select select-sm select-bordered" bind:value={align}>
          <option value="left">Left</option>
          <option value="center">Centre</option>
          <option value="right">Right</option>
        </select>
      </label>
      <label class="form-control">
        <span class="label-text text-xs opacity-70">Top row</span>
        <select class="select select-sm select-bordered" bind:value={row}>
          <option value={1}>1</option>
          <option value={2}>2 (centred)</option>
          <option value={3}>3</option>
        </select>
      </label>
      <label class="label cursor-pointer gap-2" title="Light the whole display and leave the letters unlit">
        <input class="checkbox checkbox-sm" type="checkbox" bind:checked={invert} />
        <span class="label-text">Invert</span>
      </label>
      <button class="btn btn-sm btn-outline ml-auto" disabled={!ready} onclick={preview}>Preview</button>
      <button class="btn btn-sm btn-secondary" disabled={!ready} onclick={print}>Print</button>
    </div>
  </div>
</div>
