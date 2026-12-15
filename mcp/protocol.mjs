import {listGames, queryGameGuide} from './games.mjs'

const SERVER_INFO = {
  name: 'game-guide-mcp',
  version: '1.0.0',
}

const PROTOCOL_VERSION = '2024-11-05'

export function getToolsDefinition() {
  const gameIds = listGames().map(g => g.id)
  const gameLabels = listGames().map(g => `${g.name_zh}/${g.name_en} (${g.id})`).join('、')
  return [
    {
      name: 'lookup_game_guide',
      description:
        `查询本地游戏攻略知识库。当用户询问游戏任务、地点、拍照、竞选、路牌、物品或玩法时必须调用此工具，避免凭空编造。当前已收录游戏：${gameLabels}。`,
      inputSchema: {
        type: 'object',
        properties: {
          game: {
            type: 'string',
            enum: gameIds,
            default: 'sneaky_sasquatch',
            description: '游戏标识，默认 sneaky_sasquatch（捣蛋大脚怪）',
          },
          query: {
            type: 'string',
            description: '用户关于该游戏的问题、任务名或关键词（支持中英文，如 "Hole in a Fence"、"广告牌电话"、"第四章握手几次"）',
          },
        },
        required: ['query'],
      },
    },
    {
      name: 'list_supported_games',
      description: '列出当前本地攻略库支持的所有游戏列表。',
      inputSchema: {
        type: 'object',
        properties: {},
      },
    },
  ]
}

export function handleJsonRpc(msg) {
  if (!msg || typeof msg !== 'object') return null
  const {id, method, params} = msg

  // Notifications have no id and expect no response
  if (id === undefined || id === null) {
    return null
  }

  try {
    if (method === 'initialize') {
      return {
        jsonrpc: '2.0',
        id,
        result: {
          protocolVersion: params?.protocolVersion || PROTOCOL_VERSION,
          capabilities: {
            tools: {listChanged: false},
          },
          serverInfo: SERVER_INFO,
        },
      }
    }

    if (method === 'ping') {
      return {jsonrpc: '2.0', id, result: {}}
    }

    if (method === 'tools/list') {
      return {
        jsonrpc: '2.0',
        id,
        result: {
          tools: getToolsDefinition(),
        },
      }
    }

    if (method === 'tools/call') {
      const name = params?.name
      const args = params?.arguments || {}
      let payload
      if (name === 'lookup_game_guide') {
        payload = queryGameGuide(args)
      } else if (name === 'list_supported_games') {
        payload = {ok: true, games: listGames()}
      } else {
        return {
          jsonrpc: '2.0',
          id,
          error: {code: -32601, message: `Unknown tool: ${name}`},
        }
      }
      return {
        jsonrpc: '2.0',
        id,
        result: {
          content: [
            {
              type: 'text',
              text: JSON.stringify(payload, null, 0),
            },
          ],
          isError: false,
        },
      }
    }

    return {
      jsonrpc: '2.0',
      id,
      error: {code: -32601, message: `Method not found: ${method}`},
    }
  } catch (err) {
    return {
      jsonrpc: '2.0',
      id,
      error: {code: -32603, message: String(err?.message || err)},
    }
  }
}
