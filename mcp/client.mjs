import {readFileSync, existsSync} from 'node:fs'
import {handleJsonRpc} from './protocol.mjs'

function loadEndpoint() {
  if (process.env.XIAOZHI_MCP_ENDPOINT) {
    return process.env.XIAOZHI_MCP_ENDPOINT.trim()
  }
  const keyFile = process.env.XIAOZHI_MCP_ENDPOINT_FILE || '/keys/xiaozhi_mcp_endpoint'
  if (existsSync(keyFile)) {
    return readFileSync(keyFile, 'utf8').trim()
  }
  return ''
}

function log(event, detail = '') {
  const ts = new Date().toISOString()
  console.log(detail ? `[${ts}] ${event} ${detail}` : `[${ts}] ${event}`)
}

async function connectLoop() {
  let backoffMs = 2000
  const maxBackoffMs = 60000

  while (true) {
    const endpoint = loadEndpoint()
    if (!endpoint) {
      log('WAITING_FOR_ENDPOINT', 'Set XIAOZHI_MCP_ENDPOINT or mount /keys/xiaozhi_mcp_endpoint')
      await new Promise(r => setTimeout(r, 10000))
      continue
    }

    if (!/^wss?:\/\//i.test(endpoint)) {
      log('INVALID_ENDPOINT', 'Endpoint must start with ws:// or wss://')
      await new Promise(r => setTimeout(r, 30000))
      continue
    }

    await new Promise(resolve => {
      log('CONNECTING', 'Connecting to XiaoZhi MCP endpoint...')
      const ws = new WebSocket(endpoint)
      let pingTimer = null
      let settled = false

      const finish = reason => {
        if (settled) return
        settled = true
        if (pingTimer) clearInterval(pingTimer)
        log('DISCONNECTED', reason)
        resolve()
      }

      ws.addEventListener('open', () => {
        backoffMs = 2000
        log('CONNECTED', 'MCP bridge online')
        // Keep-alive check: Node 22 WebSocket handles protocol pings automatically,
        // and we guard against silent half-open sockets by checking readyState.
        pingTimer = setInterval(() => {
          if (ws.readyState !== WebSocket.OPEN) {
            try { ws.close() } catch {}
          }
        }, 30000)
      })

      ws.addEventListener('message', event => {
        try {
          const raw = typeof event.data === 'string' ? event.data : Buffer.from(event.data).toString('utf8')
          const msg = JSON.parse(raw)
          const resp = handleJsonRpc(msg)
          if (resp && ws.readyState === WebSocket.OPEN) {
            ws.send(JSON.stringify(resp))
            if (msg.method === 'tools/call') {
              log('TOOL_CALL', `${msg.params?.name || ''} ok`)
            }
          }
        } catch (err) {
          log('MESSAGE_ERROR', String(err?.message || err))
        }
      })

      ws.addEventListener('error', err => {
        log('WS_ERROR', String(err?.message || 'socket error'))
      })

      ws.addEventListener('close', ev => {
        finish(`code=${ev.code} reason=${ev.reason || 'none'}`)
      })
    })

    log('RECONNECT_WAIT', `${backoffMs}ms`)
    await new Promise(r => setTimeout(r, backoffMs))
    backoffMs = Math.min(backoffMs * 2, maxBackoffMs)
  }
}

connectLoop().catch(err => {
  log('FATAL', String(err?.message || err))
  process.exitCode = 1
})
