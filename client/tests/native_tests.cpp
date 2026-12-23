// Exercise the actual native hooks in this private test process. Bridges only
// target an owned scratch allocation, never the user's running game.
#include "../src/game.cpp"
#include <iostream>
#include <limits>

namespace {
void Check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
std::vector<native::OriginalBlock> appended;
endstats::Snapshot fixture;
int sourceCount=0,originalReads=0,originalMemorials=0,originalPrepares=0;
struct DrawnRow {std::wstring name,value;int x=0,valueX=0;float y=0;unsigned color=0;};
std::vector<DrawnRow> drawn;
struct Kv {const char* type;};
struct Surface {void** table;};
void __fastcall Width(void*,void*,unsigned,const wchar_t* text,int* width,int* height) {
    *width=static_cast<int>(wcslen(text))*12;*height=24;
}
int __fastcall FontTall(void*,void*,unsigned) {return 24;}
const char* __fastcall String(void* pointer,void*,const char* key,const char* fallback) {
    return strcmp(key,"type")==0?static_cast<Kv*>(pointer)->type:fallback;
}
int __fastcall Append(void* pointer,void*,int position,const void* block) {
    Check(position==static_cast<int>(appended.size()),"native insertion order");
    const auto& value=*static_cast<const native::OriginalBlock*>(block);
    Check(value.count>=0&&value.count<=4,"unmodified native block never contains more than four rows");
    appended.push_back(value);
    native::At<int>(pointer,0xc)=static_cast<int>(appended.size());
    native::At<native::OriginalBlock*>(pointer,0)=appended.data();
    return position;
}
bool __fastcall OriginalRead(void*,void*,native::OriginalBlock*,void*) {++originalReads;return true;}
void __fastcall OriginalMemorial(void* root,void*) {
    ++originalMemorials;
    Check(native::At<int>(root,0x1f0)==std::min(sourceCount,8),"native memorial and cast see at most eight players");
}
void __fastcall OriginalPrepare(void* root,void*) {
    ++originalPrepares;
    // Simulates the engine initializing the complete survivor cache.
    native::At<int>(root,0x1f0)=sourceCount;
    native::MemorialHook(root,nullptr);
    Check(native::At<int>(root,0x1f0)==std::min(sourceCount,8),"native cast/tagline cannot read past eight-entry result");
    native::buildingSnapshot=&fixture;
    native::OriginalBlock output;
    output.style=0;wcscpy_s(output.main.name,L"死亡数");output.main.nameWidth=36;
    output.main.color=0xffffffff;
    Kv kv{"STAT_MOST_DEATHS"};
    struct Guarded {unsigned before=0x12345678;native::OriginalBlock block;unsigned after=0x87654321;} guard;
    guard.block=output;
    bool ok=native::ReadBlockHook(root,nullptr,&guard.block,&kv);
    Check(guard.before==0x12345678&&guard.after==0x87654321,"native output memory canaries intact");
    if(sourceCount==0) {Check(!ok&&appended.empty(),"empty roster safely omits ranking");return;}
    Check(ok,"native 32-row ranking hook succeeds");
    Append(static_cast<unsigned char*>(root)+0x1cc,nullptr,static_cast<int>(appended.size()),&guard.block);
}
bool Resolve() {return true;}
// A literal model of the original Y initialization and native right-aligned
// row coordinates. The hooks themselves are the production functions above.
void __fastcall OriginalInit(void* root,void*,bool recalc) {
    int y=native::At<int>(root,0x210)-(recalc?123:0);
    const int step=24+static_cast<int>(native::At<float>(root,0x270));
    auto blocks=native::At<native::OriginalBlock*>(root,0x1cc);
    for(int i=0;i<native::At<int>(root,0x1d8);++i) {
        auto& b=blocks[i];if(b.main.preset) continue;
        b.main.y=static_cast<float>(y);
        if(!b.count) y+=step;
        for(int j=0;j<b.count;++j) {b.players[j].y=static_cast<float>(y);y+=step;}
    }
    native::At<float>(root,0x258)=static_cast<float>(y/native::At<int>(root,0x210));
}
void __fastcall OriginalDraw(void* root,void*,native::OriginalBlock* block,bool) {
    int maxWidth=0;
    for(int j=0;j<block->count;++j) maxWidth=std::max(maxWidth,block->players[j].valueWidth);
    block->main.y-=2.5f;
    for(int j=0;j<block->count;++j) {
        auto& p=block->players[j];p.y-=2.5f;
        drawn.push_back({p.name,p.value,native::At<int>(root,0x20c)/2+8+maxWidth+8,
            native::At<int>(root,0x20c)/2+8+maxWidth-p.valueWidth,p.y,p.color});
    }
}
void Bridge(unsigned char* base,std::size_t rva,void* target) {
    unsigned char bytes[]={0xb8,0,0,0,0,0xff,0xe0};
    const auto address=reinterpret_cast<std::uintptr_t>(target);
    std::memcpy(bytes+1,&address,4);std::memcpy(base+rva,bytes,sizeof(bytes));
    FlushInstructionCache(GetCurrentProcess(),base+rva,sizeof(bytes));
}
endstats::Snapshot Fixture(int count) {
    std::vector<endstats::Player> players;
    for(int i=0;i<std::min(count,32);++i) {
        endstats::Player p;p.name=L"幸存者 "+std::to_wstring(i);p.local=i==5;
        p.bot=i==1;p.placeholder=i==2;p.stats.fill(INT_MIN);p.stats[12]=count-i;
        p.stats[11]=i*10;p.stats[1]=100+i;players.push_back(std::move(p));
    }
    return endstats::BuildSnapshot(std::move(players),
        {{12,"STAT_MOST_DEATHS",L"死亡数",false,false},{11,"STAT_MOST_ACCURATE",L"准确度",true,true}},
        "native_test",native::Timestamp());
}
void TestSplit() {
    native::OriginalBlock prototype;prototype.style=3;wcscpy_s(prototype.main.name,L"死亡数");
    for(const std::size_t count:{0u,1u,4u,5u,8u,9u,16u,31u,32u,33u}) {
        std::vector<native::OriginalLine> rows(count);
        for(size_t i=0;i<count;++i) {auto name=L"玩家"+std::to_wstring(i);wcscpy_s(rows[i].name,name.c_str());}
        auto split=native::SplitNativeRanking(prototype,rows);
        Check(split.count==(std::min(count,size_t{32})+3)/4,"one to eight native four-row blocks");
        size_t actual=0;
        for(size_t i=0;i<split.count;++i) {
            const auto& block=split.blocks[i];Check(block.style==3&&block.count<=4,"native style and capacity retained");
            if(i==0) Check(wcscmp(block.main.name,L"死亡数")==0,"title retained on first block");
            else Check(!block.main.name[0]&&!block.main.value[0],"right column has no duplicate heading or extra line");
            for(int j=0;j<block.count;++j) Check(wcscmp(block.players[j].name,rows[actual++].name)==0,"rank ordering preserved across block boundary");
        }
        Check(actual==std::min(count,size_t{32}),"respect 32-row limit");
    }
}
const char* __fastcall Map(void*,void*) {return "test";}
int __cdecl CharacterNumber(int character) {return character;}
const wchar_t* __fastcall Translate(void*,void*,const char* token) {
    return strcmp(token,"#L4D_Stat_Tagline")==0?L"共消灭 %s1 只感染者":L"幸存者";
}
void* __fastcall NoKeys(void*,void*) {return nullptr;}
void __fastcall Footer(void* root,void*,void*) {
    Check(native::At<int>(root,0x1f0)==8,"original template sees bounded cache");
    native::OriginalBlock block;block.style=0;wcscpy_s(block.main.name,L"bad original total");
    Append(static_cast<unsigned char*>(root)+0x1cc,nullptr,static_cast<int>(appended.size()),&block);
}
void __fastcall FullPrepare(void* root,void*) {
    native::At<int>(root,0x1f0)=sourceCount;
    native::MemorialHook(root,nullptr);
    native::OriginalBlock block;block.style=0;
    for(int i=0;i<11;++i) {
        block.main.preset=i==0;
        wcscpy_s(block.main.name,i==2?L" ":L"original");
        Append(static_cast<unsigned char*>(root)+0x1cc,nullptr,i,&block);
    }
    Kv kv{"test"};
    native::TemplateHook(root,nullptr,&kv);
}
std::string payload;
Surface panel{};
void* __fastcall FindTable(void*,void*,const char* name) {return strcmp(name,"InfoPanel")==0?&panel:nullptr;}
int __fastcall NumStrings(void*,void*) {return 1;}
int __fastcall FindKey(void*,void*,const char* key) {return strcmp(key,"l4n_endstats_v1")==0?0:65535;}
const char* __fastcall GetData(void*,void*,int index,int* bytes) {
    Check(index==0,"valid InfoPanel index");*bytes=static_cast<int>(payload.size()+1);return payload.c_str();
}
void TestFullCache(unsigned char* image,void* root) {
    Bridge(image,0x286600,reinterpret_cast<void*>(&CharacterNumber));
    Bridge(image,0x3d4ea0,reinterpret_cast<void*>(&NoKeys));
    std::array<void*,54> engineTable{};engineTable[53]=reinterpret_cast<void*>(&Map);
    std::array<void*,3> language{};language[2]=reinterpret_cast<void*>(&Translate);
    std::array<void*,4> tables{};tables[3]=reinterpret_cast<void*>(&FindTable);
    std::array<void*,13> info{};info[3]=reinterpret_cast<void*>(&NumStrings);
    info[11]=reinterpret_cast<void*>(&GetData);info[12]=reinterpret_cast<void*>(&FindKey);
    Surface engine{engineTable.data()},localize{language.data()},container{tables.data()};panel.table=info.data();
    native::game.engine=&engine;native::game.localize=&localize;
    native::prepare=reinterpret_cast<native::Method>(&FullPrepare);
    native::readTemplate=reinterpret_cast<native::TemplateMethod>(&Footer);
    sourceCount=32;
    std::vector<native::CachedPlayer> players(sourceCount);
    for(int i=0;i<sourceCount;++i) {
        auto& p=players[i];p.friendsId=100+i;p.active=i!=30;p.local=i==31;
        sprintf_s(p.name,"survivor %d",i);p.stats[1]=p.stats[28]=100000000;
    }
    players.back().stats[1]=players.back().stats[28]=-1;
    native::At<bool>(root,0x1e0)=true;
    native::At<native::CachedPlayer*>(root,0x1e4)=players.data();
    native::At<int>(root,0x1e8)=sourceCount;
    payload="SS1|test|1\n1,1,131,0,0";
    for(int k=0;k<34;++k) payload+=k==1 || k==9 || k==28?",90000":",0";
    payload+="\n";
    for(bool useTable:{false,true}) {
        native::testTables=useTable?&container:nullptr;
        appended.clear();native::At<int>(root,0x1d8)=0;
        native::PrepareHook(root,nullptr);
        Check(appended.size()==37 && std::wstring(appended[1].main.name)==L"survivor 30","memorial includes late player");
        Check(std::wstring(appended[35].main.name)==L"survivor 31" && appended[35].main.color==0xff00ffff,"full native cast");
        const auto& footer=appended.back().main;
        std::wstring expected=useTable?L"共消灭 3,100,090,000 只感染者":L"共消灭 3,100,065,535 只感染者";
        Check(footer.name==expected && footer.nameWidth==static_cast<int>(expected.size())*12,"corrected native footer text and width");
        Check(native::At<int>(root,0x1f0)==32,"roster count restored after template");
    }
    native::testTables=nullptr;native::game.engine=native::game.localize=nullptr;
}
void TestHooks() {
    auto image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x400000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    Check(image!=nullptr,"scratch image allocated");
    Bridge(image,0x3d6a00,reinterpret_cast<void*>(&String));
    Bridge(image,0x2c2550,reinterpret_cast<void*>(&Append));
    native::game.base=reinterpret_cast<std::uintptr_t>(image);
    std::array<void*,73> table{};table[72]=reinterpret_cast<void*>(&Width);table[66]=reinterpret_cast<void*>(&FontTall);Surface surface{table.data()};
    native::game.surface=&surface;native::resolveOverride=Resolve;
    native::prepare=reinterpret_cast<native::Method>(&OriginalPrepare);
    native::memorial=reinterpret_cast<native::Method>(&OriginalMemorial);
    native::readBlock=reinterpret_cast<native::ReadBlockMethod>(&OriginalRead);
    native::initPositions=reinterpret_cast<native::InitPositionsMethod>(&OriginalInit);
    native::drawBlock=reinterpret_cast<native::DrawBlockMethod>(&OriginalDraw);
    alignas(4) std::array<unsigned char,0x600> root{};
    std::array<unsigned char,0x24> styles{};*reinterpret_cast<unsigned*>(styles.data())=88;
    native::At<unsigned char*>(root.data(),0x1b8)=styles.data();native::At<int>(root.data(),0x1c4)=1;
    native::At<unsigned>(root.data(),0x25c)=0xffffffff;native::At<unsigned>(root.data(),0x260)=0xff00ffff;
    native::At<int>(root.data(),0x20c)=2560;native::At<int>(root.data(),0x210)=1600;
    native::At<float>(root.data(),0x270)=5;native::At<unsigned>(root.data(),0x56c)=88;
    for(int count:{0,1,4,5,8,9,12,13,16,24,31,32,33}) {
        sourceCount=count;fixture=Fixture(count);appended.clear();native::At<int>(root.data(),0x1d8)=0;
        native::PrepareHook(root.data(),nullptr);
        Check(native::At<int>(root.data(),0x1f0)==count,"full game cache restored after native screen preparation");
        Check(native::building==nullptr&&native::buildingSnapshot==nullptr,"native build context cleared");
        size_t index=0;
        for(const auto& block:appended) for(int j=0;j<block.count;++j) {
            const auto& row=fixture.blocks[0].rows[index++];const auto& player=fixture.players[row.player];
            const auto& line=block.players[j];
            Check(line.name==player.name&&line.value==row.value,"native screen exactly matches exported ranking");
            Check(line.color==(player.local?0xff00ffff:0xffffffff),"native local-player highlight retained");
            Check(line.nameWidth>0&&line.valueWidth>0,"native widths measured for renderer");
        }
        Check(index==fixture.players.size(),"native engine receives complete list");
        Check(native::columnPairs.size()==(index+3)/8,"right column paired with the original first four rows");
        if(count) {
            native::OriginalBlock footer;footer.style=0;wcscpy_s(footer.main.name,L"合计");
            Append(root.data()+0x1cc,nullptr,static_cast<int>(appended.size()),&footer);
            const auto title=std::wstring(appended[0].main.name);
            for(bool recalc:{false,true,false}) {
                native::InitPositionsHook(root.data(),nullptr,recalc);
                const float origin=1600.f-(recalc?123.f:0.f);
                Check(appended[0].main.name==title&&appended[0].main.y==origin,"original title and first-column Y unchanged");
                Check(appended.back().main.y==origin+(index/8*4+std::min(index%8,size_t{4}))*29,
                    "right column adds no height or gap before the following statistic");
                if(count>4) {
                    Check(appended[1].main.y==appended[0].main.y,"right block starts beside first block");
                    for(int j=0;j<appended[1].count;++j) Check(appended[1].players[j].y==appended[0].players[j].y,
                        "rows five through eight align with rows one through four");
                }
            }
            for(int frame=0;frame<120;++frame) {
                drawn.clear();
                for(auto& block:appended) {
                    native::DrawBlockHook(root.data(),nullptr,&block,false);
                    Check(native::At<int>(root.data(),0x20c)==2560,"native screen width restored after every block draw");
                }
                Check(drawn.size()==fixture.players.size(),"native drawing receives every player exactly once");
                for(size_t j=0;j<drawn.size();++j) {
                    const auto& row=fixture.blocks[0].rows[j];const auto& p=fixture.players[row.player];
                    Check(drawn[j].name==p.name&&drawn[j].value==row.value,"native draw order and text retained");
                    Check(drawn[j].color==(p.local?0xff00ffff:0xffffffff),"right-column local highlight unchanged");
                    if(j%8<4) Check(drawn[j].valueX>=1288 && drawn[j].valueX<=1300,"original first-column value origin unchanged");
                    else {
                        Check(drawn[j].y==drawn[j-4].y,"column alignment remains exact while native scrolling advances");
                        Check(drawn[j].valueX>drawn[j-4].x+appended[(j-4)/4].players[j%4].nameWidth,
                            "second column begins after first column's names");
                    }
                }
            }
        }
    }
    for(const auto resolution:{std::pair<int,int>{1024,768},{1920,1080},{2560,1600},{3840,2160}}) {
        sourceCount=32;fixture=Fixture(32);appended.clear();native::At<int>(root.data(),0x1d8)=0;
        for(auto& p:fixture.players) p.name=L"123456789超长玩家名字测试😄😄😄😄😄😄😄😄😄😄";
        native::At<int>(root.data(),0x20c)=resolution.first;native::At<int>(root.data(),0x210)=resolution.second;
        native::PrepareHook(root.data(),nullptr);native::InitPositionsHook(root.data(),nullptr,false);
        drawn.clear();
        for(auto& block:appended) native::DrawBlockHook(root.data(),nullptr,&block,false);
        Check(drawn.size()==32,"32 players retained across resolutions");
        for(size_t j=0;j<32;++j) {
            Check(drawn[j].x+static_cast<int>(drawn[j].name.size())*12<=resolution.first,"full cell fits screen");
            if(j%8>=4) continue;
            Check(drawn[j].valueX>=resolution.first/2+8,"resolution preserves native first-column origin");
            Check(drawn[j+4].y==drawn[j].y&&drawn[j+4].valueX>drawn[j].x,"right column follows native resolution changes");
        }
        Check(native::At<int>(root.data(),0x20c)==resolution.first,"resolution width remains unchanged");
    }
    // Non-stat screens and calls outside the active build retain the engine's
    // own methods; no global four/eight-player ABI patch is installed.
    native::OriginalBlock block;Kv kv{"STAT_MOST_DEATHS"};
    const int priorReads=originalReads;
    Check(native::ReadBlockHook(root.data(),nullptr,&block,&kv),"outside build delegates to original reader");
    Check(originalReads==priorReads+1,"original reader invoked exactly once");
    native::At<int>(root.data(),0x2a8)=1;sourceCount=8;fixture=Fixture(8);appended.clear();
    const int priorPrepares=originalPrepares;
    native::PrepareHook(root.data(),nullptr);
    Check(originalPrepares==priorPrepares+1&&originalReads>priorReads+1,"credits prepare bypasses plugin population");
    Check(native::nativeRoot==nullptr&&native::columnPairs.empty(),"credits clear stale column layout context");
    native::building=nullptr;native::buildingSnapshot=nullptr;native::resolveOverride=nullptr;
    native::At<int>(root.data(),0x2a8)=0;native::resolveOverride=Resolve;
    TestFullCache(image,root.data());native::resolveOverride=nullptr;
    VirtualFree(image,0,MEM_RELEASE);
}
}
int main() {
    try {TestSplit();TestHooks();std::cout<<"native four-row columns: PASS (ABI, original first column, right-column X/Y, scrolling, resize, cache restore, credits, cast, InfoPanel, footer)\n";return 0;}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
