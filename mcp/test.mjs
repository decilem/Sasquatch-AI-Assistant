import assert from 'node:assert/strict'
import {handleJsonRpc} from './protocol.mjs'

// 1. initialize
const initResp = handleJsonRpc({jsonrpc: '2.0', id: 1, method: 'initialize', params: {protocolVersion: '2024-11-05'}})
assert.equal(initResp.result.serverInfo.name, 'game-guide-mcp')

// 2. tools/list
const listResp = handleJsonRpc({jsonrpc: '2.0', id: 2, method: 'tools/list'})
assert.equal(listResp.result.tools.length, 2)
assert.equal(listResp.result.tools[0].name, 'lookup_game_guide')

// 3. lookup exact fixed card (campaign billboard phone)
const phoneResp = handleJsonRpc({
  jsonrpc: '2.0',
  id: 3,
  method: 'tools/call',
  params: {name: 'lookup_game_guide', arguments: {game: 'sneaky_sasquatch', query: '广告牌电话号码是多少'}},
})
const phoneData = JSON.parse(phoneResp.result.content[0].text)
assert.equal(phoneData.ok, true)
assert.equal(phoneData.fixed, true)
assert.match(phoneData.exact_answer, /八六八三/)

// 4. lookup photo task (Hole in a Fence)
const fenceResp = handleJsonRpc({
  jsonrpc: '2.0',
  id: 4,
  method: 'tools/call',
  params: {name: 'lookup_game_guide', arguments: {game: 'sneaky_sasquatch', query: 'Hole in a Fence 在哪'}},
})
const fenceData = JSON.parse(fenceResp.result.content[0].text)
assert.equal(fenceData.ok, true)
assert.equal(fenceData.hit, true)
assert.match(fenceData.summary, /警察局|警局/)

// 5. lookup English query
const enResp = handleJsonRpc({
  jsonrpc: '2.0',
  id: 5,
  method: 'tools/call',
  params: {name: 'lookup_game_guide', arguments: {query: 'how many handshakes in chapter 4'}},
})
const enData = JSON.parse(enResp.result.content[0].text)
assert.equal(enData.ok, true)
assert.equal(enData.language, 'en')
assert.match(enData.exact_answer, /30/)

// 6. unsupported game graceful fallback
const otherResp = handleJsonRpc({
  jsonrpc: '2.0',
  id: 6,
  method: 'tools/call',
  params: {name: 'lookup_game_guide', arguments: {game: 'zelda', query: '大师剑在哪'}},
})
const otherData = JSON.parse(otherResp.result.content[0].text)
assert.equal(otherData.ok, false)
assert.ok(otherData.supported_games.includes('sneaky_sasquatch'))

console.log('MCP_TESTS_OK')
