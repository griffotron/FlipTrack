<script lang="ts">
  import NumberField from './NumberField.svelte'
  import TimezoneField from './TimezoneField.svelte'
  import { DATE_FORMATS } from './dateFormats'
  import { device } from './device.svelte'
  import type { Config } from './types'

  // Each field edits one setting by sending the same command you would type into the serial console.
  type NumberKey = { [K in keyof Config]: Config[K] extends number ? K : never }[keyof Config]
  interface Field {
    key: NumberKey
    command: string | ((value: number, cfg: Config) => string)   // the console command to send, given the new value
    label: string
    unit?: string
    step?: number
    min?: number
  }

  // A setting with a fixed set of values, shown as a drop-down. Each option is the console command that selects it.
  interface Choice {
    label: string
    current: (cfg: Config) => string
    options: { value: string; label: string; command: string }[]
  }

  const groups: { title: string; fields: Field[] }[] = [
    {
      title: 'Carriage',
      fields: [
        { key: 'speed', command: 'speed', label: 'Run speed', unit: 'mm/s', step: 1, min: 1 },
        { key: 'accel', command: 'accel', label: 'Acceleration', unit: 'mm/s²', step: 50, min: 0 },
        { key: 'startSpeed', command: 'startspeed', label: 'Start speed', unit: 'mm/s', step: 1, min: 1 },
        { key: 'spmm', command: 'spmm', label: 'Steps per mm', unit: 'full steps', step: 0.01, min: 0.01 },
      ],
    },
    {
      title: 'Display',
      fields: [
        { key: 'cols', command: 'cols', label: 'Columns', step: 1, min: 1 },
        { key: 'pitch', command: 'pitch', label: 'Pitch', unit: 'mm', step: 0.5, min: 0.1 },
        { key: 'leftOffset', command: 'leftoffset', label: 'Left dead zone', unit: 'mm', step: 1, min: 0 },
        { key: 'rightOffset', command: 'rightoffset', label: 'Right dead zone', unit: 'mm', step: 1, min: 0 },
      ],
    },
    {
      title: 'Solenoids',
      fields: [
        { key: 'scale', command: 'scale', label: 'Pulse scale', unit: '%', step: 5, min: 1 },
        { key: 'duty', command: 'duty', label: 'PWM duty', unit: '%', step: 5, min: 10 },
        { key: 'maxPulse', command: 'maxpulse', label: 'Max pulse', unit: 'ms', step: 50, min: 1 },
      ],
    },
    {
      title: 'Homing and wipe',
      fields: [
        { key: 'homeSpeed', command: 'homespeed', label: 'Homing speed', unit: 'mm/s', step: 1, min: 1 },
        { key: 'homePos', command: 'homepos', label: 'Homed position', unit: 'mm', step: 1 },
        { key: 'wipeSpeed', command: 'wipespeed', label: 'Wipe speed', unit: 'mm/s', step: 5, min: 1 },
        { key: 'wiperOffset', command: 'wiperoffset', label: 'Wiper offset', unit: 'mm', step: 0.5, min: 0 },
        { key: 'wipeMargin', command: 'wipemargin', label: 'Extra wipe columns', step: 1, min: 0 },
      ],
    },
  ]

  // Everything else that is kept in flash. Collapsed by default: these rarely need touching once the machine works.
  const advancedGroups: { title: string; fields: Field[]; choices: Choice[] }[] = [
    {
      title: 'Carriage',
      fields: [
        { key: 'origin', command: 'origin', label: 'Column 1 position', unit: 'mm', step: 1 },
        { key: 'spr', command: 'spr', label: 'Steps per rev', unit: 'full steps', step: 1, min: 1 },
        { key: 'maxRate', command: 'maxrate', label: 'Max step rate', unit: 'pulses/s', step: 500, min: 100 },
      ],
      choices: [
        {
          label: 'Direction',
          current: (c) => (c.dirInverted ? 'reverse' : 'normal'),
          options: [
            { value: 'normal', label: 'Normal', command: 'dir normal' },
            { value: 'reverse', label: 'Reversed', command: 'dir reverse' },
          ],
        },
      ],
    },
    {
      title: 'Motor driver',
      fields: [
        { key: 'runCurrent', command: (v, c) => `current ${v} ${c.holdPct}`, label: 'Run current', unit: 'mA RMS', step: 50, min: 50 },
        { key: 'holdPct', command: (v, c) => `current ${c.runCurrent} ${v}`, label: 'Hold current', unit: '% of run', step: 5, min: 0 },
      ],
      choices: [
        {
          label: 'Microsteps',
          current: (c) => String(c.microsteps),
          options: [1, 2, 4, 8, 16, 32, 64, 128, 256].map((n) => ({ value: String(n), label: String(n), command: `micro ${n}` })),
        },
        {
          label: 'Chopper mode',
          current: (c) => (c.stealth ? 'stealth' : 'spread'),
          options: [
            { value: 'stealth', label: 'stealthChop (quiet)', command: 'mode stealth' },
            { value: 'spread', label: 'spreadCycle (torque)', command: 'mode spread' },
          ],
        },
        {
          label: 'Coils when idle',
          current: (c) => (c.holdIdle ? 'on' : 'off'),
          options: [
            { value: 'off', label: 'Released', command: 'hold off' },
            { value: 'on', label: 'Held', command: 'hold on' },
          ],
        },
      ],
    },
    {
      title: 'Solenoids',
      fields: [
        { key: 'pwmFreq', command: 'pwmfreq', label: 'PWM frequency', unit: 'Hz', step: 1000, min: 1000 },
        { key: 'tapMs', command: 'tap', label: 'Party tap length', unit: 'ms', step: 5, min: 1 },
      ],
      choices: [],
    },
    {
      title: 'Text',
      fields: [],
      choices: [
        {
          label: 'Top row',
          current: (c) => String(c.textRow),
          options: [1, 2, 3].map((n) => ({ value: String(n), label: String(n), command: `textrow ${n}` })),
        },
        {
          label: 'Alignment',
          current: (c) => c.textAlign,
          options: [
            { value: 'left', label: 'Left', command: 'textalign left' },
            { value: 'center', label: 'Centre', command: 'textalign center' },
            { value: 'right', label: 'Right', command: 'textalign right' },
          ],
        },
      ],
    },
    {
      title: 'End stop',
      fields: [],
      choices: [
        {
          label: 'Triggers when pin is',
          current: (c) => (c.esHigh ? 'high' : 'low'),
          options: [
            { value: 'high', label: 'High', command: 'endstop high' },
            { value: 'low', label: 'Low', command: 'endstop low' },
          ],
        },
        {
          label: 'Pin resistor',
          current: (c) => c.esPull,
          options: [
            { value: 'pullup', label: 'Pull-up', command: 'endstop pullup' },
            { value: 'pulldown', label: 'Pull-down', command: 'endstop pulldown' },
            { value: 'nopull', label: 'None', command: 'endstop nopull' },
          ],
        },
        {
          label: 'Detection',
          current: (c) => (c.esAnalog ? 'analog' : 'digital'),
          options: [
            { value: 'digital', label: 'Digital input', command: 'endstop digital' },
            { value: 'analog', label: 'Pin voltage', command: 'endstop analog' },
          ],
        },
      ],
    },
  ]

  const today = new Date()   // the date format examples are shown for today
  const cfg = $derived(device.status?.cfg)
  const online = $derived(device.connected && cfg !== undefined)

  function apply(f: Field, v: number) {
    if (!cfg) return
    device.send(typeof f.command === 'function' ? f.command(v, cfg) : `${f.command} ${v}`)
  }

  function resetToDefaults() {
    if (confirm('Erase all saved settings and restart the board with the built-in defaults?')) device.send('factoryreset')
  }
</script>

<div class="card bg-base-200 shadow">
  <div class="card-body gap-3 p-4">
    <div class="flex flex-wrap items-center gap-2">
      <h2 class="card-title text-base">Settings</h2>
      {#if device.status}
        <span class="badge {device.status.saved ? 'badge-ghost' : 'badge-warning'}">
          {device.status.saved ? 'Saved' : 'Saving...'}
        </span>
      {/if}
      <div class="ml-auto flex gap-2">
        <button class="btn btn-xs btn-outline" disabled={!online || device.status?.saved} onclick={() => device.send('save')}>Save now</button>
        <button class="btn btn-xs btn-outline btn-error" disabled={!online} onclick={resetToDefaults}>Reset to defaults</button>
      </div>
    </div>
    {#each groups as g}
      <div>
        <h3 class="mb-1 text-xs font-semibold uppercase tracking-wide opacity-60">{g.title}</h3>
        <div class="grid grid-cols-2 gap-2 sm:grid-cols-4">
          {#each g.fields as f}
            <NumberField
              label={f.label}
              unit={f.unit}
              step={f.step}
              min={f.min}
              value={cfg?.[f.key]}
              disabled={!online}
              onapply={(v) => apply(f, v)}
            />
          {/each}
        </div>
      </div>
    {/each}
    <div>
      <h3 class="mb-1 text-xs font-semibold uppercase tracking-wide opacity-60">Time and temperature</h3>
      <div class="flex flex-wrap items-end gap-2">
        <TimezoneField />
        <label class="form-control">
          <span class="label-text text-xs opacity-70">Date format</span>
          <select
            class="select select-sm select-bordered"
            disabled={!online}
            value={String(cfg?.dateFormat ?? 0)}
            onchange={(e) => device.send(`datefmt ${e.currentTarget.value}`)}
          >
            {#each DATE_FORMATS as f, i}
              <option value={String(i)}>{f.example(today)} - {f.description}</option>
            {/each}
          </select>
        </label>
        <label class="form-control">
          <span class="label-text text-xs opacity-70">Temperature unit</span>
          <select
            class="select select-sm select-bordered"
            disabled={!online}
            value={cfg?.tempUnit ?? 'C'}
            onchange={(e) => device.send(`tempunit ${e.currentTarget.value}`)}
          >
            <option value="C">Celsius (°C)</option>
            <option value="F">Fahrenheit (°F)</option>
          </select>
        </label>
        <div class="w-32">
          <NumberField
            label="Latitude"
            unit="°"
            step={0.01}
            min={-90}
            max={90}
            decimals={4}
            value={cfg?.latitude}
            disabled={!online}
            onapply={(v) => device.send(`lat ${v}`)}
          />
        </div>
        <div class="w-32">
          <NumberField
            label="Longitude"
            unit="°"
            step={0.01}
            min={-180}
            max={180}
            decimals={4}
            value={cfg?.longitude}
            disabled={!online}
            onapply={(v) => device.send(`lon ${v}`)}
          />
        </div>
      </div>
      <p class="mt-1 text-xs opacity-60">
        The temperature is the current outside reading for the latitude and longitude, from Open-Meteo. Positive latitude is north, positive
        longitude is east (London is 51.5, -0.13).
      </p>
    </div>
    <div>
      <h3 class="mb-1 text-xs font-semibold uppercase tracking-wide opacity-60">Button</h3>
      <label class="form-control max-w-xs">
        <span class="label-text text-xs opacity-70">Button LED, once the startup sequence is over</span>
        <select
          class="select select-sm select-bordered"
          disabled={!online}
          value={cfg?.buttonLed ?? 'printing'}
          onchange={(e) => device.send(`btnled ${e.currentTarget.value}`)}
        >
          <option value="on">On</option>
          <option value="off">Off</option>
          <option value="printing">On when printing</option>
        </select>
      </label>
      <p class="mt-1 text-xs opacity-60">
        Before the button is first pressed the LED flashes. "On when printing" lights it just before a print starts and switches it off
        when the print has finished.
      </p>
    </div>
    <details class="collapse collapse-arrow rounded-box bg-base-100">
      <summary class="collapse-title min-h-0 py-2 text-sm font-semibold">Advanced settings</summary>
      <div class="collapse-content flex flex-col gap-3">
        {#each advancedGroups as g}
          <div>
            <h3 class="mb-1 text-xs font-semibold uppercase tracking-wide opacity-60">{g.title}</h3>
            <div class="grid grid-cols-2 gap-2 sm:grid-cols-4">
              {#each g.fields as f}
                <NumberField
                  label={f.label}
                  unit={f.unit}
                  step={f.step}
                  min={f.min}
                  value={cfg?.[f.key]}
                  disabled={!online}
                  onapply={(v) => apply(f, v)}
                />
              {/each}
              {#each g.choices as c}
                <label class="form-control">
                  <span class="label-text text-xs opacity-70">{c.label}</span>
                  <select
                    class="select select-sm select-bordered w-full"
                    disabled={!online}
                    value={cfg ? c.current(cfg) : ''}
                    onchange={(e) => {
                      const o = c.options.find((o) => o.value === e.currentTarget.value)
                      if (o) device.send(o.command)
                    }}
                  >
                    {#each c.options as o}
                      <option value={o.value}>{o.label}</option>
                    {/each}
                  </select>
                </label>
              {/each}
            </div>
          </div>
        {/each}
        <p class="text-xs opacity-60">
          Changing steps per rev, direction or the end stop settings can leave the carriage's position wrong, so home it again afterwards.
          Microsteps and PWM frequency are refused while the carriage is busy.
        </p>
      </div>
    </details>
    {#if cfg?.pulseClipped}
      <div class="alert alert-warning py-2 text-sm">
        Solenoid pulses are capped at {cfg.maxPulse} ms, shorter than the time a block takes to pass at this speed. Raise Max pulse, or run faster.
      </div>
    {/if}
    {#if cfg}
      <p class="text-xs opacity-60">
        Solenoid on-time {cfg.pulseMs.toFixed(0)} ms per block.
        Run travel {cfg.travel.toFixed(1)} mm, column 1 at {cfg.origin.toFixed(1)} mm, {cfg.microsteps} microsteps.
        Changes are saved to the board automatically a couple of seconds after the last edit, once the carriage is idle.
      </p>
    {/if}
  </div>
</div>
