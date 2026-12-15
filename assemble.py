from pathlib import Path
import json
d=json.load(open('catalog.json'))
z,b=json.load(open('translations.json',encoding='utf-8-sig'))
cards=[]
for l in Path('campaign.txt').read_text().splitlines():
 a,zh,en=l.split(';')
 cards.append(dict(t=a.split('|')[0],a=a.split('|'),zh=zh,en=en))
signs=[]
for l in Path('signs.txt').read_text().splitlines():
 a,zh,en=l.split(';')
 signs.append(dict(t=a.split('|')[0],a=a.split('|'),zh=zh+'。',en=en+'.'))
missing=[]
for i,x in enumerate(d):
 j=str(i)
 tr=b.get(j,'').split('|')
 if len(tr)<2:missing.append((i,x['t']))
 x['a']+=list(dict.fromkeys(v for v in ((z.get(j,'')+'|'+tr[0]).split('|')) if v))
 x['zh']=tr[-1] if len(tr)>1 else ''
 x['cn']=tr[0] or (x['a'][-1] if x['a'] else x['t'])
print('missing',missing[:30])
Path('wiki.json').write_text(json.dumps(dict(cards=cards,signs=signs,docs=d),ensure_ascii=False,separators=(',',':')))
