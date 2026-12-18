<script lang="ts">
  import { device } from './device.svelte'
  import { PATTERNS, render, encodeColumns } from './patterns'

  let selected = $state(0)
  let invert = $state(false)

  const online = $derived(device.connected && device.status !== null)
  const cols = $derived(Math.min(64, device.status?.cfg.cols ?? device.pattern?.cols ?? 40))
  const rows = $derived(device.pattern?.rows ?? 9)
  const masks = $derived(render(PATTERNS[selected], cols, rows, invert))
  const rowList = $derived(Array.from({ length: rows }, (_, r) => r))
  const busy = $derived(
    !!device.status && (device.status.running || device.status.moving || device.status.homing !== 'off' || device.status.time.on || device.status.partyPhase !== 'off'),
  )

  function print() {
    device.send(`draw print ${encodeColumns(masks)}`)
  }
  function send() {
    device.send(`draw ${encodeColumns(masks)}`)
  }
</script>

<details class="collapse collapse-arrow rounded-box bg-base-200 shadow">
  <summary class="collapse-title text-base font-semibold">
    Patterns <span class="text-xs font-normal opacity-60">ready-made designs</span>
  </summary>
  <div class="collapse-content flex flex-col gap-3">

    <div class="flex flex-wrap gap-1">
      {#each PATTERNS as p, i}
        <button class="btn btn-xs {i === selected ? 'btn-primary' : 'btn-outline'}" onclick={() => (selected = i)}>{p.name}</button>
      {/each}
    </div>

    <div class="mx-auto grid w-full gap-[2px] rounded bg-base-300 p-[2px]" style="grid-template-columns: repeat({cols}, minmax(0, 1fr)); max-width: {cols * 30}px">
      {#each rowList as r}
        {#each masks as mask}
          <div class="aspect-square rounded-[2px] {mask & (1 << r) ? 'bg-primary' : 'bg-base-100'}"></div>
        {/each}
      {/each}
    </div>

    <div class="flex flex-wrap items-center gap-2">
      <label class="label cursor-pointer gap-2">
        <input class="checkbox checkbox-sm" type="checkbox" bind:checked={invert} />
        <span class="label-text">Invert</span>
      </label>
      <button class="btn btn-sm btn-outline ml-auto" disabled={!online || busy} onclick={send} title="Load the pattern into the board without printing">Send</button>
      <button class="btn btn-sm btn-secondary" disabled={!online || busy} onclick={print}>Print</button>
    </div>
    {#if busy}
      <p class="text-xs opacity-60">The carriage is busy (or time / party mode is on) - wait for it to finish, or press Stop.</p>
    {/if}
  </div>
</details>
