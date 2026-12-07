import sys
def back(seg):
    out=bytearray()
    for ch in seg:
        try: out+=ch.encode('cp1252')
        except UnicodeEncodeError:
            if ord(ch)<256: out.append(ord(ch))
            else: raise
    return out.decode('utf-8')
def fixline(l):
    if not ('â€' in l or 'Ã' in l or 'Â' in l): return l
    # only the mojibake runs: try whole line first, else leave
    try: return back(l)
    except Exception:
        import re
        return re.sub(r'[\u00c0-\u00ff][\u0080-\u00bf\u0152\u0153\u0160\u0161\u0178\u017d\u017e\u0192\u02c6\u02dc\u2013\u2014\u2018-\u201e\u2020-\u2022\u2026\u2030\u2039\u203a\u20ac\u2122]{1,3}', lambda m: back(m.group(0)) if True else m.group(0), l)
if __name__=='__main__':
    p=sys.argv[1]; t=open(p,encoding='utf-8',newline='').read()
    lines=t.split('\n'); n=0
    for i,l in enumerate(lines):
        f=fixline(l)
        if f!=l: lines[i]=f; n+=1
    open(p,'w',encoding='utf-8',newline='').write('\n'.join(lines)); print(p,'fixed',n)
