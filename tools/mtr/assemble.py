import json,glob,os,sys,subprocess
sys.path.insert(0,'..'); from moji import fixline
src=json.load(open('sources.json',encoding='utf-8')); faq=json.load(open('faq_sources.json',encoding='utf-8'))
def srcOf(i): return faq[i-100000] if i>=100000 else src[i]
dst=os.environ.get('HH_MTR_OUT') or os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','resources','mtr')   # (run from a scratch copy: set HH_MTR_OUT=<Native>/resources/mtr)
os.makedirs(dst,exist_ok=True)
langs=sys.argv[1:] or ['ja','ko','zh_TW','vi','th','id','zh_CN']
for l in langs:
    pref='g' if l=='zh_CN' else 'p'
    parts=sorted(glob.glob(f'parts/{pref}*.json'))+sorted(glob.glob('parts/f*.json')); out={}; bad=0; missing=[]
    for pf in parts:
        name=os.path.basename(pf)[:-5]
        r=subprocess.run([sys.executable,'check.py',l,name],capture_output=True,text=True,encoding='utf-8')
        if r.returncode!=0: bad+=1; print(l,name,'CHECK FAILED:',r.stdout[:200]); continue
        o=json.load(open(f'out/{l}/{name}.json',encoding='utf-8'))
        for k,v in o.items(): out[fixline(srcOf(int(k)))]=v
    if bad: print(l,'NOT written'); continue
    json.dump(out,open(f'{dst}/{l}.json','w',encoding='utf-8',newline='\n'),ensure_ascii=False,separators=(',',':'),sort_keys=True)
    print(l,len(out),'strings',os.path.getsize(f'{dst}/{l}.json')//1024,'KB')
