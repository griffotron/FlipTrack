<script lang="ts">
  import { device } from './device.svelte'

  const p = $derived(device.pattern)
  const rows = $derived(p ? Array.from({ length: p.rows }, (_, r) => r) : [])
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <h2 class="card-title text-base">Display Preview <span class="text-xs font-normal opacity-60">pixels that will be flipped</span></h2>
    {#if p}
      <div>
        <div class="mx-auto grid w-full gap-px sm:gap-[2px]" style="grid-template-columns: repeat({p.cols}, minmax(0, 1fr)); max-width: {p.cols * 30}px">
          {#each rows as r}
            {#each p.d as mask}
              <div class="aspect-square rounded-[2px] {mask & (1 << r) ? 'bg-primary' : 'bg-base-300'}"></div>
            {/each}
          {/each}
        </div>
      </div>
    {:else}
      <p class="opacity-60">Waiting for the board...</p>
    {/if}
  </div>
</div>
