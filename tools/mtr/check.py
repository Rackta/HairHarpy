"""check.py <lang> <part>  e.g. check.py ja p07   (or g03 for zh_CN gaps)
Checks out/<lang>/<part>.json against parts/<part>.json. Prints problems; 'OK' when clean."""
import json,re,sys
lang,part=sys.argv[1],sys.argv[2]
src=json.load(open(f'parts/{part}.json',encoding='utf-8'))
try:
    out=json.load(open(f'out/{lang}/{part}.json',encoding='utf-8'))
except Exception as e:
    print('JSON ERROR:',e); sys.exit(1)
ph=re.compile(r'%L?\d|%n')
tag=re.compile(r'</?[a-zA-Z][^>]*>')
bad=[]
for i,t in src:
    k=str(i)
    if k not in out: bad.append(f'{k}: missing'); continue
    r=out[k]
    if not isinstance(r,str) or not r.strip(): bad.append(f'{k}: empty'); continue
    if sorted(ph.findall(t))!=sorted(ph.findall(r)): bad.append(f'{k}: placeholders {ph.findall(t)} vs {ph.findall(r)}')
    if len(tag.findall(t))!=len(tag.findall(r)): bad.append(f'{k}: html tags {len(tag.findall(t))} vs {len(tag.findall(r))}')
    if t.count('\n')!=r.count('\n'): bad.append(f'{k}: line breaks {t.count(chr(10))} vs {r.count(chr(10))}')
    if (t[:1].isspace())!=(r[:1].isspace()) or (t[-1:].isspace())!=(r[-1:].isspace()): bad.append(f'{k}: leading/trailing space differs')
extra=set(out)-{str(i) for i,_ in src}
if extra: bad.append(f'extra ids: {sorted(extra)[:10]}')
print('\n'.join(bad) if bad else f'OK {len(src)} strings')
sys.exit(1 if bad else 0)
