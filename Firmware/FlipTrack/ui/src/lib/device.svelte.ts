import type { BoardMessage, PatternMsg, SongInfo, Status } from './types'

const MAX_LOG_LINES = 300

// The connection to the board. A single shared instance: components read its fields (they are reactive) and call send().
class Device {
  connected = $state(false)
  status = $state<Status | null>(null)
  pattern = $state<PatternMsg | null>(null)
  songs = $state<SongInfo[]>([])
  log = $state<string[]>([])

  private ws: WebSocket | null = null
  private retry: ReturnType<typeof setTimeout> | undefined

  connect() {
    clearTimeout(this.retry)
    const proto = location.protocol === 'https:' ? 'wss' : 'ws'
    const ws = new WebSocket(`${proto}://${location.host}/ws`)
    this.ws = ws

    ws.onopen = () => {
      this.connected = true
    }
    ws.onclose = () => {
      this.connected = false
      this.status = null
      this.ws = null
      this.retry = setTimeout(() => this.connect(), 1500)
    }
    ws.onerror = () => ws.close()
    ws.onmessage = (ev) => {
      let msg: BoardMessage
      try {
        msg = JSON.parse(ev.data)
      } catch {
        return
      }
      if (msg.t === 'status') this.status = msg
      else if (msg.t === 'pattern') this.pattern = msg
      else if (msg.t === 'songs') this.songs = msg.d
      else if (msg.t === 'log') this.addLog(msg.m)
    }
  }

  // Sends one console command, exactly as if typed into the serial monitor.
  send(command: string) {
    if (this.ws?.readyState === WebSocket.OPEN) this.ws.send(command)
  }

  addLog(text: string) {
    const lines = text.replace(/\r/g, '').split('\n')
    if (lines[lines.length - 1] === '') lines.pop()
    this.log.push(...lines)
    if (this.log.length > MAX_LOG_LINES) this.log.splice(0, this.log.length - MAX_LOG_LINES)
  }

  clearLog() {
    this.log = []
  }
}

export const device = new Device()
