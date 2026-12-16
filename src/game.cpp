#include "game.h"
#include "abi.h"
#include "platform.h"
#include "native_blocks.h"
#include <detours.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace native {
Game game;
namespace {
using Method=void(__thiscall*)(void*);
using TemplateMethod=void(__thiscall*)(void*,void*);
using ReadBlockMethod=bool(__thiscall*)(void*,OriginalBlock*,void*);
using InitPositionsMethod=void(__thiscall*)(void*,bool);
using DrawBlockMethod=void(__thiscall*)(void*,OriginalBlock*,bool);
Method prepare=nullptr, memorial=nullptr;
TemplateMethod readTemplate=nullptr;
ReadBlockMethod readBlock=nullptr;
InitPositionsMethod initPositions=nullptr;
DrawBlockMethod drawBlock=nullptr;
void* building=nullptr;
void* nativeRoot=nullptr;
std::vector<NativeColumnPair> columnPairs;
srcstats::Snapshot* buildingSnapshot=nullptr;
int cachedPlayerCount=-1;
#ifdef SRCSTATS_NATIVE_TESTING
bool (*resolveOverride)()=nullptr;
#endif

// L4D2 2.2.4.3 client.dll, SHA-256 recorded in platform.cpp. These are RVAs,
// never absolute process addresses. CHudElement and EditablePanel differ by 0x38.
constexpr size_t kCollection=0x1e0;
struct CachedPlayer {
    int character;
    bool local,bot,placeholder,active,firstOut;
    char name[32];
    char pad[3];
    int stats[64];
    unsigned friendsId;
};
static_assert(sizeof(CachedPlayer)==0x130);
static_assert(offsetof(CachedPlayer,stats)==0x2c);
static_assert(offsetof(CachedPlayer,friendsId)==0x12c);

template<class T> T Function(size_t rva) { return reinterpret_cast<T>(game.base+rva); }
const char* KvString(void* kv,const char* key,const char* fallback="") {
    return Function<const char*(__thiscall*)(void*,const char*,const char*)>(0x3d6a00)(kv,key,fallback);
}
void* KvFirst(void* kv) { return Function<void*(__thiscall*)(void*)>(0x3d4ea0)(kv); }
void* KvNext(void* kv) { return Function<void*(__thiscall*)(void*)>(0x3d4eb0)(kv); }
const char* KvName(void* kv) { return Function<const char*(__thiscall*)(void*)>(0x3d4be0)(kv); }

constexpr const char* kStatNames[]={
    "STAT_LEAST_FRIENDLY_FIRE","STAT_TOTAL_INFECTED_KILLED","STAT_MOST_SPECIAL_INFECTED_KILLED",
    "STAT_MOST_SAVES","STAT_LEAST_DAMAGE_TAKEN","STAT_LEAST_INCAPS","STAT_MOST_TANK_DAMAGE",
    "STAT_MOST_WITCH_DAMAGE","STAT_MOST_HEADSHOTS","STAT_MOST_INFECTED_KILLED","STAT_MOST_PROTECTS",
    "STAT_MOST_ACCURATE","STAT_MOST_DEATHS","STAT_MOST_MEDKITS_USED","STAT_MOST_PILLS_USED",
    "STAT_MOST_MOLOTOVS_USED","STAT_MOST_PIPEBOMBS_USED","STAT_MOST_BOOMER_BILES_USED",
    "STAT_MOST_ADRENALINES_USED","STAT_MOST_DEFIBRILLATORS_USED","STAT_MOST_HUNTERS_KILLED",
    "STAT_MOST_BOOMERS_KILLED","STAT_MOST_SMOKERS_KILLED","STAT_MOST_CHARGERS_KILLED",
    "STAT_MOST_JOCKEYS_KILLED","STAT_MOST_SPITTERS_KILLED","STAT_MOST_WITCHES_KILLED",
    "STAT_MOST_TANKS_KILLED","STAT_MOST_COMMON_INFECTED_KILLED","STAT_MOST_WITCH_DISTURBANCES",
    "STAT_MOST_HEAL_OTHER","STAT_MOST_PILLS_SHARED","STAT_MOST_HEADSHOT_PERCENT","STAT_MOST_MELEE_KILLS"};
int StatType(const char* name) {
    for(int i=0;i<34;++i) if(strcmp(name,kStatNames[i])==0) return i;
    if(strcmp(name,"STAT_DIFFICULTY")==0) return 61;
    if(strcmp(name,"STAT_MISSION_TIME")==0) return 62;
    if(strcmp(name,"STAT_RESTARTS")==0) return 63;
    return -1;
}
std::wstring Character(int character) {
    // Internal survivor types >=8 are mapped by the client's own helper.
    const auto token=Function<const char*(__cdecl*)(int)>(0x286650)(character);
    return game.Localize(token);
}
std::wstring CastLabel(int character) {
    int external=Function<int(__cdecl*)(int)>(0x286600)(character);
    constexpr const char* tokens[]={"L4D360UI_Loading_As_Nick","L4D360UI_Loading_As_Rochelle",
        "L4D360UI_Loading_As_Coach","L4D360UI_Loading_As_Ellis","L4D360UI_Loading_As_Bill",
        "L4D360UI_Loading_As_Zoey","L4D360UI_Loading_As_Francis","L4D360UI_Loading_As_Louis"};
    return external>=0&&external<8 ? game.Localize(tokens[external]):L"";
}
bool Resolve() {
#ifdef SRCSTATS_NATIVE_TESTING
    if(resolveOverride) return resolveOverride();
#endif
    game.surface=*reinterpret_cast<void**>(game.base+0x88b8f4);
    game.localize=*reinterpret_cast<void**>(game.base+0x88b900);
    game.engine=*reinterpret_cast<void**>(game.base+0x735e3c);
    if(!game.surface || !game.localize || !game.engine) return false;
    // The native renderer handles drawing; this plugin only needs text sizes.
    const auto surfaceBase=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"vguimatsurface.dll"));
    if(!surfaceBase) return false;
    constexpr std::pair<size_t,size_t> surfaceSlots[]={{66,0x8670},{72,0x8770}};
    auto table=*static_cast<std::uintptr_t**>(game.surface);
    for(const auto& slot:surfaceSlots) if(table[slot.first]!=surfaceBase+slot.second) {
        Log("unsupported surface vtable slot %zu; retaining original stats",slot.first);return false;
    }
    return true;
}
srcstats::Snapshot Snapshot(void* root,void* kv) {
    srcstats::Snapshot result;
    const char* map=VCall<const char*>(game.engine,53);
    result.map=map?map:"unknown"; result.timestamp=Timestamp();
    auto collection=static_cast<unsigned char*>(root)+kCollection;
    const int count=At<int>(collection,0x10),capacity=At<int>(collection,8);
    auto data=At<CachedPlayer*>(collection,4);
    if(!At<bool>(collection,0) || count<0 || count>64 || capacity<count || capacity>4096 || !Readable(data,sizeof(CachedPlayer)*static_cast<size_t>(count))) {
        if(count==0 && At<bool>(collection,0)) { /* valid empty roster */ }
        else throw std::runtime_error("stat collection layout check failed");
    }
    for(int i=0;i<std::min(count,static_cast<int>(kNativePlayers));++i) {
        const auto& raw=data[i];
        if(!memchr(raw.name,0,sizeof(raw.name))) throw std::runtime_error("unterminated cache name");
        srcstats::Player p;
        p.character=raw.character; p.local=raw.local; p.bot=raw.bot; p.placeholder=raw.placeholder;
        p.active=raw.active; p.firstOut=raw.firstOut; p.friendsId=raw.friendsId;
        p.name=raw.bot&&!raw.placeholder?Character(raw.character):Wide(raw.name);
        p.cast=CastLabel(raw.character);
        if(raw.bot&&!raw.placeholder) p.cast=game.Localize(raw.character==1?"#L4D360UI_Loading_As_Herself":"#L4D360UI_Loading_As_Himself");
        if(!p.active) p.cast+=L" ("+game.Localize("#L4D_Deceased")+L")";
        // Init populates only survivor/infected highlight indices 0..56.
        // The trailing game-stat slots in the native cache are uninitialized.
        p.stats.fill(INT_MIN); std::copy(raw.stats,raw.stats+57,p.stats.begin());
        if(raw.stats[1]!=INT_MIN) result.totalKills+=raw.stats[1];
        result.players.push_back(std::move(p));
    }
    srcstats::Block memorialBlock; memorialBlock.id="memorial"; memorialBlock.memorial=true;
    auto first=std::find_if(result.players.begin(),result.players.end(),[](const auto& p){return p.firstOut&&p.active;});
    if(first!=result.players.end()) {
        memorialBlock.title=game.Localize("#L4D360UI_FirstSurvivorOut_Fmt");
        auto pos=memorialBlock.title.find(L"%s1"); if(pos!=std::wstring::npos) memorialBlock.title.replace(pos,3,first->name);
    } else {
        for(size_t i=0;i<result.players.size();++i) if(!result.players[i].active) memorialBlock.rows.push_back({i,L""});
        memorialBlock.title=game.Localize(memorialBlock.rows.empty()?"#L4D_Scenario_Finale_Won":"#L4D_InMemoryOf");
    }
    result.blocks.push_back(std::move(memorialBlock));
    srcstats::Block actors; actors.id="cast";actors.title=game.Localize("#L4D360UI_Survivors");actors.header=true;
    for(size_t i=0;i<result.players.size();++i) actors.rows.push_back({i,result.players[i].cast});
    result.blocks.push_back(std::move(actors));

    unsigned guard=0;
    for(void* entry=kv?KvFirst(kv):nullptr;entry && guard++<256;entry=KvNext(entry)) {
        const char* kind=KvName(entry);
        const char* type=KvString(entry,"type");
        const auto title=game.Localize(KvString(entry,"title"));
        int statType=StatType(type);
        if(_stricmp(kind,"statblock")==0) {
            if(statType<0 || statType>=34) continue;
            srcstats::StatSpec spec;
            spec.type=statType; spec.id=type; spec.title=title;
            spec.descending=statType!=0&&statType!=4&&statType!=5&&statType!=12;
            spec.percent=strchr(KvString(entry,"format","%d"),'%') && strstr(KvString(entry,"format","%d"),"%%");
            result.blocks.push_back(srcstats::BuildStatBlock(result,spec));
        } else if(_stricmp(kind,"statline")==0) {
            if(statType<61) continue;
            // Only GetGameStat is safe here: it writes a bounded string and never
            // calls the fixed-eight-player GetTeamStat path.
            std::array<unsigned char,0x2a4> stat{};
            bool ok=Function<bool(__thiscall*)(void*,void*,int)>(0x26d190)(collection,stat.data(),statType);
            if(ok) {srcstats::Block b; b.id=type;b.title=title;b.value=game.Localize(reinterpret_cast<const char*>(stat.data()));result.blocks.push_back(std::move(b));}
        } else {
            srcstats::Block b; b.id="header_"+std::to_string(guard);b.title=title;b.header=true;result.blocks.push_back(std::move(b));
        }
    }
    srcstats::Block tagline;tagline.id="total_kills";
    auto total=std::to_wstring(result.totalKills);
    for(int i=static_cast<int>(total.size())-3;i>0;i-=3) total.insert(static_cast<size_t>(i),1,L',');
    tagline.title=game.Localize("#L4D_Stat_Tagline");
    auto pos=tagline.title.find(L"%s1"); if(pos!=std::wstring::npos) tagline.title.replace(pos,3,total);
    result.blocks.push_back(std::move(tagline));
    Log("native snapshot: map=%s cached=%d shown=%zu blocks=%zu",result.map.c_str(),count,result.players.size(),result.blocks.size());
    return result;
}

void __fastcall PrepareHook(void* root,void*) {
    nativeRoot=nullptr;columnPairs.clear();
    if(!Readable(root,0x5a8) || At<int>(root,0x2a8)!=0 || !Resolve()) {prepare(root);return;}
    nativeRoot=root;building=root;cachedPlayerCount=-1;
    prepare(root);
    if(cachedPlayerCount>=0) At<int>(root,kCollection+0x10)=cachedPlayerCount;
    building=nullptr;
    buildingSnapshot=nullptr;
}
void __fastcall MemorialHook(void* root,void*) {
    if(building==root) {
        // Init has just cached the survivor roster. The native memorial, cast
        // and total-kills paths all assume an eight-entry result. Limit only
        // this local build, then restore the full cache on PrepareContent exit.
        const int count=At<int>(root,kCollection+0x10);
        if(count>=0 && count<=64) {
            cachedPlayerCount=count;
            At<int>(root,kCollection+0x10)=std::min(count,static_cast<int>(kNativePlayers));
        }
    }
    memorial(root);
}
void __fastcall TemplateHook(void* root,void*,void* kv) {
    if(building!=root) {readTemplate(root,kv);return;}
    srcstats::Snapshot snapshot;
    try {
        snapshot=Snapshot(root,kv);
        buildingSnapshot=&snapshot;
    } catch(const std::exception& e) {
        Log("native snapshot unavailable: %s",e.what());
    }
    readTemplate(root,kv);
    buildingSnapshot=nullptr;
    const int count=At<int>(root,0x1d8);
    Log("native four-row columns built: blocks=%d pairs=%zu duration=%.1f",count,columnPairs.size(),At<float>(root,0x26c));
    if(!snapshot.timestamp.empty()) Save(snapshot);
}

void SetNativeText(wchar_t (&target)[256],const std::wstring& text) {
    wcsncpy_s(target,text.c_str(),_TRUNCATE);
    const auto length=wcslen(target);
    if(length>0 && target[length-1]>=0xd800 && target[length-1]<=0xdbff) target[length-1]=0;
}
bool __fastcall ReadBlockHook(void* root,void*,OriginalBlock* output,void* kv) {
    if(building!=root) return readBlock(root,output,kv);
    if(!buildingSnapshot) return false;
    const char* type=KvString(kv,"type");
    const auto& snapshot=*buildingSnapshot;
    const auto entry=std::find_if(snapshot.blocks.begin(),snapshot.blocks.end(),[&](const auto& b){return b.id==type;});
    if(entry==snapshot.blocks.end() || entry->rows.empty()) return false;
    const auto styles=At<unsigned char*>(root,0x1b8);
    const int styleCount=At<int>(root,0x1c4);
    if(output->style<0 || output->style>=styleCount || !Readable(styles,static_cast<std::size_t>(styleCount)*0x24)) return false;
    const unsigned font=*reinterpret_cast<unsigned*>(styles+output->style*0x24);
    std::vector<OriginalLine> rows;
    for(const auto& row:entry->rows) {
        if(rows.size()==kNativePlayers) break;
        if(row.player>=snapshot.players.size()) continue;
        const auto& player=snapshot.players[row.player];
        OriginalLine line;
        SetNativeText(line.name,player.name);SetNativeText(line.value,row.value);
        line.color=At<unsigned>(root,player.local?0x260:0x25c);
        int tall=0;
        VCall<void>(game.surface,72,font,static_cast<const wchar_t*>(line.name),&line.nameWidth,&tall);
        VCall<void>(game.surface,72,font,static_cast<const wchar_t*>(line.value),&line.valueWidth,&tall);
        rows.push_back(line);
    }
    auto native=SplitNativeRanking(*output,rows);
    if(!native.count) return false;
    if(native.count==2) {
        auto vector=static_cast<unsigned char*>(root)+0x1cc;
        const auto first=static_cast<std::size_t>(At<int>(root,0x1d8));
        Function<int(__thiscall*)(void*,int,const void*)>(0x2c2550)(vector,static_cast<int>(first),&native.blocks[0]);
        columnPairs.push_back({first,first+1});
    }
    *output=native.blocks[native.count-1];
    return true;
}
bool NativeBlocksAvailable(void* root) {
    if(root!=nativeRoot || At<int>(root,0x2a8)!=0 || columnPairs.empty()) return false;
    const int count=At<int>(root,0x1d8);
    return count>0 && count<1024 && Readable(At<OriginalBlock*>(root,0x1cc),
        sizeof(OriginalBlock)*static_cast<std::size_t>(count));
}
void __fastcall InitPositionsHook(void* root,void*,bool recalc) {
    initPositions(root,recalc);
    if(!NativeBlocksAvailable(root)) return;
    const int count=At<int>(root,0x1d8),screenTall=At<int>(root,0x210);
    const auto blocks=At<OriginalBlock*>(root,0x1cc);
    const int fontTall=VCall<int>(game.surface,66,At<unsigned>(root,0x56c));
    const float step=static_cast<float>(static_cast<int>(fontTall+At<float>(root,0x270)));
    AlignNativeColumns(blocks,static_cast<std::size_t>(count),columnPairs,step);
    // The original routine computes this from an integer end Y. Recompute it
    // after removing only the extra vertical rows, using the same convention.
    float end=0;
    for(int i=0;i<count;++i) if(!blocks[i].main.preset) {
        const auto& block=blocks[i];
        end=std::max(end,block.count>0?block.players[std::min(block.count,4)-1].y+step:block.main.y+step);
    }
    if(screenTall>0) At<float>(root,0x258)=static_cast<float>(static_cast<int>(end)/screenTall);
}
void __fastcall DrawBlockHook(void* root,void*,OriginalBlock* block,bool last) {
    if(NativeBlocksAvailable(root)) {
        const auto blocks=At<OriginalBlock*>(root,0x1cc);
        const auto count=static_cast<std::size_t>(At<int>(root,0x1d8));
        for(const auto& pair:columnPairs) if(pair.primary<count && pair.continuation<count && block==blocks+pair.continuation) {
            const auto& primary=blocks[pair.primary];
            const auto styles=At<unsigned char*>(root,0x1b8);
            const int styleCount=At<int>(root,0x1c4);
            int gap=24;
            if(primary.style>=0 && primary.style<styleCount && Readable(styles,static_cast<std::size_t>(styleCount)*0x24)) {
                const unsigned font=*reinterpret_cast<unsigned*>(styles+primary.style*0x24);
                gap=std::max(16,VCall<int>(game.surface,66,font));
            }
            // Both value and name positions in the native renderer use half
            // m_screenWide. Temporarily translate that origin for this empty-
            // title continuation, then restore before drawing any other block.
            const int width=At<int>(root,0x20c);
            struct RestoreWidth {void* root;int width;~RestoreWidth(){At<int>(root,0x20c)=width;}} restore{root,width};
            At<int>(root,0x20c)=width+2*NativeColumnAdvance(primary,gap);
            drawBlock(root,block,last);
            return;
        }
    }
    drawBlock(root,block,last);
}
}

bool Game::MenuVisible() const {
    return (engineVgui&&VCall<bool>(engineVgui,2)) || (engine&&VCall<bool>(engine,11));
}
void Game::Command(const char* command) const {if(engine) VCall<void>(engine,7,command);}
std::wstring Game::Localize(const char* token) const {
    if(!token || !*token) return {};
    if(localize) {auto s=VCall<const wchar_t*>(localize,2,token);if(s) return s;}
    return Wide(token);
}
bool Game::Install(HMODULE module) {
    if(!MatchesClient(module)) return false;
    base=reinterpret_cast<std::uintptr_t>(module);
    struct Site {size_t rva;unsigned char bytes[8];};
    constexpr Site sites[]={
        {0x2c3a80,{0x55,0x8b,0xec,0x51,0x53,0x56,0x8b,0xf1}},
        {0x2c2bc0,{0x55,0x8b,0xec,0xb8,0x38,0x29,0x00,0x00}},
        {0x2c3580,{0x55,0x8b,0xec,0xb8,0xd0,0x2b,0x00,0x00}},
        {0x2c16d0,{0x55,0x8b,0xec,0x81,0xec,0xd8,0x03,0x00}},
        {0x2c19b0,{0x55,0x8b,0xec,0x51,0x53,0x56,0x8b,0xf1}},
        {0x2c1b40,{0x55,0x8b,0xec,0x83,0xec,0x08,0x53,0x56}}};
    for(const auto& s:sites) if(memcmp(reinterpret_cast<void*>(base+s.rva),s.bytes,8)!=0) {Log("hook conflict at client+%zx",s.rva);return false;}
    prepare=Function<Method>(0x2c3a80);memorial=Function<Method>(0x2c2bc0);
    readTemplate=Function<TemplateMethod>(0x2c3580);readBlock=Function<ReadBlockMethod>(0x2c16d0);
    initPositions=Function<InitPositionsMethod>(0x2c19b0);drawBlock=Function<DrawBlockMethod>(0x2c1b40);
    if(DetourTransactionBegin()!=NO_ERROR) return false;
    DetourUpdateThread(GetCurrentThread());
    LONG status=NO_ERROR;
    auto attach=[&](auto& target,auto hook){if(status==NO_ERROR) status=DetourAttach(reinterpret_cast<PVOID*>(&target),reinterpret_cast<PVOID>(hook));};
    attach(prepare,PrepareHook);attach(memorial,MemorialHook);attach(readTemplate,TemplateHook);attach(readBlock,ReadBlockHook);
    attach(initPositions,InitPositionsHook);attach(drawBlock,DrawBlockHook);
    if(status!=NO_ERROR) {DetourTransactionAbort();Log("detour attach failed %ld",status);return false;}
    status=DetourTransactionCommit();Log("native-four-row-columns hook transaction status=%ld (original Paint/input retained)",status);return status==NO_ERROR;
}
}
