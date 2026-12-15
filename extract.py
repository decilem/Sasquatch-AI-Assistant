import sys,gzip,xml.etree.ElementTree as ET,json,re
sys.path.insert(0,'.wiki-py')
import mwparserfromhell as mw
pages={}; redirects={}
for _,e in ET.iterparse(gzip.open("sas-wiki.xml.gz")):
 if not e.tag.endswith('}page'):continue
 if e.findtext('{*}ns')=='0':
  title=e.findtext('{*}title')
  rev=e.findall('{*}revision')[-1]
  raw=rev.findtext('{*}text') or ''
  if re.match(r'(?i)\s*#redirect',raw):redirects[title]=raw.split('[[')[-1].split(']]')[0].split('#')[0]
  else:pages[title]=[raw,rev.findtext('{*}id')]
 e.clear()
json.dump([pages,redirects],open('wiki-pages.json','w'))
print(len(pages),len(redirects))
print([x for x in pages if re.search('Election|Friend|Camera|Storyline',x)])
