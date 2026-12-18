#pragma once
#include <cstdio>
#include <cstdlib>
// Read-only DS companion data, adapted from PokeDaisy Gen4Reader/Gen5Reader (GPL-3.0).
// Based on PokeDaisy by Lidor Itzhari - https://github.com/lidor30/pokedaisy
// Reference: 52f959770de4085bacfda16e6d77be7e91134bc4. No ROM or save writes.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace Companion
{
using Bytes = std::vector<uint8_t>;
inline uint16_t U16(const uint8_t* p) { return p[0] | (uint16_t)p[1] << 8; }
inline uint32_t U32(const uint8_t* p) { return U16(p) | (uint32_t)U16(p+2) << 16; }
inline bool Range(size_t size, size_t at, size_t count) { return at <= size && count <= size-at; }
// Latin transliteration for the portable font. These are character encodings, not game text.
inline std::string LatinAscii(uint16_t c)
{
    if(c>=32&&c<127)return std::string(1,(char)c);
    switch(c)
    {
    case 0x00C0:case 0x00C1:case 0x00C2:case 0x00C3:case 0x00C4:case 0x00C5:case 0x0100:case 0x0102:case 0x0104:return "A";
    case 0x00C6:return "AE";
    case 0x00C7:case 0x0106:case 0x0108:case 0x010A:case 0x010C:return "C";
    case 0x00C8:case 0x00C9:case 0x00CA:case 0x00CB:case 0x0112:case 0x0114:case 0x0116:case 0x0118:case 0x011A:return "E";
    case 0x00CC:case 0x00CD:case 0x00CE:case 0x00CF:case 0x0128:case 0x012A:case 0x012C:case 0x012E:case 0x0130:return "I";
    case 0x00D0:case 0x010E:return "D";
    case 0x00D1:case 0x0143:case 0x0145:case 0x0147:return "N";
    case 0x00D2:case 0x00D3:case 0x00D4:case 0x00D5:case 0x00D6:case 0x00D8:case 0x014C:case 0x014E:case 0x0150:return "O";
    case 0x00D9:case 0x00DA:case 0x00DB:case 0x00DC:case 0x0168:case 0x016A:case 0x016C:case 0x016E:case 0x0170:case 0x0172:return "U";
    case 0x00DD:case 0x0176:case 0x0178:return "Y";
    case 0x00DE:return "TH";
    case 0x00DF:return "ss";
    case 0x00E0:case 0x00E1:case 0x00E2:case 0x00E3:case 0x00E4:case 0x00E5:case 0x0101:case 0x0103:case 0x0105:return "a";
    case 0x00E6:return "ae";
    case 0x00E7:case 0x0107:case 0x0109:case 0x010B:case 0x010D:return "c";
    case 0x00E8:case 0x00E9:case 0x00EA:case 0x00EB:case 0x0113:case 0x0115:case 0x0117:case 0x0119:case 0x011B:return "e";
    case 0x00EC:case 0x00ED:case 0x00EE:case 0x00EF:case 0x0129:case 0x012B:case 0x012D:case 0x012F:return "i";
    case 0x00F0:case 0x010F:return "d";
    case 0x00F1:case 0x0144:case 0x0146:case 0x0148:case 0x0149:return "n";
    case 0x00F2:case 0x00F3:case 0x00F4:case 0x00F5:case 0x00F6:case 0x00F8:case 0x014D:case 0x014F:case 0x0151:return "o";
    case 0x00F9:case 0x00FA:case 0x00FB:case 0x00FC:case 0x0169:case 0x016B:case 0x016D:case 0x016F:case 0x0171:case 0x0173:return "u";
    case 0x00FD:case 0x00FF:case 0x0177:return "y";
    case 0x00FE:return "th";
    case 0x011C:case 0x011E:case 0x0120:case 0x0122:return "G";
    case 0x011D:case 0x011F:case 0x0121:case 0x0123:return "g";
    case 0x0124:return "H";
    case 0x0125:return "h";
    case 0x0132:return "IJ";
    case 0x0133:return "ij";
    case 0x0134:return "J";
    case 0x0135:return "j";
    case 0x0136:return "K";
    case 0x0137:return "k";
    case 0x0139:case 0x013B:case 0x013D:case 0x013F:return "L";
    case 0x013A:case 0x013C:case 0x013E:case 0x0140:return "l";
    case 0x0152:return "OE";
    case 0x0153:return "oe";
    case 0x0154:case 0x0156:case 0x0158:return "R";
    case 0x0155:case 0x0157:case 0x0159:return "r";
    case 0x015A:case 0x015C:case 0x015E:case 0x0160:return "S";
    case 0x015B:case 0x015D:case 0x015F:case 0x0161:case 0x017F:return "s";
    case 0x0162:case 0x0164:return "T";
    case 0x0163:case 0x0165:return "t";
    case 0x0174:return "W";
    case 0x0175:return "w";
    case 0x0179:case 0x017B:case 0x017D:return "Z";
    case 0x017A:case 0x017C:case 0x017E:return "z";
    case 0x2018:case 0x2019:return "'";
    case 0x201C:case 0x201D:return "\"";
    case 0x2026:return "...";
    case 0x2013:case 0x2014:return "-";
    case 0x2640:return "F";
    case 0x2642:return "M";
    default:return " ";
    }
}
inline std::string AsciiChar(uint16_t c, bool gen5)
{
    if (gen5) return LatinAscii(c);
    if (c >= 0x121 && c <= 0x12A) return std::string(1, '0'+c-0x121);
    if (c >= 0x12B && c <= 0x144) return std::string(1, 'A'+c-0x12B);
    if (c >= 0x145 && c <= 0x15E) return std::string(1, 'a'+c-0x145);
    // Gen4's Western glyph codes follow the Nitro charmap used by tools/msgenc.
    switch(c)
    {
    case 0x015F:case 0x0160:case 0x0161:case 0x0162:case 0x0163:case 0x0164:return "A";
    case 0x0165:return "AE";
    case 0x0166:return "C";
    case 0x0167:case 0x0168:case 0x0169:case 0x016A:return "E";
    case 0x016B:case 0x016C:case 0x016D:case 0x016E:return "I";
    case 0x016F:return "D";
    case 0x0170:return "N";
    case 0x0171:case 0x0172:case 0x0173:case 0x0174:case 0x0175:case 0x0177:return "O";
    case 0x0178:case 0x0179:case 0x017A:case 0x017B:return "U";
    case 0x017C:return "Y";
    case 0x017D:return "TH";
    case 0x017E:return "ss";
    case 0x017F:case 0x0180:case 0x0181:case 0x0182:case 0x0183:case 0x0184:case 0x01A3:return "a";
    case 0x0185:return "ae";
    case 0x0186:return "c";
    case 0x0187:case 0x0188:case 0x0189:case 0x018A:return "e";
    case 0x018B:case 0x018C:case 0x018D:case 0x018E:return "i";
    case 0x018F:return "d";
    case 0x0190:return "n";
    case 0x0191:case 0x0192:case 0x0193:case 0x0194:case 0x0195:case 0x0197:case 0x01A4:return "o";
    case 0x0198:case 0x0199:case 0x019A:case 0x019B:return "u";
    case 0x019C:case 0x019E:return "y";
    case 0x019D:return "th";
    case 0x019F:return "OE";
    case 0x01A0:return "oe";
    case 0x01A1:return "S";
    case 0x01A2:return "s";
    case 0x01AB:return "!";
    case 0x01AC:return "?";
    case 0x01AD:return ",";
    case 0x01AE:return ".";
    case 0x01AF:return "...";
    case 0x01B1:return "/";
    case 0x01B2:case 0x01B3:return "'";
    case 0x01B4:case 0x01B5:return "\"";
    case 0x01B9:return "(";
    case 0x01BA:return ")";
    case 0x01BB:return "M";
    case 0x01BC:return "F";
    case 0x01BD:return "+";
    case 0x01BE:return "-";
    case 0x01C1:return "=";
    case 0x01C2:return "&";
    case 0x01C4:return ":";
    case 0x01C5:return ";";
    case 0x01D2:return "%";
    case 0x01E0:return "PK";case 0x01E1:return "MN"; // (the small PK and MN of "PKMN TRAINER")
    default:break;
    }
    if (c == 0x1BE) return "-";
    if (c == 0x1AE) return ".";
    return " ";
}
inline Bytes Crypt(const uint8_t* input, size_t count, uint32_t seed)
{
    Bytes output(input,input+count);
    for (size_t i=0; i+1<count; i+=2)
    {
        seed=seed*0x41C64E6Du+0x6073;
        uint16_t value=U16(input+i)^(seed>>16);
        output[i]=value;output[i+1]=value>>8;
    }
    return output;
}
struct Mon
{
    int species=0, level=0, hp=0, maxHp=0, item=0, nature=0, ability=0;
    int form=0; // (its form number: block B's byte 0x18, its top five bits)
    uint32_t personality=0, status=0, experience=0;
    uint32_t otId=0; // (its trainer's ID and secret ID: block A's word at 4)
    bool egg=false;
    int pokerus=0; // (its Pokerus byte, PK4 / PK5 0x82: the strain in the top four bits, the days left in the bottom four)
    std::string nickname;
    std::array<int,4> moves{},pp{};
    // HP, attack, defence, speed, special attack, special defence.
    std::array<int,6> iv{},ev{},stats{};
    int slot=-1; // (its place in the party: a slot that did not decode is left out of Snapshot::party)
};
// (hge: an HG-Engine hack's, whose species go up to maxSpecies and whose ability has a ninth bit,
// the experience's top one: hg-engine include/pokemon.h.)
inline bool DecodeMon(const uint8_t* raw, size_t length, bool gen5, Mon& result, bool hge=false, int maxSpecies=0)
{
    if (length < (gen5 ? 0xDCu : 0xECu)) return false;
    const uint32_t pid=U32(raw), flags=U16(raw+4), checksum=U16(raw+6);
    auto valid=[&](const Bytes& b) { uint16_t sum=0;for(size_t i=0;i<128;i+=2)sum+=U16(b.data()+i);return sum==checksum; };
    Bytes blocks(raw+8,raw+136);
    if (!(flags&2)) { auto decrypted=Crypt(raw+8,128,checksum);if(valid(decrypted))blocks=std::move(decrypted); }
    if (!valid(blocks) && !(flags&2))
    {
        // (One the game was part way through decrypting or encrypting as it was read, some of its words
        // done and the rest not: Heartfelt Gold goes over a party Pokemon so every other frame, and a
        // read on that beat missed it every time. Each split tried, both ways round; the one that
        // matches its checksum is it.)
        const Bytes decrypted=Crypt(raw+8,128,checksum);
        for(size_t k=2;k<128&&!valid(blocks);k+=2)
        {
            Bytes firstDone(raw+8,raw+136);std::copy(decrypted.begin()+k,decrypted.end(),firstDone.begin()+k);
            if(valid(firstDone)){blocks=std::move(firstDone);break;}
            Bytes restDone(decrypted);std::copy(raw+8+k,raw+136,restDone.begin()+k);
            if(valid(restDone)){blocks=std::move(restDone);break;}
        }
    }
    if(!valid(blocks))return false;
    static const char* orders[]={"ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
        "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"};
    const char* order=orders[((pid>>13)&31)%24];
    const uint8_t* a=blocks.data()+(strchr(order,'A')-order)*32;
    const uint8_t* b=blocks.data()+(strchr(order,'B')-order)*32;
    const uint8_t* c=blocks.data()+(strchr(order,'C')-order)*32;
    const uint8_t* d=blocks.data()+(strchr(order,'D')-order)*32;
    const int species=U16(a);
    if(species<1 || species>(maxSpecies>0?maxSpecies:gen5?649:493))return false;
    auto sane=[](const Bytes& p) { return p[4]>=1 && p[4]<=100 && U16(p.data()+8)>0 && U16(p.data()+8)<=999 && U16(p.data()+6)<=U16(p.data()+8); };
    Bytes party(raw+136,raw+length);
    if(!(flags&1)) { auto decrypted=Crypt(raw+136,length-136,pid);if(sane(decrypted))party=std::move(decrypted); }
    if(!sane(party)&&!(flags&1))
    {
        // (The same for its stats, part way through: those words, the level and HP, as one split has them.)
        const Bytes decrypted=Crypt(raw+136,length-136,pid);
        for(size_t k=2;k<length-136&&!sane(party);k+=2)
        {
            Bytes firstDone(raw+136,raw+length);std::copy(decrypted.begin()+k,decrypted.end(),firstDone.begin()+k);
            if(sane(firstDone)){party=std::move(firstDone);break;}
            Bytes restDone(decrypted);std::copy(raw+136+k,raw+length,restDone.begin()+k);
            if(sane(restDone)){party=std::move(restDone);break;}
        }
    }
    if(!sane(party))return false;
    result={};result.species=species;result.personality=pid;result.level=party[4];
    result.hp=U16(party.data()+6);result.maxHp=U16(party.data()+8);result.status=U32(party.data());
    result.item=U16(a+2);result.otId=U32(a+4);result.ability=a[13];result.experience=U32(a+8);result.nature=gen5?b[25]:pid%25;
    result.form=b[24]>>3;
    result.pokerus=d[0x1A];
    if(hge){result.ability|=(result.experience>>31)<<8;result.experience&=0x1FFFFF;}
    uint32_t iv=U32(b+16);result.egg=(iv>>30)&1;
    result.stats[0]=result.maxHp;
    for(int i=0;i<6;i++) { result.iv[i]=(iv>>(i*5))&31;result.ev[i]=a[16+i];if(i)result.stats[i]=U16(party.data()+8+i*2); }
    for(int i=0;i<4;i++){result.moves[i]=U16(b+i*2);result.pp[i]=b[8+i];}
    for(int i=0;i<11;i++){uint16_t ch=U16(c+i*2);if(ch==0xFFFF)break;result.nickname+=AsciiChar(ch,gen5);}
    while(!result.nickname.empty() && result.nickname.back()==' ')result.nickname.pop_back();
    return true;
}
struct Profile
{
    bool supported=false,gen5=false;
    uint32_t pointer=0,body=0,party=0,bag=0,dex=0,location=0,trainer=0,repel=0;
    int maxSpecies=493;
    std::vector<int> pockets;
    uint32_t repelType=0; // (where the game keeps which Repel it was, for its "use another?" when it runs out; 0 not known)
    // (pointer 0: a version whose addresses in memory are not known (White, Black 2, White 2, other
    // revisions): its save found by looking for it (FindSave); no live position or battle.)
    bool hgss=false;
    uint32_t misc=0; // (Gen 5: the money, then the badges)
    // (Gen 5: the game's system, which leads to the live position (+0x1C, then +0x114: the map,
    // x and z) and, in Black and White, the battle. 0: not known.)
    uint32_t system=0;
    bool gen5Battle=false;
    uint32_t battleProc=93; // (the battle's process id: Black and White 93, Black 2 and White 2 0xA7)
    // (Gen 4: the Pokedex's size, and where its seen bits start after its caught ones at +4.)
    size_t dexBytes=0x340;uint32_t dexSeen=0x44;
    bool hge=false; // (an HG-Engine hack's save: UseHgEngineSave)
    // (A battler's ability two bytes at 0x7A, not one at 0x27: the HG-Engine builds with two-byte
    // abilities, hg-engine's include/battle.h "moved from 0x27"; Heartfelt's battles in a savestate.)
    bool battleAbility16=false;
    bool hgssBattle=false; // (HeartGold's and SoulSilver's battles read: ProfileFor)
    // (A Black 2 hack with more Pokemon (Boundless Black 2): the flags of those from dexExtraFirst
    // on in memory of its own, dexExtraBytes a set (Metadata::gen5DexExtra); Black 2's Pokedex in
    // the save the first 649's. 0: none.)
    uint32_t dexExtra=0,dexExtraState=0;int dexExtraFirst=0,dexExtraBytes=0;
};
// (SSR_TEST_BATTLEDUMP: a test's look at the battle structs, each battler once.)
inline void BattleDump(const uint8_t* b,size_t n,int who)
{
    static const bool on=getenv("SSR_TEST_BATTLEDUMP")!=nullptr; static int done=0;
    if(!on||(done>>who&1)||n<2||!(b[0]|b[1]))return; done|=1<<who; // (once each, when it holds a Pokemon)
    fprintf(stderr,"[dump] battler %d:",who);for(size_t i=0;i<n;i++)fprintf(stderr,"%s%02X",i%16?" ":"\n  ",b[i]);fprintf(stderr,"\n");
}
// An HG-Engine hack's save (hg-engine's ALLOW_SAVE_CHANGES, as Heartfelt's): larger bag pockets
// (include/bag.h: items 165 + 32 + its 48 Mega Stones, key items 92, Poke Balls 26), so what
// follows the bag is 0x1F0 further on; the Pokedex 0x700 bytes, caught from +4 and seen from +0x400,
// a bit for each species and form (armips/asm/pokedex.s); the Repel's steps where Heartfelt's
// saves keep them. Items and Pokemon numbered up to the ROM's.
inline void UseHgEngineSave(Profile& p,int count)
{
    if(!p.hgss)return;
    p.hge=true;p.maxSpecies=count-1;
    p.pockets={245,92,101,12,40,64,26,30};
    p.location+=0x1F0;p.dex+=0x1F0;p.dexBytes=0x700;p.dexSeen=0x400;
    p.repel=0x7281;
}
// (A hack built without the engine's save changes keeps HeartGold's own save: Read finds that and
// says so, and its profile goes back to HeartGold's, still with the engine's Pokemon.)
inline Profile WithoutEngineSave(Profile p)
{
    if(!p.hge||p.dexBytes!=0x700)return p;
    p.pockets={165,50,101,12,40,64,24,30};
    p.location-=0x1F0;p.dex-=0x1F0;p.dexBytes=0x340;p.dexSeen=0x44;
    p.repel=0x6909;
    return p;
}
inline Profile ProfileFor(const std::string& code, int revision)
{
    Profile p;
    const std::string family=code.size()>=3?code.substr(0,3):code;
    // (The US carts, whose addresses are known; then each game's other carts and revisions, the
    // same save layout found in memory by looking.)
    if((code=="IPKE" || code=="IPGE") && revision==0)
        p={true,false,0x021D2228,0x10,0x90,0x644,0x12B8,0x1234,0x64,0x6909,493,{165,50,101,12,40,64,24,30}};
    // (Other HeartGold and SoulSilver revisions tested (rev 10) keep the save and the field where
    // the US carts do: the same addresses tried first, the save looked for if they do not hold.)
    else if(family=="IPK" || family=="IPG")
        p={true,false,0x021D2228,0x10,0x90,0x644,0x12B8,0x1234,0x64,0x6909,493,{165,50,101,12,40,64,24,30}};
    else if(code=="CPUE" && revision==1)
        p={true,false,0x021C0794,0x14,0x98,0x630,0x1328,0x1280,0x68,0x8073,493,{165,50,100,12,40,64,15,30}};
    else if(family=="CPU")
        p={true,false,0x021C0794,0x14,0x98,0x630,0x1328,0x1280,0x68,0x8073,493,{165,50,100,12,40,64,15,30}};
    // (Diamond and Pearl: PKHeX's SAV4DP, its general block as Platinum's 0xC sooner from the bag on: the
    // party at 0x98 (its header 8 bytes before), the trainer at 0x64, the bag at 0x624, the Pokedex at
    // 0x12DC; the save found by looking (FindSave), its place where the player last went through a door
    // at 0x1238 (found in a Diamond save: the five place records, the exit at +0x50, as Platinum's at 0x1280). The
    // Repel's steps at 0x73E0 (where Diamond's Action Replay Repel code writes them, through the game's pointer to its
    // save data, which is 0x26C before the save FindSave finds).)
    else if(family=="ADA" || family=="APA")
        p={true,false,0,0,0x90,0x624,0x12DC,0x1238,0x64,0x73E0,493,{165,50,100,12,40,64,15,30}};
    else if(code=="IRBO" && revision==0)
        p={true,true,0x020A7298,0,0x18E00,0x18400,0x21600,0x19500,0x19400,0x21B31,649,{310,83,109,48,64}};
    // (White: the same code as Black, its globals 0x20 on; found by the same instructions in its ARM9.)
    else if(code=="IRAO" && revision==0)
        p={true,true,0x020A72B8,0,0x18E00,0x18400,0x21600,0x19500,0x19400,0x21B31,649,{310,83,109,48,64}};
    else if(family=="IRB" || family=="IRA")
        p={true,true,0,0,0x18E00,0x18400,0x21600,0x19500,0x19400,0x21B31,649,{310,83,109,48,64}};
    // (Black 2 and White 2: PKHeX's SAV5B2W2: the Pokedex at 0x21400, the money and badges at
    // 0x21100; the encounter block at 0x21900: +0x2C the swarm, +0x2D the Repel's steps, +0x2E the
    // Repel used (its item number, Project Pokemon's B2W2 save structure).)
    else if(family=="IRE" || family=="IRD")
    {
        p={true,true,0,0,0x18E00,0x18400,0x21400,0x19500,0x19400,0x2192D,649,{310,83,109,48,64}};
        p.repelType=0x2192E;
    }
    p.hgss=family=="IPK" || family=="IPG";
    // (Their battles read on the US and Australian carts, whose field is where Read looks for it, and
    // the HG-Engine hacks built on them; the other languages' not yet.)
    p.hgssBattle=p.hgss && code.size()>=4 && code[3]=='E';
    p.misc=family=="IRE" || family=="IRD" ? 0x21100 : 0x21200;
    // (Black 2's found in savestates: the player's map and position at [[0x021410F4]+0x1C]+0x114;
    // White 2's the same instructions' 0x02141134. Their battles not yet mapped.)
    if(code=="IRBO" && revision==0){p.system=0x02146248;p.gen5Battle=true;}
    else if(code=="IRAO" && revision==0){p.system=0x02146268;p.gen5Battle=true;}
    else if(code=="IREO" && revision==0){p.system=0x021410F4;p.gen5Battle=true;p.battleProc=0xA7;}
    else if(code=="IRDO" && revision==0){p.system=0x02141134;p.gen5Battle=true;p.battleProc=0xA7;}
    return p;
}
// Whether this game's battles are read (Read below: US Platinum's layout, US HeartGold's and SoulSilver's
// with the HG-Engine hacks on them, and Black, White, Black 2 and White 2's): BATTLE INFO says so when
// they are not, instead of waiting for a battle it will never see.
inline bool BattleMapped(const Profile& p) { return (!p.gen5 && (p.pointer==0x021C0794 || p.hgssBattle)) || (p.gen5 && p.system && p.gen5Battle); }
struct Item {int id=0,quantity=0,pocket=0;};

inline const char* PocketName(const Profile& profile,int pocket)
{
    static const char* gen4[]={"ITEMS","KEY ITEMS","TMS / HMS","MAIL","MEDICINE","BERRIES","BALLS","BATTLE ITEMS"};
    static const char* gen5[]={"ITEMS","KEY ITEMS","TMS / HMS","MEDICINE","BERRIES"};
    if(pocket<0)return "ALL";
    int count=profile.gen5?5:8;
    if(pocket>=count || pocket>=(int)profile.pockets.size())return "UNKNOWN POCKET";
    return profile.gen5?gen5[pocket]:gen4[pocket];
}
inline int StepPocket(const Profile& profile,int pocket,int direction)
{
    int count=(int)profile.pockets.size();
    if(!count)return -1;
    // Include ALL as the first choice and wrap in both directions.
    int index=std::clamp(pocket+1,0,count);
    return (index+(direction<0?count:1))%(count+1)-1;
}

struct Battler
{
    int species=0,level=0,hp=0,maxHp=0,type1=-1,type2=-1,ability=0,item=0;
    int form=0; // (its form number in battle, HeartGold's and SoulSilver's: an HG-Engine hack's Mega or regional form)
    uint32_t status=0;bool statusKnown=false;
    std::array<int,4> moves{},pp{};
    // (In battle: attack, defence, special attack, special defence, speed as the battle has them (0: not read),
    // and their stat changes, -6 to +6.)
    std::array<int,5> stat{},stage{};
    // (Its personality value and its trainer's ID, as the battle has them: Platinum's, HeartGold's and SoulSilver's
    // BattlePokemon at +0x68 and +0x74; a wild one carries the player's ID. idKnown: read.)
    uint32_t pid=0,otId=0;bool idKnown=false;
};
// Shiny: the two halves of the trainer's ID and of the personality value, XORed, under 8.
inline bool Shiny(const Battler& m){static const bool test=getenv("SSR_TEST_SHINY")!=nullptr; // (tests: every wild one read taken as shiny)
    if(test&&m.idKnown&&m.species>0)return true;return m.idKnown&&m.species>0&&(((m.otId>>16)^(m.otId&0xFFFF)^(m.pid>>16)^(m.pid&0xFFFF))<8);}
struct Snapshot
{
    bool supported=false,ready=false,dexReady=false,locationLive=false,trainerBattle=false;
    bool shinyCheck=false; // (the battle's Pokemon carry their personality value and ID: SHINY HUNT can tell a shiny)
    bool heartGoldSave=false; // (an HG-Engine hack's save in HeartGold's own layout: see WithoutEngineSave)
    std::string message;
    int map=0,x=0,y=0,exitMap=-1,exitX=-1,exitY=-1,repel=0,invalidSlots=0,badges=0;
    int64_t money=-1; // (the trainer's money; -1 not read)
    std::vector<Mon> party;
    std::vector<Battler> battlers;
    std::vector<Item> items;
    std::vector<bool> seen,caught;
    uint32_t saveBase=0; // (where the save's body is in memory: its flags, for FLY's towns)
};
using Reader=std::function<bool(uint32_t,void*,size_t)>;
// BOXES (from PokeDaisy 1.7.1's DS Boxes tab, GPL 3: its DsBoxes.kt and the save editor's Gen4Layout / Gen5Layout): the
// PC's boxes read from the save the game keeps in memory. A Gen 4 game's PC block sits in the save's body where the save
// file's half has it (Diamond / Pearl 0xC100, Platinum 0xCF2C, right after the general block; HeartGold / SoulSilver
// 0xF700); Black and White and their sequels' live save image is the file's own layout (the box names from +4, the
// boxes 0x1000 apart from +0x400). A box record keeps no level: the level comes from its experience and growth rate.
struct BoxMon {int species=0,item=0,growthLevel=0;uint32_t exp=0,pid=0,otId=0;bool egg=false;std::string nickname;};
struct Box {std::string name;std::vector<BoxMon> mons;};
struct Boxes {bool ok=false;int current=0;std::vector<Box> boxes;};
// One 136-byte box record (PK4 / PK5 without the party part): false for an empty slot or one that does not decode.
inline bool DecodeBoxMon(const uint8_t* raw, bool gen5, BoxMon& out, int maxSpecies=0)
{
    const uint32_t pid=U32(raw), flags=U16(raw+4), checksum=U16(raw+6);
    if(!pid&&!checksum)return false;
    auto valid=[&](const Bytes& b){uint16_t sum=0;for(size_t i=0;i<128;i+=2)sum+=U16(b.data()+i);return sum==checksum;};
    Bytes blocks(raw+8,raw+136);
    if(!(flags&2)){auto d=Crypt(raw+8,128,checksum);if(valid(d))blocks=std::move(d);}
    if(!valid(blocks))return false;
    static const char* orders[]={"ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
        "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"};
    const char* order=orders[((pid>>13)&31)%24];
    const uint8_t* a=blocks.data()+(strchr(order,'A')-order)*32;
    const uint8_t* b=blocks.data()+(strchr(order,'B')-order)*32;
    const uint8_t* c=blocks.data()+(strchr(order,'C')-order)*32;
    out={};out.species=U16(a);
    if(out.species<1||out.species>(maxSpecies>0?maxSpecies:gen5?649:493))return false;
    out.pid=pid;out.item=U16(a+2);out.otId=U32(a+4);out.exp=U32(a+8);out.egg=(U32(b+16)>>30)&1;
    for(int i=0;i<11;i++){uint16_t ch=U16(c+i*2);if(ch==0xFFFF)break;out.nickname+=AsciiChar(ch,gen5);}
    while(!out.nickname.empty()&&out.nickname.back()==' ')out.nickname.pop_back();
    return true;
}
// (The level an amount of experience reaches, by the growth rate: companion_edit.h's ExpForLevel.)
inline int64_t ExpForLevel(int growth,int n);
inline int LevelForExp(int rate,uint32_t exp){int n=1;while(n<100&&ExpForLevel(rate,n+1)<=(int64_t)exp)n++;return n;}
// The boxes of the game's save in memory ([base]: Snapshot::saveBase), or ok false (no save there, a hack's own layout).
inline Boxes ReadBoxes(const Profile& p,uint32_t base,const Reader& read)
{
    Boxes out;
    if(!p.supported||!base)return out;
    const bool gen5=p.gen5;
    const int count=gen5?24:18;
    uint32_t pc=0,first=0,stride=0,names=0,cur=0;int nameChars=0,nameStride=0;
    if(gen5){pc=base;first=0x400;stride=0x1000;names=4;nameStride=0x28;nameChars=10;cur=0;}
    else
    {
        if(p.maxSpecies>493)return out; // (an HG-Engine hack: its own PC block)
        const bool pt=p.party==0x98, hgss=p.hgss;
        pc=base+(hgss?0xF700u:pt?0xCF2Cu:0xC100u);
        if(hgss){first=0;stride=0x1000;cur=0x12000;names=0x12008;}
        else{first=4;stride=30*0x88;cur=0;names=4+18*30*0x88;}
        nameStride=40;nameChars=20;
    }
    std::vector<uint8_t> boxData(stride*count);
    if(!read(pc+first,boxData.data(),boxData.size()))return out;
    std::vector<uint8_t> nameData(nameStride*count);
    if(!read(pc+names,nameData.data(),nameData.size()))return out;
    uint8_t cb[4]={};
    if(read(pc+cur,cb,4))out.current=std::clamp((int)(gen5?cb[0]:U32(cb)),0,count-1);
    int bad=0,blankNames=0;
    for(int b=0;b<count;b++)
    {
        Box box;
        for(int i=0;i<nameChars;i++){uint16_t ch=U16(nameData.data()+b*nameStride+i*2);if(ch==0xFFFF||ch==0)break;box.name+=AsciiChar(ch,gen5);}
        if(box.name.empty())blankNames++;
        for(int s=0;s<30;s++)
        {
            const uint8_t* r=boxData.data()+b*stride+s*136;
            if(!U32(r)&&!U16(r+6))continue;
            BoxMon m;
            if(DecodeBoxMon(r,gen5,m,p.maxSpecies))box.mons.push_back(m);else bad++;
        }
        out.boxes.push_back(std::move(box));
    }
    // (Before a save is loaded the block is blank; a block that is not a PC at all has records whose checksums fail.)
    out.ok=blankNames<count&&bad<=6;
    return out;
}
// (Main memory: 4MB, or 8MB where Fulldex gives Black 2 and White 2 more for the wider map.)
inline bool MainRange(uint32_t at,size_t size) { return at>=0x02000000 && at<0x02800000 && size<=0x02800000-at; }
// Where the save is in memory, for a cart whose addresses are not known: the party's header (its
// size, 6, then how many, 1 to 6) where the save keeps it, with the Pokedex's mark (0xBEEFCAFE) where
// the save keeps that. Looked for at most once a second (Read is called often); kept while it holds.
struct FindSaveState
{
    uint32_t found=0,tries=0;
    uint32_t lastParty=0,lastDex=0,lastPointer=0;
    bool lastGen5=false,hasProfile=false;
    std::vector<uint8_t> scratch;
};
inline FindSaveState& FindSaveCache(){static FindSaveState s;return s;}
inline void ResetFindSave()
{
    auto& st=FindSaveCache();
    st.found=0;st.tries=0;st.hasProfile=false;
}
inline uint32_t FindSave(const Profile& p,const Reader& read)
{
    auto& st=FindSaveCache();
    if(!st.hasProfile||st.lastParty!=p.party||st.lastDex!=p.dex||st.lastPointer!=p.pointer||st.lastGen5!=p.gen5)
    {
        st.found=0;st.tries=0;
        st.lastParty=p.party;st.lastDex=p.dex;st.lastPointer=p.pointer;st.lastGen5=p.gen5;st.hasProfile=true;
    }
    auto holds=[&](uint32_t base)
    {
        if(!MainRange(base,p.dex+8)||!MainRange(base,p.party+8))return false;
        uint8_t head[8],dex[4];
        return read(base+p.party,head,8)&&read(base+p.dex,dex,4)&&U32(head)==6&&U32(head+4)>=1&&U32(head+4)<=6&&U32(dex)==0xBEEFCAFE;
    };
    if(st.found&&holds(st.found))return st.found;
    st.found=0;
    if(st.tries++%2)return 0; // (Read: every half second; a look: once a second)
    const uint32_t chunk=0x40000;
    if(st.scratch.size()<chunk+8)st.scratch.resize(chunk+8);
    for(uint32_t start=0x02000000;start<0x02800000;start+=chunk)
    {
        const size_t n=std::min<uint32_t>(chunk+8,0x02800000-start);
        if(n<8||!read(start,st.scratch.data(),n))continue;
        for(uint32_t o=0;o+8<=n;o+=4)
        {
            if(U32(st.scratch.data()+o)!=6)continue;
            const uint32_t count=U32(st.scratch.data()+o+4);
            if(count<1||count>6)continue;
            const uint32_t base=start+o-p.party; // (the party's place less its offset: where the save starts)
            if(start+o<p.party+0x02000000)continue;
            if(holds(base)){st.found=base;return st.found;}
        }
    }
    return 0;
}
inline Snapshot Read(const Profile& given,const Reader& read)
{
    Profile p=given;
    Snapshot s;s.supported=p.supported;
    if(!p.supported){s.message="NO VERIFIED COMPANION PROFILE FOR THIS VERSION";return s;}
    auto bytes=[&](uint32_t at,size_t count){Bytes v;if(!count||!MainRange(at,count))return v;v.resize(count);if(!read(at,v.data(),count))v.clear();return v;};
    auto pointer=[&](uint32_t at){auto v=bytes(at,4);return v.size()==4?U32(v.data()):0u;};
    uint32_t base=0;
    if(p.pointer)
    {
        base=pointer(p.pointer);
        if(p.gen5){if(!MainRange(base,0x14))base=0;else{base=pointer(base+0x10);if(MainRange(base,0x38))base=pointer(base+0x34);else base=0;}}
        if(MainRange(base, p.gen5?0x24000:0x20000))base+=p.body;else base=0;
        // (A revision that keeps it elsewhere: the party's header not there; looked for instead.)
        if(base){auto head=bytes(base+p.party,4);if(head.size()!=4||U32(head.data())!=6)base=FindSave(p,read);}
    }
    else base=FindSave(p,read);
    if(p.hge&&p.dexBytes==0x700)
    {
        // (An HG-Engine hack's save in HeartGold's own layout: its Pokedex where HeartGold keeps it.)
        auto magic=[&](uint32_t at){auto v=bytes(at,4);return v.size()==4&&U32(v.data())==0xBEEFCAFE;};
        const Profile old=WithoutEngineSave(p);
        if(!base&&!p.pointer)base=FindSave(old,read);
        if(base&&!magic(base+p.dex)&&magic(base+old.dex)){p=old;s.heartGoldSave=true;}
    }
    if(!base){s.message="YOUR TEAM AND BAG SHOW HERE ONCE YOU'RE IN THE GAME";return s;}
    auto head=bytes(base+p.party,8);
    if(head.size()!=8||U32(head.data())!=6||U32(head.data()+4)>6){s.message="PARTY DATA IS NOT READY";return s;}
    int count=U32(head.data()+4),stride=p.gen5?0xDC:0xEC;
    auto party=bytes(base+p.party+8,count*stride);
    if(party.size()!=(size_t)count*stride){s.message="PARTY DATA IS UNAVAILABLE";return s;}
    for(int i=0;i<count;i++){Mon mon;if(DecodeMon(party.data()+i*stride,stride,p.gen5,mon,p.hge,p.maxSpecies)){mon.slot=i;s.party.push_back(mon);}else s.invalidSlots++;}
    s.saveBase=base;
    int slots=0;for(int n:p.pockets)slots+=n;
    auto bag=bytes(base+p.bag,slots*4);
    if(bag.size()==(size_t)slots*4){int slot=0;for(size_t pocket=0;pocket<p.pockets.size();pocket++)for(int i=0;i<p.pockets[pocket];i++,slot++){int id=U16(bag.data()+slot*4),qty=U16(bag.data()+slot*4+2);if(id && qty && id<4096 && qty<=999)s.items.push_back({id,qty,(int)pocket});}}
    auto loc=bytes(base+p.location,0x1C);
    if(loc.size()==0x1C){s.map=p.gen5?U16(loc.data()+4):U32(loc.data());s.x=p.gen5?(int32_t)U32(loc.data()+16)>>16:U32(loc.data()+8);s.y=p.gen5?(int32_t)U32(loc.data()+24)>>16:U32(loc.data()+12);}
    if(!p.gen5)
    {
        auto exit=bytes(base+p.location+0x50,0x14);
        if(exit.size()==0x14){s.exitMap=U32(exit.data());s.exitX=U32(exit.data()+8);s.exitY=U32(exit.data()+12);}
    }
    if(p.gen5)
    {
        auto badge=bytes(base+p.misc+4,1);if(!badge.empty())s.badges=badge[0];
        auto cash=bytes(base+p.misc,4);if(cash.size()==4)s.money=U32(cash.data()); // (PKHeX SAV5: the trainer's money, before the badges)
        uint32_t system=p.system?pointer(p.system):0,data=MainRange(system,0x20)?pointer(system+0x1C):0;
        auto live=MainRange(data,0x124)?bytes(data+0x114,16):Bytes{};
        if(!live.empty())
        {
            // (Only when it looks like a place and a position: a game between screens leaves other things there.)
            const int map=U16(live.data()),x=(int32_t)U32(live.data()+4)>>16,y=(int32_t)U32(live.data()+12)>>16;
            if(map>0&&map<2048&&x>=0&&x<4096&&y>=0&&y<4096){s.map=map;s.x=x;s.y=y;s.locationLive=true;}
        }
    }
    else
    {
        auto trainer=bytes(base+p.trainer,0x20);if(!trainer.empty())s.badges=trainer[0x1A]|(p.hgss?trainer[0x1F]<<8:0);
        if(trainer.size()>=0x18)s.money=U32(trainer.data()+0x14); // (PKHeX SAV4: the trainer's money, at 0x14 in its block)
        const bool hg=p.pointer==0x021D2228;
        uint32_t field=p.pointer?pointer(hg?0x021D4158:0x021C07DC):0,avatar=MainRange(field,0x44)?pointer(field+(hg?0x40:0x3C)):0;
        uint32_t object=MainRange(avatar,0x34)?pointer(avatar+0x30):0;
        auto coordinates=MainRange(object,0x70)?bytes(object+0x64,12):Bytes{};
        uint32_t location=MainRange(field,0x24)?pointer(field+(hg?0x20:0x1C)):0;
        auto current=MainRange(location,0x14)?bytes(location,0x14):Bytes{};
        if(!coordinates.empty()&&!current.empty()){s.map=U32(current.data());s.x=(int32_t)U32(coordinates.data());s.y=(int32_t)U32(coordinates.data()+8);s.locationLive=true;}
    }
    auto repel=p.repel?bytes(base+p.repel,1):Bytes{};if(!repel.empty())s.repel=repel[0];
    const int setBytes=p.gen5?84:64;
    auto dex=bytes(base+p.dex,p.gen5?8+setBytes*5:p.dexBytes);
    if(!dex.empty()&&U32(dex.data())==0xBEEFCAFE){s.dexReady=true;s.seen.resize(p.maxSpecies+1);s.caught.resize(p.maxSpecies+1);auto bit=[&](int at,int id){return (dex[at+(id-1)/8]>>((id-1)%8))&1;};for(int id=1;id<=(p.gen5?std::min(p.maxSpecies,649):p.maxSpecies)&&(p.gen5||4+(id-1)/8<p.dexSeen);id++){bool seen=p.gen5?false:bit(p.dexSeen,id);bool caught=bit(p.gen5?8:4,id);if(p.gen5)for(int set=1;set<=4;set++)seen=seen||bit(8+set*setBytes,id);s.seen[id]=seen||caught;s.caught[id]=caught;}}
    // (A Black 2 hack's later Pokemon: its own sets of bits, a bit for each species by its number,
    // while it says they are loaded, as its own getter reads them.)
    if(s.dexReady&&p.dexExtra&&p.dexExtraBytes>0)
    {
        auto state=bytes(p.dexExtraState,12);auto extra=bytes(p.dexExtra,(size_t)p.dexExtraBytes*5);
        if(state.size()==12&&U32(state.data()+4)&&!U32(state.data()+8)&&extra.size()==(size_t)p.dexExtraBytes*5)
            for(int id=std::max(p.dexExtraFirst,1);id<=p.maxSpecies&&id/8<p.dexExtraBytes;id++)
            {
                auto bit=[&](int set){return (extra[(size_t)set*p.dexExtraBytes+id/8]>>(id%8))&1;};
                const bool caught=bit(0);
                s.caught[id]=caught;s.seen[id]=caught||bit(1)||bit(2)||bit(3)||bit(4);
            }
    }
    // Only battle layouts mapped in the source reference are enabled.
    uint32_t battle=0;
    if(!p.gen5 && (p.pointer==0x021C0794 || p.hgssBattle))
    {
        // (The battle is the field's application while it runs: [[field]+4], its template's start
        // function first. Platinum's checked against its template's own; HeartGold's and SoulSilver's,
        // an HG-Engine hack's too, by the overlay that template loads, the battle's 12 (Heartfelt's
        // battles in a savestate). Its data is the battle system: +0x2C the battle's type, +0x30 its
        // context, hg-engine's include/battle.h as Platinum's.)
        const bool hg=p.hgssBattle;
        s.shinyCheck=true;
        uint32_t fs=pointer(hg?0x021D4158:0x021C07DC),manager=MainRange(fs,4)?pointer(fs):0;
        uint32_t child=MainRange(manager,8)?pointer(manager+4):0;
        if(MainRange(child,0x20)&&(hg?pointer(child+0x0C)==12&&(pointer(child)&1):pointer(child)==pointer(0x020EA358)))
        {
            uint32_t system=pointer(child+0x1C);
            if(MainRange(system,0x34)){battle=pointer(system+0x30);s.trainerBattle=(pointer(system+0x2C)&1)!=0;}
        }
        // (The four battlers' Pokemon at +0x2D40, 0xC0 each: the player's first, the foe's, then the
        // second of each in a double battle. Its ability a byte at 0x27; two at 0x7A in an HG-Engine
        // hack with two-byte abilities, and its form at 0x26's low five bits.)
        auto mons=MainRange(battle,0x2D40+4*0xC0)?bytes(battle+0x2D40,4*0xC0):Bytes{};
        if(!mons.empty())for(int i=0;i<4;i++)
        {
            const auto* b=mons.data()+i*0xC0;BattleDump(b,0xC0,i);Battler m;m.species=U16(b);m.level=b[0x34];m.hp=U32(b+0x4C);m.maxHp=U32(b+0x50);
            m.status=U32(b+0x6C);m.statusKnown=true;
            m.type1=b[0x24];m.type2=b[0x25];m.ability=p.battleAbility16?U16(b+0x7A):b[0x27];m.item=U16(b+0x78);
            if(hg)m.form=b[0x26]&0x1F;
            m.pid=U32(b+0x68);m.otId=U32(b+0x74);m.idKnown=true;
            for(int j=0;j<4;j++){m.moves[j]=U16(b+0x0C+j*2);m.pp[j]=b[0x2C+j];}
            // (BattleMon: attack, defence, speed, sp. attack, sp. defence from +2; the stages from +0x18: HP, attack,
            // defence, speed, sp. attack, sp. defence, accuracy, evasion, 6 for none.)
            m.stat={U16(b+2),U16(b+4),U16(b+8),U16(b+10),U16(b+6)};
            {const int at[5]={0x19,0x1A,0x1C,0x1D,0x1B};for(int j=0;j<5;j++)m.stage[j]=b[at[j]]<=12?b[at[j]]-6:0;}
            if(m.species<1||m.species>p.maxSpecies||m.level<1||m.level>100||m.hp<0||m.maxHp<1||m.hp>m.maxHp)m={};
            s.battlers.push_back(m);
        }
    }
    if(p.gen5 && p.system && p.gen5Battle)
    {
        s.shinyCheck=true;
        uint32_t system=pointer(p.system),procSys=MainRange(system,12)?pointer(system+8):0;
        uint32_t proc=MainRange(procSys,12)?pointer(procSys+8):0;
        uint32_t main=MainRange(proc,0x18)&&pointer(proc+4)==p.battleProc?pointer(proc+0x14):0;
        uint32_t param=MainRange(proc,0x14)?pointer(proc+0x10):0;
        if(MainRange(param,4))s.trainerBattle=pointer(param)!=0;
        auto parties=MainRange(main,0xCC+0x38)?bytes(main+0xCC,0x38):Bytes{};
        if(!parties.empty())for(int client=0;client<2;client++)
        {
            uint32_t member=U32(parties.data()+client*0x1C);auto b=bytes(member,0x140);if(!b.empty())BattleDump(b.data(),0x140,client);Battler m;
            if(!b.empty())
            {
                // (The maximum HP first, then the HP now: a hurt Tepig at 13 of 29 in the savestate.)
                m.species=U16(b.data()+12);m.level=b[0x18];m.maxHp=U16(b.data()+14);m.hp=U16(b.data()+16);
                m.type1=b[0xF8];m.type2=b[0xF9];if(m.type1>=9)m.type1++;if(m.type2>=9)m.type2++;
                m.ability=U16(b.data()+0x16);m.item=U16(b.data()+0x12);
                for(int j=0;j<4;j++){m.moves[j]=U16(b.data()+0x104+j*14);m.pp[j]=b[0x106+j*14];}
                // (Attack, defence, sp. attack, sp. defence, speed from +0xEE; their stages from +0xFC, 6 for none:
                // checked against a level 4 Patrat's and a level 5 Oshawott's possible stats.)
                for(int j=0;j<5;j++){m.stat[j]=U16(b.data()+0xEE + j*2);m.stage[j]=b[0xFC+j]<=12?b[0xFC+j]-6:0;}
                // (Its Pokemon as the party keeps it, at the pointer the battle's copy starts with: its
                // personality value and trainer ID, for SHINY HUNT. A wild one carries the player's ID.)
                const uint32_t src=U32(b.data());
                if(MainRange(src,220)){auto raw=bytes(src,220);Mon whole;
                    if(raw.size()==220&&DecodeMon(raw.data(),raw.size(),true,whole)&&whole.species==m.species){m.pid=whole.personality;m.otId=whole.otId;m.idKnown=true;}}
                if(getenv("SSR_TEST_BATTLEDUMP")&&m.idKnown)fprintf(stderr,"[dump] battler %d: species %d pid %08X id %08X\n",client,m.species,m.pid,m.otId);
                if(m.species<1||m.species>649||m.level<1||m.level>100||m.maxHp<1||m.hp>m.maxHp)m={};
            }
            s.battlers.push_back(m);
        }
    }
    s.ready=true;s.message=s.invalidSlots?"SOME PARTY SLOTS COULD NOT BE VERIFIED":"READ-ONLY SNAPSHOT";
    return s;
}
// POKEMON CENTER (COMPANION, PARTY): one party Pokemon healed in place, as a Pokemon Center does: its
// HP to full, no status, each move's PP to its most (the move's PP and its PP Ups). Its blocks are
// decrypted, changed, given their new checksum and encrypted again; its stats with its personality
// value. One the game is part way through changing (flags), an egg, or one that does not check out,
// is left alone. True when anything changed.
inline bool HealMon(uint8_t* raw,size_t length,const std::function<int(int)>& basePP)
{
    if(length<236&&length!=0xDC)return false;
    const uint32_t pid=U32(raw),flags=U16(raw+4),checksum=U16(raw+6);
    if(flags&3)return false;
    auto sum=[](const Bytes& b){uint16_t t=0;for(size_t i=0;i<128;i+=2)t+=U16(b.data()+i);return t;};
    Bytes blocks=Crypt(raw+8,128,checksum);
    if(sum(blocks)!=checksum)return false;
    static const char* orders[]={"ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
        "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"};
    const char* order=orders[((pid>>13)&31)%24];
    uint8_t* b=blocks.data()+(strchr(order,'B')-order)*32;
    if((U32(b+16)>>30)&1)return false; // (an egg)
    Bytes stats=Crypt(raw+136,length-136,pid);
    const int level=stats[4],hp=U16(stats.data()+6),maxHp=U16(stats.data()+8);
    if(level<1||level>100||maxHp<1||maxHp>999||hp>maxHp)return false;
    bool changed=false;
    for(int j=0;j<4;j++)
    {
        const int move=U16(b+j*2);
        if(move<=0)continue;
        const int base=basePP(move);
        if(base<=0)continue;
        const int most=base*(5+std::min<int>(b[12+j],3))/5;
        if(b[8+j]!=most){b[8+j]=(uint8_t)most;changed=true;}
    }
    if(hp!=maxHp){stats[6]=(uint8_t)maxHp;stats[7]=(uint8_t)(maxHp>>8);changed=true;}
    if(U32(stats.data())!=0){stats[0]=stats[1]=stats[2]=stats[3]=0;changed=true;}
    if(!changed)return false;
    const uint16_t fresh=sum(blocks);
    raw[6]=(uint8_t)fresh;raw[7]=(uint8_t)(fresh>>8);
    const Bytes enc=Crypt(blocks.data(),128,fresh),encStats=Crypt(stats.data(),stats.size(),pid);
    std::copy(enc.begin(),enc.end(),raw+8);
    std::copy(encStats.begin(),encStats.end(),raw+136);
    return true;
}
// MOVE REMINDER (COMPANION, a party Pokemon): a move put in a slot, its PP full and no PP Ups, the
// blocks given their new checksum. False for an egg or one that does not check out.
inline bool SetMonMove(uint8_t* raw,size_t length,int slot,int move,int pp)
{
    if(slot<0||slot>3||move<=0||length<0xDC)return false;
    const uint32_t pid=U32(raw),flags=U16(raw+4),checksum=U16(raw+6);
    if(flags&3)return false;
    auto sum=[](const Bytes& b){uint16_t t=0;for(size_t i=0;i<128;i+=2)t+=U16(b.data()+i);return t;};
    Bytes blocks=Crypt(raw+8,128,checksum);
    if(sum(blocks)!=checksum)return false;
    static const char* orders[]={"ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
        "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"};
    const char* order=orders[((pid>>13)&31)%24];
    uint8_t* b=blocks.data()+(strchr(order,'B')-order)*32;
    if((U32(b+16)>>30)&1)return false;
    b[slot*2]=(uint8_t)move;b[slot*2+1]=(uint8_t)(move>>8);b[8+slot]=(uint8_t)std::max(1,std::min(pp,64));b[12+slot]=0;
    const uint16_t fresh=sum(blocks);
    raw[6]=(uint8_t)fresh;raw[7]=(uint8_t)(fresh>>8);
    const Bytes enc=Crypt(blocks.data(),128,fresh);
    std::copy(enc.begin(),enc.end(),raw+8);
    return true;
}
// The party, healed: how many changed (0: all were well already), -1 when the party could not be read.
using Writer=std::function<bool(uint32_t,const void*,size_t)>;
inline int HealParty(Profile p,bool heartGoldSave,uint32_t base,const Reader& read,const Writer& write,const std::function<int(int)>& basePP)
{
    if(heartGoldSave)p=WithoutEngineSave(p);
    if(!base)return -1;
    Bytes head(8);
    if(!read(base+p.party,head.data(),8)||U32(head.data())!=6||U32(head.data()+4)>6)return -1;
    const int count=U32(head.data()+4),stride=p.gen5?0xDC:0xEC;
    Bytes party((size_t)count*stride);
    if(count<=0||!read(base+p.party+8,party.data(),party.size()))return -1;
    int healed=0;
    for(int i=0;i<count;i++)if(HealMon(party.data()+(size_t)i*stride,stride,basePP))healed++;
    if(healed&&!write(base+p.party+8,party.data(),party.size()))return -1;
    return healed;
}
// One party Pokemon (its place in the party) changed by edit and written back; false if it could not be.
inline bool EditPartyMon(Profile p,bool heartGoldSave,uint32_t base,const Reader& read,const Writer& write,int index,const std::function<bool(uint8_t*,size_t)>& edit)
{
    if(heartGoldSave)p=WithoutEngineSave(p);
    if(!base)return false;
    Bytes head(8);
    if(!read(base+p.party,head.data(),8)||U32(head.data())!=6||U32(head.data()+4)>6)return false;
    const int count=U32(head.data()+4),stride=p.gen5?0xDC:0xEC;
    if(index<0||index>=count)return false;
    Bytes raw(stride);
    const uint32_t at=base+p.party+8+(uint32_t)index*stride;
    if(!read(at,raw.data(),raw.size())||!edit(raw.data(),raw.size()))return false;
    return write(at,raw.data(),raw.size());
}
inline const char* Status(uint32_t status)
{
    if(status&7)return "ASLEEP";
    if(status&0x88)return "POISONED";
    if(status&0x10)return "BURNED";
    if(status&0x20)return "FROZEN";
    if(status&0x40)return "PARALYSED";
    return "OK";
}
}
