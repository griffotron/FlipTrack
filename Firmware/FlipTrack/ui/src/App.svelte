<script lang="ts">
  import { onMount } from 'svelte'
  import { device } from './lib/device.svelte'
  import StatusCard from './lib/StatusCard.svelte'
  import ControlsCard from './lib/ControlsCard.svelte'
  import TextCard from './lib/TextCard.svelte'
  import TimeCard from './lib/TimeCard.svelte'
  import DrawCard from './lib/DrawCard.svelte'
  import PatternsCard from './lib/PatternsCard.svelte'
  import PartyCard from './lib/PartyCard.svelte'
  import StartupCard from './lib/StartupCard.svelte'
  import PatternCard from './lib/PatternCard.svelte'
  import SettingsCard from './lib/SettingsCard.svelte'
  import ConsoleCard from './lib/ConsoleCard.svelte'

  onMount(() => device.connect())
</script>

<div class="navbar bg-base-200 shadow">
  <span class="px-2 text-xl font-bold">FlipTrack</span>
  <span class="badge ml-auto {device.connected ? 'badge-success' : 'badge-error'}">{device.connected ? 'Connected' : 'Offline'}</span>
</div>

<main class="mx-auto grid max-w-6xl grid-cols-1 gap-4 p-4 lg:grid-cols-2">
  <StatusCard />
  <ControlsCard />
  <div class="lg:col-span-2"><PatternCard /></div>
  <div class="lg:col-span-2"><DrawCard /></div>
  <div class="lg:col-span-2"><PatternsCard /></div>
  <TextCard />
  <TimeCard />
  <PartyCard />
  <StartupCard />
  <div class="lg:col-span-2"><ConsoleCard /></div>
  <div class="lg:col-span-2"><SettingsCard /></div>
</main>
