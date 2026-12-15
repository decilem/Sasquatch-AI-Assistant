import json,re,sys
sys.path.insert(0,'.wiki-py')
import mwparserfromhell as mw
p,r=json.load(open('wiki-pages.json'))
def clean(s):
 s=re.sub(r'(?is)<(gallery|ref|math|script|style)\b[^>]*>.*?</\1>|\[\[(?:File|Image|Category|es):[^\n]*?\]\]','',s)
 s=re.sub(r'\{\{\$\|([^|{}]+)\|([CL])\}\}',lambda m:m[1]+(' coins' if m[2]=='C' else ' lumber'),s)
 s=re.sub(r'(?m)^\s*[|!]([-+}]|\s*style=).*','',s)
 v=mw.parse(s).strip_code(normalize=True,collapse=True)
 return re.sub(r'\s+',' ',v).strip()
db=[]
for t,(raw,id) in p.items():
 if ':' in t or re.search('/(es|en|zh|fr|de|ru|pt|ja)$',t):continue
 meta=' '.join(k+': '+v for k,v in re.findall(r'(?im)^\|\s*(location|cost|price|reward[s]?|requires|start|found|source|where|obtain|habitat)\s*=\s*(.+)$',raw) if v.strip())
 sections=[]
 for part in re.split(r'(?m)(?=^==[^=])',raw):
  v=clean(part)
  if v:sections.append(v)
 body=' '.join([clean(meta)]+sections).strip()
 if len(body)<36:body=clean(re.sub(r'(?s)<gallery>.*?</gallery>','',raw).replace('{{',' ').replace('}}',' ').replace('|',' '))
 db.append(dict(t=t,id=id,b=body,a=[x for x in r if r[x]==t and ':' not in x]))
photos=[]
for lev,v in re.findall(r'(?ms)^==Level (\d+)\s*==\s*(.*?)(?=^==[^=]|\Z)',p['Camera Club'][0]):
 for title,s in re.findall(r'(?ms)^===([^=]+)===\s*(.*?)(?=^===|\Z)',v):
  photos.append(dict(t=title.strip(),b=clean(s),level=lev,id=p['Camera Club'][1],a=[]))
print(len(db),len(photos),sum(not x['b'] for x in db))
print(photos[:1])
json.dump(db+photos,open('catalog.json','w'))
json.dump([x['t'] for x in db+photos],open('titles.json','w'))
