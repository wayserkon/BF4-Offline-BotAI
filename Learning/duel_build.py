"""Isolated trials only. Dispatch the pinned upstream infantry loops for one side.
The route solver, kits, vehicles, support services and server remain common."""
from pathlib import Path
import argparse

def once(s,a,b):
    if s.count(a)!=1:raise ValueError(a)
    return s.replace(a,b)

def build(src,stage,side):
    if side not in (1,2):raise ValueError('team')
    raw=(src/'core.c').read_text(encoding='utf8')
    path=stage/'core.c'
    current=path.read_text(encoding='utf8')
    k=raw.index('static float seam_pick(')
    original=[raw[k:raw.index('\n}',k)+2]]
    gate='for (int i = 0; i < H->botCount; i++) {'
    for name in ('steer_bot','aim_tick','drive_bots','brain_tick','fight_tick'):
        sig='static void '+name+'('
        k=raw.index(sig)
        fun=raw[k:raw.index('\n}',k)+2]
        if name in ('drive_bots','brain_tick','fight_tick'):
            i=current.index(sig)
            j=current.index(gate,i)+len(gate)
            current=current[:j]+'\n        if(duel_original(i))continue;'+current[j:]
            fun=fun.replace(gate,gate+'\n        if(!duel_original(i))continue;',1)
            if name=='brain_tick':
                fun=once(fun,'if (obl_brain(i, d, pos)) continue;',
                    'if (obl_brain(i, d, pos)) continue;\n        (void)sp_order(i,pos);')
            current=once(current,', '+name+'());',', ('+name+'(),legacy_'+name+'()));')
        for fn in ('steer_bot','aim_tick','drive_bots','brain_tick','fight_tick'):
            fun=fun.replace(fn+'(','legacy_'+fn+'(')
        original.append(fun)
    current=once(current,'static void drive_bots(void)\n{',
        '''static int duel_original(int i){
    static int enabled=-1;
    if(enabled<0)enabled=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
    return enabled && player_team(H->bots[i])=='''+str(side)+''';
}
static void drive_bots(void)
{''')
    k=current.index('static void fight_tick(void)\n{')
    current=current[:k]+'\n'.join(original)+'\n'+current[k:]
    path.write_text(current,encoding='utf8')
    (stage/'original-side.txt').write_text(str(side))

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('src',type=Path);p.add_argument('stage',type=Path);p.add_argument('side',type=int)
    a=p.parse_args()
    build(a.src,a.stage,a.side)
