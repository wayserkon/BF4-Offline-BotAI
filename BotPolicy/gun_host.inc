/* Use the same two primary/sidearm kit entries as the upstream kit command. */
static const BPGun *bp_carried(int i, char *pl, char *life, int pistol) {
    static struct { char *life; int slot; unsigned refreshed; const BPGun *gun; } cache[MAX_BOTS];
    if(cache[i].life==life && cache[i].slot==pistol && H->frame-cache[i].refreshed<15)
        return cache[i].gun;
    char *comp=pl+rd32(EXE(RVA_KIT_COMP_OFFSET));
    uint64_t item=rd64(comp+0x20+(pistol?0xc0:0));
    uint64_t n=item?rd64((void *)(item+0x10)):0;
    char asset[112]={0};
    if(!n || !safe_read((void *)n,asset,sizeof asset-1))asset[0]=0;
    const BPGun *gun=bp_lookup(asset);
    if(cache[i].life!=life || cache[i].gun!=gun || cache[i].slot!=pistol)
        bot_log("policy: loadout bot=%d slot=%d asset=%s model=%s",i,pistol,asset,gun?gun->key:"fallback");
    cache[i].life=life; cache[i].slot=pistol; cache[i].refreshed=H->frame; cache[i].gun=gun;
    return gun;
}
