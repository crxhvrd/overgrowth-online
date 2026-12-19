"""What the fights of a run show: python -I Tools/aifight/stats.py <name> [event ...]. Side A is the first kind of fighter of
a cell whichever side it stood on. hits = real contact (health or a shield lost), fell = knocked down by its own flying kick."""
import re,collections,sys,os,glob
S=os.path.dirname(os.path.abspath(__file__))+'/../../test/aifight/'+sys.argv[1]+'/'
def kind(side): return 'classic' if '@vanilla' in side else ('old' if '@old' in side or '@off=' in side else 'new')
def show(T,f):
    s=max(1,T['samples']); a=max(1,T['attacks'])
    return (f"attacks/10s {T['attacks']/s*100:.1f} hits {T['hits']}/{T['attacks']}={100*T['hits']/a:.0f}% air {T['air_hits']}/{T['air_attacks']} damage/fight {T['dealt']/f:.2f} "
            f"healed/fight {T['regen']/f:.2f} knocked {T['knocked']/f:.1f} fell {T['fell']/f:.2f} hit mid-attack {T['punished']/f:.2f} | near {100*T['near']/s:.0f}% still {100*T['near_idle']/s:.0f}% far {100*T['far']/s:.0f}% down {100*T['down']/s:.0f}% air {100*T['air']/s:.0f}%")
tot=collections.Counter(); won=collections.Counter()
for f in sorted(glob.glob(S+'*.log')):
    txt=open(f,encoding='utf-8').read().split('\n'); cells=collections.OrderedDict(); fighters=collections.defaultdict(list)
    bad=sum('ERR' in l or 'ended with an exception' in l for l in txt)
    print('==',os.path.basename(f)[:-4],'SCRIPT ERRORS '+str(bad) if bad else '')
    for l in txt:
        m=re.search(r'\] fighter n=(\d+) (.*)',l)
        if m: fighters[int(m[1])].append(dict(x.split('=',1) for x in m[2].split()))
        m=re.search(r'round_end n=(\d+) matchup=(\S+) winner=(\w+) reason=(\w+) time=([\d.]+)',l)
        if not m: continue
        a,b=m[2].split('|'); order={'new':0,'old':1,'classic':2}
        flip=(order[kind(a)],a)>(order[kind(b)],b)
        if flip: a,b=b,a
        c=cells.setdefault((a,b),dict(n=0,w=0,d=0,t=0.0,A=collections.Counter(),B=collections.Counter()))
        c['n']+=1; c['t']+=float(m[5]); w=m[3]
        if w=='draw': c['d']+=1
        elif (w=='red')!=flip: c['w']+=1
        pair=(kind(a),kind(b)); tot[pair]+=1; won[pair]+= w!='draw' and (w=='red')!=flip
        for i,x in enumerate(fighters[int(m[1])]):
            red=i<len(m[2].split('|')[0].split(','))
            T=c['A'] if red!=flip else c['B']
            for k,v in x.items():
                try: T[k]+=float(v) if '.' in v or 'e' in v else int(v)
                except ValueError: pass
    picked=[m.groups() for l in txt for m in [re.search(r'picked item=\S+ by=\S+ insane=(\d) old=(\d) t=([\d.]+)',l)] if m]
    if picked: print('  loose weapons picked up: new',sum(p[0]=='1' and p[1]=='0' for p in picked),'old',sum(p[1]=='1' for p in picked),'classic',sum(p[0]=='0' for p in picked),'after',round(sum(float(p[2]) for p in picked)/len(picked),1),'s')
    for (a,b),c in cells.items():
        print(f"{a}  against  {b}: won {c['w']}/{c['n']} ({100*c['w']/c['n']:.0f}%), draws {c['d']}, {c['t']/c['n']:.1f} s")
        print('   A',show(c['A'],c['n'])); print('   B',show(c['B'],c['n']))
    ev=collections.Counter(m[1] for l in txt for m in [re.search(r'\[AIO\] ([a-z_]+)(?: |$)(\S*)',l)] if m)
    want=sys.argv[2:]
    print('  events',{k:v for k,v in ev.items() if any(w in k for w in want)} if want else ev.most_common(14))
for p in tot: print('TOTAL',p[0],'against',p[1],f'{won[p]}/{tot[p]} = {100*won[p]/tot[p]:.0f}%')
