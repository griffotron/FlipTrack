<script lang="ts">
  // A number box for a board setting. The board reports its values several times a second, so while you are typing the
  // box must not be overwritten: it follows the board only when it does not have focus. Enter or leaving the box applies.
  interface Props {
    label: string
    value: number | undefined
    unit?: string
    step?: number
    min?: number
    max?: number
    decimals?: number    // places shown (default 3)
    disabled?: boolean
    onapply: (value: number) => void
  }
  let { label, value, unit = '', step = 1, min, max, decimals = 3, disabled = false, onapply }: Props = $props()

  const rounded = (v: number) => Math.round(v * 10 ** decimals) / 10 ** decimals

  let text = $state('')
  let focused = $state(false)

  $effect(() => {
    if (!focused && value !== undefined) text = String(rounded(value))
  })

  // Only a value that differs from what the box showed is sent, so tabbing through a box changes nothing.
  function apply() {
    const v = parseFloat(text)
    if (Number.isFinite(v) && (value === undefined || v !== rounded(value))) onapply(v)
  }
</script>

<label class="form-control">
  <span class="label-text text-xs opacity-70">{label}{unit ? ` (${unit})` : ''}</span>
  <input
    class="input input-sm input-bordered w-full"
    type="number"
    {step}
    {min}
    {max}
    {disabled}
    value={text}
    oninput={(e) => (text = e.currentTarget.value)}
    onfocus={() => (focused = true)}
    onblur={() => {
      focused = false
      apply()
    }}
    onkeydown={(e) => {
      if (e.key === 'Enter') e.currentTarget.blur()
    }}
  />
</label>
