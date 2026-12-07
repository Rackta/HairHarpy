import json,re,os
s=json.load(open('sources.json',encoding='utf-8'))
g=json.load(open('zh_gaps.json',encoding='utf-8'))
print('gaps type',type(g), (g[:2] if isinstance(g,list) else list(g.items())[:2]))
idx={t:i for i,t in enumerate(s)}
def parts(items, prefix):
    out=[];cur=[];n=0
    for i,t in items:
        if not re.search('[A-Za-z]{2,}',t): continue
        if cur and (n+len(t)>7000 or len(cur)>=150):
            out.append(cur);cur=[];n=0
        cur.append([i,t]);n+=len(t)
    if cur: out.append(cur)
    for k,p in enumerate(out):
        json.dump(p,open(f'parts/{prefix}{k:02d}.json','w',encoding='utf-8'),ensure_ascii=False,indent=0)
    return out
a=parts(list(enumerate(s)),'p')
gl = g if isinstance(g,list) else list(g.keys())
b=parts([(idx[t],t) for t in gl],'g')
print(len(a), len(b))
print([sum(len(t) for _,t in p) for p in a])
