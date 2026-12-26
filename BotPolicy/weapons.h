#ifndef BP_WEAPONS_H
#define BP_WEAPONS_H
#include <string.h>
#include <ctype.h>
/* Game asset key, display name, behaviour, proactive/defensive metres,
   trigger hold and pause in ms at medium range. These are tuning choices. */
typedef struct {
    const char *key, *label;
    BPKit style;
    unsigned active, back, hold, rest;
} BPGun;
#define R BP_RIFLE
#define C BP_CARBINE
#define L BP_SUPPORT
#define S BP_RECON
#define P BP_PISTOL
static const BPGun bp_guns[] = {
    {"AK12","AK-12",R,88,124,160,265},
    {"SCARH","SCAR-H",R,96,134,110,300},
    {"M416","M416",R,86,120,150,265},
    {"SAR21","SAR-21",R,98,135,185,245},
    {"AEK971","AEK-971",R,69,102,110,300},
    {"FAMAS","FAMAS",R,65,94,95,320},
    {"STEYRAUG","AUG A3",R,89,124,155,260},
    {"M16A4","M16A4",R,94,131,135,265},
    {"CZ805","CZ-805",R,88,125,160,255},
    {"GALILACE23","ACE 23",R,90,126,150,260},
    {"QBZ951","QBZ-95-1",R,86,123,165,255},
    {"L85A2","L85A2",R,84,119,145,265},
    {"F2000","F2000",R,74,107,125,285},
    {"AR160","AR160",R,93,130,155,250},
    {"BULLDOG","Bulldog",R,76,111,115,315},
    {"AN94","AN-94",R,102,140,105,255},
    {"AK5C","AK 5C",C,74,103,145,275},
    {"ACR","ACW-R",C,61,92,110,300},
    {"SG553LB","SG553",C,62,94,120,290},
    {"AKU12","AKU-12",C,73,100,155,270},
    {"A91","A-91",C,59,89,120,305},
    {"GALILACE52","ACE 52 CQB",C,78,110,120,305},
    {"G36C","G36C",C,70,102,155,280},
    {"M4A1","M4",C,76,108,130,265},
    {"GALILACE","ACE 21 CQB",C,68,98,140,275},
    {"TYPE95B","Type-95B-1",C,71,104,165,270},
    {"MTAR21","MTAR-21",C,56,83,105,310},
    {"GROZA1","Groza-1",C,65,96,110,310},
    {"MX4","MX4",C,44,64,145,270},
    {"PP2000","PP-2000",C,53,76,170,260},
    {"UMP45","UMP-45",C,50,73,165,265},
    {"CBJMS","CBJ-MS",C,45,67,155,275},
    {"MAGPULPDR","PDW-R",C,59,86,145,285},
    {"SCORPION","CZ-3A1",C,38,55,100,320},
    {"JS2","JS2",C,43,65,130,295},
    {"P90","P90",C,47,68,145,275},
    {"UMP9","UMP-9",C,54,78,155,260},
    {"MP7","MP7",C,41,63,115,300},
    {"ASVAL","AS VAL",C,46,69,110,325},
    {"SR2","SR-2",C,42,62,120,300},
    {"MPX","MPX",C,49,72,140,280},
    {"GROZA4","Groza-4",C,51,75,135,300},
    {"ULTIMAX","U-100 MK5",L,105,145,300,230},
    {"TYPE88","Type 88 LMG",L,98,134,315,250},
    {"LSAT","LSAT",L,105,140,290,255},
    {"PECHENEG","PKP Pecheneg",L,108,147,235,300},
    {"QBB95","QBB-95-1",L,99,137,290,255},
    {"M240","M240B",L,112,152,240,305},
    {"MG4","MG4",L,92,125,245,280},
    {"M249","M249",L,91,128,265,275},
    {"RPK12","RPK-12",L,102,142,225,250},
    {"RPK74","RPK",L,107,144,205,260},
    {"M60E4","M60-E4",L,114,155,255,315},
    {"AWS","AWS",L,94,131,235,265},
    {"L86A1","L86A2",L,103,141,220,260},
    {"M60ULT","M60 ULT",L,110,150,250,300},
    {"MK11","MK11 MOD 0",R,133,175,55,345},
    {"SVD12","SVD-12",R,132,178,55,360},
    {"QBU88","QBU-88",R,130,174,50,330},
    {"RFB","RFB",R,123,162,55,335},
    {"M39EBR","M39 EMR",R,136,180,55,345},
    {"SCARHSV","SCAR-H SV",R,142,184,55,375},
    {"SKS","SKS",R,110,152,50,275},
    {"GALILACE53","ACE 53 SV",R,139,181,55,360},
    {"CSLR4","CS-LR4",S,185,224,55,890},
    {"M40A5","M40A5",S,158,198,55,760},
    {"SCOUT","Scout Elite",S,141,178,50,730},
    {"SV98","SV-98",S,177,218,55,830},
    {"SRS","338-Recon",S,183,227,55,890},
    {"JNG90","JNG-90",S,198,238,55,940},
    {"FYJS","FY-JS",S,168,210,55,815},
    {"M200","SRR-61",S,210,255,55,1040},
    {"M98B","M98B",S,205,248,55,980},
    {"L96A1","L96A1",S,187,232,55,880},
    {"GOL","GOL Magnum",S,194,236,55,910},
    {"CS5","CS5",S,117,151,55,775},
    {"SR338","SR338",S,151,190,55,455},
    {"870","870 MCS",C,21,31,70,690},
    {"QBS09","QBS-09",C,19,29,65,350},
    {"M1014","M1014",C,20,30,60,310},
    {"HAWK","Hawk 12G",C,23,33,70,720},
    {"SAIGA20K","Saiga 12K",C,18,28,65,315},
    {"SPAS12","SPAS-12",C,24,35,70,700},
    {"UTAS","UTS 15",C,22,32,70,685},
    {"DBV12","DBV-12",C,19,27,55,285},
    {"DAO12","DAO-12",C,17,26,60,295},
    {"P226","P226",P,29,41,50,225},
    {"M9","M9",P,30,42,50,230},
    {"QSZ92","QSZ-92",P,27,39,50,210},
    {"MP443","MP443",P,28,40,50,215},
    {"GLOCK18","G18",P,18,26,120,310},
    {"FN57","FN57",P,31,44,50,195},
    {"M1911","M1911",P,32,45,50,250},
    {"M93R","93R",P,23,34,125,285},
    {"CZ75","CZ-75",P,29,43,50,220},
    {"HK45C","Compact 45",P,31,43,50,245},
    {"SERBUSHORTY","Shorty 12G",P,14,21,70,605},
    {"MP412REX","MP412 REX",P,38,54,50,375},
    {"TAURUS44",".44 Magnum",P,47,65,55,440},
    {"SW40","SW40",P,36,51,55,335},
    {"UNICA6","Unica 6",P,43,60,55,390},
    {"DESERTEAGLE","DEAGLE 44",P,46,63,55,405},
    {"SADDLEGUNSNP","Mare's Leg",P,62,85,55,710},
    {"AMR2","AMR-2",S,200,260,55,990},
    {"M82A3","M82A3",S,210,270,55,650},
    {"USAS12","USAS-12",C,25,36,195,380},
    {"RAILGUN","Rorsch MK-1",S,222,270,60,1100}
};
#undef R
#undef C
#undef L
#undef S
#undef P
#define BP_GUN_COUNT (sizeof bp_guns / sizeof bp_guns[0])
static inline const BPGun *bp_lookup(const char *name) {
    if(!name) return NULL;
    const char *part=strrchr(name,'/');
    const char *p=part?part+1:name;
    if((*p=='u'||*p=='U') && p[1]=='_')p+=2;
    char key[48]; unsigned n=0;
    for(;*p;p++) {
        if(*p=='-'||*p=='_'||*p==' ')continue;
        if(n>=sizeof key-1)return NULL;
        key[n++]=(char)toupper((unsigned char)*p);
    }
    key[n]=0;
    if(!strcmp(key,"AMR2CQB")||!strcmp(key,"AMR2MED"))strcpy(key,"AMR2");
    if(!strcmp(key,"M82A3CQB")||!strcmp(key,"M82A3MED"))strcpy(key,"M82A3");
    if(!strcmp(key,"GALILACE21"))strcpy(key,"GALILACE");
    for(unsigned i=0;i<BP_GUN_COUNT;i++)if(!strcmp(key,bp_guns[i].key))return &bp_guns[i];
    return NULL;
}
#endif
