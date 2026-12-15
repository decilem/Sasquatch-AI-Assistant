import {readFileSync} from 'node:fs'
const norm=s=>s.normalize('NFKC').toLowerCase().replace(/[^a-z0-9\p{Script=Han}]/gu,'')
export const entries=readFileSync(new URL('./guide.tsv',import.meta.url),'utf8').trim().split(/\r?\n/).map(line=>{
 const [source,aliases,zh,en]=line.split('\t')
 if(!en||!zh) throw Error('Invalid guide row')
 return {source,aliases:aliases.split('|').map(norm),zh,en}
})
export function search(q){
 const s=norm(q).replace(/(?:围栏|篱笆|栅栏)(?:上面|上|里)?(?:的|有|有个|一个|的那个|的一个)?(?:洞口|破洞|洞|缺口|窟窿)/g,'围栏洞')
 const results=entries.map(e=>[e,Math.max(0,...e.aliases.filter(a=>s.includes(a)).map(a=>a.length))]).filter(x=>x[1]).sort((a,b)=>b[1]-a[1])
 return results[0]?.[0]
}
export const lang=q=>/[\p{Script=Han}]/u.test(q)?'zh':'en'
const db=JSON.parse(readFileSync(new URL('./wiki.json',import.meta.url),'utf8'))
const contains=(q,a)=>norm(q).includes(norm(a))
function best(rows,q){
 let score=0,answer
 for(const e of rows)for(const a of e.a){
  const t=norm(a)
  if(t.length>score&&contains(q,a)){score=t.length;answer=e}
 }
 return answer
}
const strip=s=>s.replace(/^(第四章|第4章|chapter\s*(4|four))[,，的\s]*/i,'')
export function lookup(q){
 const key=norm(q)
 const photo=db.docs.find(e=>e.level&&[e.t,e.cn,...e.a].some(a=>norm(a).length>=3&&key.includes(norm(a))&&(key===norm(a)||norm(a).length>8||/拍照|摄影|photo/i.test(q))))
 if(photo && !['A hole in a fence','Three fish swimming in water','Someone who is lost','An outhouse near some sand','A dangerous picnic','Some silver ore'].includes(photo.t))return {...photo,en:photo.b.slice(0,195),context:photo.t+' '+photo.b.slice(0,1300)}
 const detail=strip(q)
 const isSign=/(?:插牌|路牌|小牌|竞选牌|竞选标|选举牌|牌子|标牌|告示牌|\bsigns?\b|signposts?)/i.test(q)&&!/广告牌|billboard|摄影|拍照|warning|winding|fish sign|number 300/i.test(q)
 const location=isSign&&best(db.signs,detail)
 const specific=best(db.cards.slice(1),detail)
 const card=location||specific||best(db.cards,q)||(isSign?db.cards[12]:null)
 const base=search(q)
 if(card && !(base && !location && /拍照|摄影|camera club|photo/i.test(q))) return {...card,fixed:true}
 if(base)return {...base,t:base.source}
 const exact=db.docs.find(e=>e.t.toLowerCase()===q.trim().toLowerCase()||e.cn===q.trim())
 if(exact)return {...exact,en:exact.b.slice(0,195),context:exact.t+' '+exact.b.slice(0,1400)}
 let hit,score=0
 for(const e of db.docs){
  for(const a of [e.t,...e.a]){
   const t=norm(a)
   if(t.length<2||!key.includes(t))continue
   if(/^[a-z]+$/.test(t)&&t.length<=5&&new RegExp('[a-z]'+t+'|'+t+'[a-z]').test(q.toLowerCase()))continue
   const w=t.length+(e.level?2:0)+(key===t?25:0)
   if(w>score){score=w;hit=e}
  }
 }
 if(!hit)return
 const words=q.toLowerCase().match(/[a-z]{4,}/g)||[]
 for(const [k,v] of Object.entries({'价格':'cost','多少钱':'coins','位置':'located','哪里':'located','购买':'buy','怎么获得':'obtain','需要':'require','奖励':'reward','怎么用':'use','夜晚':'night'}))if(q.includes(k))words.push(v)
 const parts=hit.b.match(/.{1,750}(?:\s|$)/gu)||[]
 const rank=s=>words.reduce((n,w)=>n+Number(s.toLowerCase().includes(w)),0)
 const extra=parts.slice(1).sort((a,b)=>rank(b)-rank(a))[0]
 const context=hit.t+' '+parts[0]+(extra&&rank(extra)?' '+extra:'')
 return {...hit,context,en:hit.b.split(/(?<=\.) /)[0].slice(0,195)}
}
