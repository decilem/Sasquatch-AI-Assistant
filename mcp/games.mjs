import {lookup as sasquatchLookup, lang} from '../guide.mjs'

const GAMES = {
  sneaky_sasquatch: {
    id: 'sneaky_sasquatch',
    name_zh: '捣蛋大脚怪',
    name_en: 'Sneaky Sasquatch',
    aliases: ['大脚怪', '捣蛋大脚怪', 'sasquatch', 'sneaky sasquatch', 'sneakysasquatch'],
    lookup(query) {
      const q = normalizeQuestion(query)
      if (!q) {
        return {
          hit: false,
          fixed: false,
          language: lang(query || ''),
          answer_hint: '请先问清楚孩子具体卡在哪个任务或想找什么东西。',
        }
      }
      const hit = sasquatchLookup(q)
      const language = lang(q)
      if (!hit) {
        return {
          hit: false,
          fixed: false,
          language,
          query: q,
          answer_hint:
            language === 'zh'
              ? '本地攻略库未命中。不要编造具体地点、价格或步骤，请让孩子读出任务卡上的几个英文或中文关键词。'
              : 'Not found in local guide. Do not guess locations, prices, or steps. Ask the child for a few keywords from the task card.',
        }
      }
      if (hit.fixed) {
        return {
          hit: true,
          fixed: true,
          language,
          title: hit.t || hit.source || '',
          exact_answer: hit[language],
          instruction:
            language === 'zh'
              ? '这是已核实的精确攻略答案，请直接用七岁孩子听得懂的简短中文复述核心步骤和地点，不要编造额外细节，不超过80字。'
              : 'This is a verified exact answer. Keep it simple for a 7-year-old, under 35 words, without adding extra guesses.',
        }
      }
      return {
        hit: true,
        fixed: false,
        language,
        title: hit.t || hit.source || '',
        summary: hit[language] || '',
        context: (hit.context || hit[language] || '').slice(0, 1400),
        instruction:
          language === 'zh'
            ? '仅根据上述资料用七岁孩子听得懂的简体中文回答，一次给一两个具体步骤，保留关键地点和方向，最多80字，不剧透、不编造。'
            : 'Answer only from the reference above in simple English for a 7-year-old, under 35 words, 1-2 concrete steps, no spoilers or guessing.',
      }
    },
  },
}

function normalizeQuestion(text) {
  const q = String(text || '').trim()
  if (!q) return ''
  if (/^(?:竞选|广告牌|竞选总部|总部|租广告牌|游戏里广告牌)(?:的)?电话(?:号码)?(?:是多少|多少|是什么)?[?？]?$/.test(q)) {
    return '竞选广告号码'
  }
  if (q.length > 180 || /\d{6}|@|https?:|身份证|密码|验证码|住址/.test(q)) {
    return ''
  }
  return q
}

export function listGames() {
  return Object.values(GAMES).map(({id, name_zh, name_en, aliases}) => ({
    id,
    name_zh,
    name_en,
    aliases,
  }))
}

export function resolveGame(gameInput) {
  const raw = String(gameInput || '').trim().toLowerCase()
  if (!raw) return GAMES.sneaky_sasquatch
  if (GAMES[raw]) return GAMES[raw]
  for (const g of Object.values(GAMES)) {
    if (g.aliases.some(a => raw.includes(a.toLowerCase()) || a.toLowerCase().includes(raw))) {
      return g
    }
  }
  return null
}

export function queryGameGuide({game = 'sneaky_sasquatch', query = ''} = {}) {
  const target = resolveGame(game)
  if (!target) {
    return {
      ok: false,
      error: `暂未收录游戏 "${game}" 的本地攻略库。当前支持：${listGames().map(g => `${g.name_zh}(${g.id})`).join('、')}。`,
      supported_games: listGames().map(g => g.id),
    }
  }
  return {
    ok: true,
    game: target.id,
    game_name: target.name_zh,
    ...target.lookup(query),
  }
}
