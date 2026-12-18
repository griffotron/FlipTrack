<script lang="ts">
  import { tick } from 'svelte'
  import { device } from './device.svelte'

  let command = $state('')
  let box: HTMLElement | undefined = $state()
  const history: string[] = []
  let historyPos = -1

  // Keep the newest line in view, unless you have scrolled up to read something.
  $effect(() => {
    device.log.length
    const el = box
    if (!el) return
    const nearBottom = el.scrollHeight - el.scrollTop - el.clientHeight < 60
    if (nearBottom) tick().then(() => (el.scrollTop = el.scrollHeight))
  })

  function submit() {
    const c = command.trim()
    if (!c) return
    device.send(c)
    if (history[history.length - 1] !== c) history.push(c)
    historyPos = -1
    command = ''
  }

  function onkey(e: KeyboardEvent) {
    if (e.key === 'Enter') submit()
    else if (e.key === 'ArrowUp' && history.length) {
      historyPos = historyPos < 0 ? history.length - 1 : Math.max(0, historyPos - 1)
      command = history[historyPos]
      e.preventDefault()
    } else if (e.key === 'ArrowDown' && historyPos >= 0) {
      historyPos++
      command = historyPos >= history.length ? '' : history[historyPos]
      if (historyPos >= history.length) historyPos = -1
      e.preventDefault()
    }
  }
</script>

<details
  class="collapse collapse-arrow rounded-box bg-base-200 shadow"
  ontoggle={(e) => {
    // The log was not being followed while it was hidden, so show the newest lines when it opens.
    if (e.currentTarget.open) tick().then(() => box && (box.scrollTop = box.scrollHeight))
  }}
>
  <summary class="collapse-title text-base font-semibold">Console</summary>
  <div class="collapse-content flex flex-col gap-2">
    <button class="btn btn-xs btn-ghost self-end" onclick={() => device.clearLog()}>Clear</button>
    <pre bind:this={box} class="bg-base-300 h-72 overflow-auto rounded p-2 font-mono text-xs leading-snug whitespace-pre-wrap">{device.log.join('\n')}</pre>
    <div class="join w-full">
      <input
        class="input input-sm input-bordered join-item w-full font-mono"
        type="text"
        placeholder="Type a command, e.g. help, status, jog 10"
        disabled={!device.connected}
        bind:value={command}
        onkeydown={onkey}
      />
      <button class="btn btn-sm btn-primary join-item" disabled={!device.connected} onclick={submit}>Send</button>
    </div>
  </div>
</details>
