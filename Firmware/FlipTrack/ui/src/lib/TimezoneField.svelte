<script lang="ts">
  import { device } from './device.svelte'

  // Common zones as POSIX TZ strings, which carry their own daylight saving rules so the board needs no zone database.
  const ZONES: { label: string; tz: string }[] = [
    { label: 'UTC', tz: 'UTC0' },
    { label: 'London, Dublin', tz: 'GMT0BST,M3.5.0/1,M10.5.0' },
    { label: 'Lisbon', tz: 'WET0WEST,M3.5.0/1,M10.5.0/2' },
    { label: 'Paris, Berlin, Madrid, Rome', tz: 'CET-1CEST,M3.5.0,M10.5.0/3' },
    { label: 'Athens, Helsinki, Kyiv', tz: 'EET-2EEST,M3.5.0/3,M10.5.0/4' },
    { label: 'Moscow, Istanbul (UTC+3)', tz: '<+03>-3' },
    { label: 'Dubai (UTC+4)', tz: '<+04>-4' },
    { label: 'Mumbai, Delhi', tz: 'IST-5:30' },
    { label: 'Bangkok (UTC+7)', tz: '<+07>-7' },
    { label: 'Singapore, Shanghai, Perth (UTC+8)', tz: '<+08>-8' },
    { label: 'Tokyo, Seoul', tz: 'JST-9' },
    { label: 'Brisbane', tz: 'AEST-10' },
    { label: 'Sydney, Melbourne', tz: 'AEST-10AEDT,M10.1.0,M4.1.0/3' },
    { label: 'Auckland', tz: 'NZST-12NZDT,M9.5.0,M4.1.0/3' },
    { label: 'Sao Paulo, Buenos Aires (UTC-3)', tz: '<-03>3' },
    { label: 'New York, Toronto', tz: 'EST5EDT,M3.2.0,M11.1.0' },
    { label: 'Chicago', tz: 'CST6CDT,M3.2.0,M11.1.0' },
    { label: 'Denver', tz: 'MST7MDT,M3.2.0,M11.1.0' },
    { label: 'Phoenix', tz: 'MST7' },
    { label: 'Los Angeles, Vancouver', tz: 'PST8PDT,M3.2.0,M11.1.0' },
    { label: 'Anchorage', tz: 'AKST9AKDT,M3.2.0,M11.1.0' },
    { label: 'Honolulu', tz: 'HST10' },
  ]
  const CUSTOM = '__custom__'

  const online = $derived(device.connected && device.status !== null)
  const current = $derived(device.status?.time.tz ?? '')
  const selected = $derived(ZONES.some((z) => z.tz === current) ? current : CUSTOM)

  let custom = $state('')
  let editingCustom = $state(false)
  const showCustom = $derived(editingCustom || selected === CUSTOM)

  $effect(() => {
    if (!editingCustom && selected === CUSTOM) custom = current
  })

  function choose(value: string) {
    if (value === CUSTOM) {
      editingCustom = true
      custom = current
    } else {
      editingCustom = false
      device.send(`tz ${value}`)
    }
  }
  function applyCustom() {
    const v = custom.trim()
    if (v && v !== current) device.send(`tz ${v}`)
    editingCustom = false
  }
</script>

<div class="flex flex-wrap items-end gap-2">
  <label class="form-control">
    <span class="label-text text-xs opacity-70">Time zone</span>
    <select
      class="select select-sm select-bordered"
      disabled={!online}
      value={showCustom ? CUSTOM : selected}
      onchange={(e) => choose(e.currentTarget.value)}
    >
      {#each ZONES as z}
        <option value={z.tz}>{z.label}</option>
      {/each}
      <option value={CUSTOM}>Custom (POSIX string)...</option>
    </select>
  </label>
  {#if showCustom}
    <label class="form-control">
      <span class="label-text text-xs opacity-70">POSIX time zone, no spaces</span>
      <input
        class="input input-sm input-bordered w-64 font-mono"
        type="text"
        disabled={!online}
        bind:value={custom}
        onfocus={() => (editingCustom = true)}
        onblur={applyCustom}
        onkeydown={(e) => {
          if (e.key === 'Enter') e.currentTarget.blur()
        }}
      />
    </label>
  {/if}
</div>
