import {lookup,lang} from './guide.mjs'
import fs from 'node:fs'
import assert from 'node:assert/strict'
const src=fs.readFileSync('Sasquatch.html','utf8').split('<script>')[1].split('</script>')[0]
new Function(src)
const groups=new Function('document',src.split('let mode')[0]+'return groups')({querySelector:()=>null})
console.log(groups.map(a=>a.length))
assert.equal(groups[1].length,15)
for(const [q,a] of Object.entries({'第四章竞选要交多少朋友':'友谊鸭','第四章怎么开始':'五千','竞选要握手多少次':'三十','how many handshakes':'30','How many friends for mayor':'four','广告牌电话号码是多少':'五五五','第四章要租多少广告牌':'两块','billboard cost':'500','Where is the last campaign sign':'track','第四章竞选牌在哪里':'十五','岛上的竞选牌':'渡轮','赛道上的牌子在哪':'弯','越野赛道的牌子':'停车场','镇上的竞选牌':'便利店','竞选结束怎么投票':'市政厅','hole in a fence':'police','Hole in a Fence在哪':'警察局','朋友不来':'工作','竞选总部怎么建':'建筑鸭'})){
 const h=lookup(q)
 if(!h?.[lang(q)]?.includes(a))console.log('FAIL',q,h?.t)
}
for(const x of groups[2])if(!lookup(x.t)?.zh)console.log('MISS',x.t)
console.log(groups[1].map(x=>x.zh))
