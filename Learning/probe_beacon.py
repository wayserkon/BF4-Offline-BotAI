"""Instrument a scratch build only. Keep normal kits and deploy code untouched."""
from pathlib import Path
import sys

def adapt(text):
    def patch(anchor,updated):
        nonlocal text
        if text.count(anchor)!=1:raise ValueError(anchor)
        text=text.replace(anchor,updated)
    anchor='if ((ok = class_gear_ok(pl, gearRow))) break;'
    patch(anchor,r'''
            if(cls==3 && tries<48){
                int action=kit_gadget_action(pl,"beacon");
                if(action){
                    bot_log("beacon_probe equip b=%d action=%d",b,action);
                    ok=1;break;
                }
                if(tries==47)bot_log("beacon_probe absent b=%d",b);
            }else '''+anchor)
    anchor='if ((act = kit_gadget_action(pl, "/u_ugs"))'
    patch(anchor,r'''if ((act=kit_gadget_action(pl,"beacon"))){
        what="beacon";kind=4;
    }else '''+anchor)
    anchor='if (g_placeAt[i]) {   // placing: gadget out, fire, primary (x3)'
    patch(anchor,r'''
        static char *observed[MAX_BOTS];
        static int initial[MAX_BOTS],slot[MAX_BOTS];
        if(observed[i]!=so && BOT_CLASS(i)==3 && !g_placeAt[i] && !d->enemy &&
           !g_giveOn[i] && !d->manual && !g_gliding[i] && !player_vehicle(H->bots[i]) &&
           H->frame-bp_spawned[i]>250 && (H->frame+i)%30==0){
            int act=kit_gadget_action(H->bots[i],"beacon");
            if(act){
                observed[i]=so;slot[i]=act==13?2:5;
                int mag,res;initial[i]=bf_stock(so,slot[i],&mag,&res)?mag+res:-1;
                place_class_gadget(i,so);
                bot_log("beacon_probe attempt b=%d slot=%d before=%d active=%d",i,slot[i],initial[i],g_placeAt[i]!=0);
            }
        }
        '''+anchor+r'''
            if(H->frame-g_placeAt[i]==100 && observed[i]==so && initial[i]>=0){
                int mag,res,stock=bf_stock(so,slot[i],&mag,&res)?mag+res:-1;
                bot_log("beacon_probe result b=%d after=%d consumed=%d",i,stock,stock>=0 && stock<initial[i]);
                initial[i]=-1;
            }''')
    return text


if __name__=='__main__':
    scratch=Path(sys.argv[1])
    if scratch.name!='beacon-test' or (scratch/'BotModCore.dll').exists():
        raise ValueError('Use a fresh prepare.py staging directory named beacon-test')
    path=scratch/'core.c'
    path.write_bytes(adapt(path.read_text(encoding='utf-8')).encode('utf-8'))
