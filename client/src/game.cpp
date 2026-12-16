#include "game.h"
#include "abi.h"
#include "bridge.h"
#include "platform.h"
#include "native_blocks.h"
#include "review.h"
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
void* testTables=nullptr;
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
    game.engineVgui=Interface(L"engine.dll","VEngineVGui001");
    const auto surfaceBase=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"vguimatsurface.dll"));
    if(!surfaceBase) return false;
    constexpr std::pair<size_t,size_t> surfaceSlots[]={{66,0x8670},{72,0x8770}};
    auto table=*static_cast<std::uintptr_t**>(game.surface);
    for(const auto& slot:surfaceSlots) if(table[slot.first]!=surfaceBase+slot.second) {
        Log("unsupported surface vtable slot %zu; retaining original stats",slot.first);return false;
    }
    return true;
}
size_t MergeServerStats(srcstats::Snapshot& snapshot,void* container) {
    if(!container) return 0;
    auto table=VCall<void*>(container,3,"InfoPanel");
    if(!table) return 0;
    const int index=VCall<int>(table,12,"l4n_srcstats_v1");
    if(index<0 || index>=VCall<int>(table,3)) return 0;
    int bytes=0;
    const auto data=VCall<const char*>(table,11,index,&bytes);
    if(bytes<2 || bytes>15000 || !Readable(data,bytes) || data[bytes-1]!=0) return 0;
    return srcstats::MergeScores(snapshot,{data,static_cast<size_t>(bytes-1)},
        [](int user){return VCall<int>(game.engine,9,user);});
}
srcstats::Snapshot Snapshot(void* root,void* kv) {
    srcstats::Snapshot result;
    const char* map=VCall<const char*>(game.engine,53);
    result.map=map?map:"unknown"; result.timestamp=Timestamp();
    auto collection=static_cast<unsigned char*>(root)+kCollection;
    // Only the original GetTeamStat path is capped. Its backing vector is unchanged.
    const int count=cachedPlayerCount>=0?cachedPlayerCount:At<int>(collection,0x10);
    const int capacity=At<int>(collection,8);
    auto data=At<CachedPlayer*>(collection,4);
    if(!At<bool>(collection,0) || count<0 || count>64 || capacity<count || capacity>4096 ||
       (count && !Readable(data,sizeof(CachedPlayer)*static_cast<size_t>(count)))) {
        throw std::runtime_error("stat collection layout check failed");
    }
    for(int i=0;i<std::min(count,static_cast<int>(srcstats::kMaxPlayers));++i) {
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
        srcstats::RepairNativeKills(p);
        result.players.push_back(std::move(p));
    }
    if(Config().useServerStats) {
#ifdef SRCSTATS_NATIVE_TESTING
        auto tables=testTables;
#else
        auto tables=Interface(L"engine.dll","VEngineClientStringTable001");
#endif
        const auto merged=MergeServerStats(result,tables);
        Log("server rows matched=%zu/%zu",merged,result.players.size());
    }
    for(const auto& p:result.players) result.totalKills+=std::max(0,p.stats[1]);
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
    const auto total=srcstats::FormatKills(result.totalKills);
    tagline.title=game.Localize("#L4D_Stat_Tagline");
    auto pos=tagline.title.find(L"%s1");
    if(pos!=std::wstring::npos) tagline.title.replace(pos,3,total);
    else tagline.title=total;
    result.blocks.push_back(std::move(tagline));
    Log("native snapshot: map=%s cached=%d shown=%zu blocks=%zu",result.map.c_str(),count,result.players.size(),result.blocks.size());
    return result;
}

void __fastcall PrepareHook(void* root,void*) {
    ResetReview();
    nativeRoot=nullptr;columnPairs.clear();
    if(!Readable(root,0x5a8) || At<int>(root,0x2a8)!=0 || !Resolve()) {prepare(root);return;}
    nativeRoot=root;building=root;cachedPlayerCount=-1;
    prepare(root);
    if(cachedPlayerCount>=0) At<int>(root,kCollection+0x10)=cachedPlayerCount;
    cachedPlayerCount=-1;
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
            At<int>(root,kCollection+0x10)=std::min(count,static_cast<int>(kTeamStatCapacity));
        }
    }
    memorial(root);
}
void SetNativeText(wchar_t (&target)[256],const std::wstring& text) {
    wcsncpy_s(target,text.c_str(),_TRUNCATE);
    const auto length=wcslen(target);
    if(length>0 && target[length-1]>=0xd800 && target[length-1]<=0xdbff) target[length-1]=0;
}
unsigned StyleFont(void* root,int style) {
    const auto styles=At<unsigned char*>(root,0x1b8);
    const int count=At<int>(root,0x1c4);
    if(style<0 || style>=count || count>1024 || !Readable(styles,static_cast<size_t>(count)*0x24)) return 0;
    return *reinterpret_cast<unsigned*>(styles+style*0x24);
}
int TextWidth(unsigned font,const wchar_t* text) {
    int width=0,tall=0;
    VCall<void>(game.surface,72,font,text,&width,&tall);
    return width;
}
void AppendNative(void* root,const OriginalBlock& block) {
    auto vector=static_cast<unsigned char*>(root)+0x1cc;
    Function<int(__thiscall*)(void*,int,const void*)>(0x2c2550)(vector,At<int>(root,0x1d8),&block);
}
void ExpandCast(void* root,const srcstats::Snapshot& snapshot) {
    if(snapshot.players.size()<=kTeamStatCapacity || snapshot.blocks.size()<2) return;
    // PrepareMemorial and PrepareCast just produced the preset lines, header,
    // blank and cast members. Borrow the actual theme's three font indices.
    const int count=At<int>(root,0x1d8);
    auto original=At<OriginalBlock*>(root,0x1cc);
    if(count<3 || count>19 || !Readable(original,count*sizeof(OriginalBlock))) return;
    int header=0;
    while(header<count && original[header].main.preset) ++header;
    if(!header || header+1>=count || original[header+1].main.name[0]!=L' ') return;
    for(int i=0;i<count;++i) if(original[i].count) return;
    const int memorialStyle=original[0].style,castStyle=original[header+1].style;
    const unsigned memorialFont=StyleFont(root,memorialStyle),castFont=StyleFont(root,castStyle);
    if(!memorialFont || !castFont) return;
    const auto& memorialRows=snapshot.blocks[0];
    std::vector<OriginalBlock> expanded;
    expanded.reserve(3+memorialRows.rows.size()+snapshot.players.size());
    auto line=[&](int style,unsigned font,const std::wstring& name,bool local=false) -> OriginalLine& {
        auto& block=expanded.emplace_back();block.style=style;
        auto& row=block.main;
        row.color=At<unsigned>(root,local?0x260:0x25c);
        SetNativeText(row.name,name);row.nameWidth=TextWidth(font,row.name);
        return row;
    };
    // Keep short memorials centered. Longer lists scroll with the cast so no
    // name is initially placed above the viewport.
    line(memorialStyle,memorialFont,memorialRows.title);
    for(const auto& r:memorialRows.rows) line(memorialStyle,memorialFont,srcstats::DisplayName(snapshot,r.player));
    const int tall=At<int>(root,0x210),step=VCall<int>(game.surface,66,memorialFont)+4;
    if(step*static_cast<int>(expanded.size())<=tall*3/4) {
        float y=(tall-step*static_cast<int>(expanded.size()))/2.f;
        for(auto& b:expanded) {b.main.preset=true;b.main.y=y;y+=step;}
    }
    expanded.push_back(original[header]);expanded.push_back(original[header+1]);
    for(size_t i=0;i<snapshot.players.size();++i) {
        const auto& p=snapshot.players[i];
        auto& row=line(castStyle,castFont,srcstats::DisplayName(snapshot,i),p.local);
        SetNativeText(row.value,p.cast);row.valueWidth=TextWidth(castFont,row.value);
    }
    if(expanded.size()<static_cast<size_t>(count)) return;
    std::copy_n(expanded.begin(),count,original);
    // Appending can move the game's vector. Do not touch 'original' again.
    for(size_t i=count;i<expanded.size();++i) AppendNative(root,expanded[i]);
}
void ReplaceTagline(void* root,int before,const srcstats::Snapshot& snapshot) {
    const int count=At<int>(root,0x1d8);
    auto blocks=At<OriginalBlock*>(root,0x1cc);
    if(count<=before || count<=0 || count>=1024 || !Readable(blocks,sizeof(OriginalBlock)*count)) return;
    auto& last=blocks[count-1];
    if(last.count || last.main.preset || snapshot.blocks.empty() || snapshot.blocks.back().id!="total_kills") return;
    const unsigned font=StyleFont(root,last.style);
    if(!font) return;
    SetNativeText(last.main.name,snapshot.blocks.back().title);
    last.main.nameWidth=TextWidth(font,last.main.name);
}
void __fastcall TemplateHook(void* root,void*,void* kv) {
    if(building!=root || !kv) {readTemplate(root,kv);return;}
    srcstats::Snapshot snapshot;
    try {
        snapshot=Snapshot(root,kv);
        ExpandCast(root,snapshot);
        buildingSnapshot=&snapshot;
    } catch(const std::exception& e) {
        Log("native snapshot unavailable: %s",e.what());
    }
    const int before=At<int>(root,0x1d8);
    readTemplate(root,kv);
    buildingSnapshot=nullptr;
    if(!snapshot.timestamp.empty()) {
        ReplaceTagline(root,before,snapshot);
        Log("native blocks=%d pairs=%zu duration=%.1f",At<int>(root,0x1d8),columnPairs.size(),At<float>(root,0x26c));
        Save(snapshot);
    }
}
void FitName(OriginalLine& row,unsigned font,int width) {
    if(row.nameWidth<=width) return;
    size_t length=wcslen(row.name);
    while(length && row.nameWidth>width) {
        --length;
        if(length && row.name[length]>=0xdc00 && row.name[length]<=0xdfff) --length;
        row.name[length]=L'…';row.name[length+1]=0;
        row.nameWidth=TextWidth(font,row.name);
    }
}
bool __fastcall ReadBlockHook(void* root,void*,OriginalBlock* output,void* kv) {
    if(building!=root) return readBlock(root,output,kv);
    if(!buildingSnapshot) return false;
    const char* type=KvString(kv,"type");
    const auto& snapshot=*buildingSnapshot;
    const auto entry=std::find_if(snapshot.blocks.begin(),snapshot.blocks.end(),[&](const auto& b){return b.id==type;});
    if(entry==snapshot.blocks.end() || entry->rows.empty()) return false;
    const unsigned font=StyleFont(root,output->style);
    if(!font) return false;
    std::vector<OriginalLine> rows;
    int widestValue=0;
    for(const auto& row:entry->rows) {
        if(rows.size()==srcstats::kMaxPlayers) break;
        if(row.player>=snapshot.players.size()) continue;
        const auto& player=snapshot.players[row.player];
        OriginalLine line;
        SetNativeText(line.name,srcstats::DisplayName(snapshot,row.player));SetNativeText(line.value,row.value);
        line.color=At<unsigned>(root,player.local?0x260:0x25c);
        line.nameWidth=TextWidth(font,line.name);line.valueWidth=TextWidth(font,line.value);
        widestValue=std::max(widestValue,line.valueWidth);
        rows.push_back(line);
    }
    const int gap=std::max(16,VCall<int>(game.surface,66,font));
    const int available=At<int>(root,0x20c)/2-16;
    const int cell=rows.size()>4?(available-gap)/2:available;
    if(available>0) for(auto& row:rows) FitName(row,font,cell-widestValue-8);
    auto native=SplitNativeRanking(*output,rows);
    if(!native.count) return false;
    const auto first=static_cast<size_t>(At<int>(root,0x1d8));
    for(size_t i=0;i+1<native.count;++i) {
        AppendNative(root,native.blocks[i]);
        if(i%2==0) columnPairs.push_back({first+i,first+i+1});
    }
    *output=native.blocks.back(); // ReadStatsTemplate adds the final block itself.
    return true;
}
bool NativeBlocksAvailable(void* root) {
    if(root!=nativeRoot || At<int>(root,0x2a8)!=0) return false;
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
    if(screenTall>0 && !columnPairs.empty()) At<float>(root,0x258)=static_cast<float>(static_cast<int>(end)/screenTall);
    PrepareReview(root,blocks,count,columnPairs,recalc,StyleFont);
}
void __fastcall DrawBlockHook(void* root,void*,OriginalBlock* block,bool last) {
    if(NativeBlocksAvailable(root)) {
        if(DrawReview(root,block,last,drawBlock)) return;
        const auto blocks=At<OriginalBlock*>(root,0x1cc);
        const auto count=static_cast<std::size_t>(At<int>(root,0x1d8));
        for(const auto& pair:columnPairs) if(pair.primary<count && pair.continuation<count && block==blocks+pair.continuation) {
            const auto& primary=blocks[pair.primary];
            const unsigned font=StyleFont(root,primary.style);
            const int gap=font?std::max(16,VCall<int>(game.surface,66,font)):24;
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
    RecordNativeScroll(root,block);
    if(last && root==nativeRoot) DrawHint(root);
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
    status=DetourTransactionCommit();Log("native columns and review hook transaction status=%ld",status);return status==NO_ERROR;
}
}
