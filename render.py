from pathlib import Path
s=Path('handbook.template').read_text()
data=Path('wiki.json').read_text().replace('<',r'\u003c')
Path('Sasquatch.html').write_text(s.replace('__DATA__',data))
