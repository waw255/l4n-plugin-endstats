#include "bridge.h"
#include "platform.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs=std::filesystem;
using namespace srcstats;
namespace {
void Check(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
void TestBots(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    std::string packet{std::istreambuf_iterator<char>(input),{}};
    Check(packet.size()==2502,"31-bot server fixture, no NUL or CRLF");
    Snapshot s;s.map="maps/C5M5_BRIDGE.bsp";
    for(int n:{0,3,1,2,3,0,2,3,3,1,3,2,1,2,3,3,0,0,3,3,2,2,3,0,2,3,1,1,0,3,2}) {
        Player p;p.bot=true;p.character=n;p.stats[1]=42;s.players.push_back(p);
    }
    auto live=[](int id){return id==64?31:id-32;};
    Check(!MergeScores(s,packet,[](int){return 0;}) && s.players[0].stats[1]==42,"stale bot slots");
    Check(MergeScores(s,packet,live)==31,"real SourceMod rows failed to match");
    auto result=BuildSnapshot(s.players,{{1,"total",L"Total"}},s.map,"test");
    Check(result.totalKills==65540 && result.blocks[0].rows.size()==31 && result.blocks[0].rows[0].value==L"65540","16-bit extension, rank and total");
    s.players[0].character=2;
    Check(!MergeScores(s,packet,live),"mismatched roster fallback");
}
std::string Packet(unsigned count,bool duplicate=false) {
    std::string data="SS1|test|"+std::to_string(count)+"\n";
    for(unsigned slot=1;slot<=count;++slot) {
        data+=std::to_string(slot)+","+std::to_string(100+slot)+","+std::to_string(3000000000u+(duplicate?1:slot))+",0,1";
        for(int k=0;k<34;++k) data+=","+std::to_string(k==1 || k==9 || k==28?slot*10000000:0);
        data+="\n";
    }
    return data;
}
void TestAccounts() {
    Snapshot s;s.map="test";
    for(unsigned i=32;i;--i) {
        Player p;p.name=L"同名";p.friendsId=3000000000u+i;p.character=1;p.stats[1]=45;
        s.players.push_back(p);
    }
    Check(DisplayName(s,31)==L"[32] 同名" && s.players.back().name==L"同名","duplicate display labels preserve names");
    auto packet=Packet(32);
    auto invalid=packet;invalid[invalid.find("10000000")]='2';
    for(auto bad:{packet.substr(0,packet.size()-1),packet+"!",Packet(33),invalid,Packet(2,true),std::string(15000,'1')}) {
        Check(!MergeScores(s,bad,{}) && s.players.back().stats[1]==45,"invalid packet partially applied");
    }
    s.map="wrong";Check(!MergeScores(s,packet,{}),"stale map");s.map="test";
    Check(MergeScores(s,packet,{})==32,"Steam ID match on reversed roster");
    for(int i=0;i<32;++i) Check(s.players[i].stats[1]==(32-i)*10000000,"wrong account received score");
    auto total=BuildSnapshot(s.players,{},"test","test").totalKills;
    Check(total==5280000000LL && FormatKills(total)==L"5,280,000,000","64-bit totals");
    s.players[0].friendsId=s.players[1].friendsId;
    Check(MergeScores(s,packet,{})==30,"ambiguous Steam ID");
    Player p;p.stats[28]=-1;p.stats[20]=-32768;p.stats[21]=2;
    RepairNativeKills(p);
    Check(p.stats[28]==65535 && p.stats[2]==32770 && p.stats[1]==98305 && p.stats[9]==98305,"class counter recovery");
    Player missing;missing.stats.fill(INT_MIN);RepairNativeKills(missing);
    Check(missing.stats[1]==INT_MIN,"unavailable stats");
}
void TestReports(const fs::path& packaged) {
    auto defaults=native::LoadSettings(packaged);
    Check(fs::exists(packaged) && !defaults.autoSave && !defaults.log && defaults.maxRecords==365 && defaults.useServerStats,"package defaults");
    auto root=fs::temp_directory_path()/("SrcStats-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    Check(fs::create_directory(root),"fresh temp directory");
    auto dir=root/"reports",ini=root/"test.ini";
    Snapshot s;s.map="a/b";s.timestamp="2026-12-15T10:00:01.000";
    Check(!native::SaveReport(s,dir,defaults) && !fs::exists(dir),"save disabled by default");
    std::ofstream(ini)<<"[SrcStats]\nAutoSave=1\nLog=1\nUseServerStats=0\nMaxRecords=2\n";
    auto configured=native::LoadSettings(ini);
    Check(configured.autoSave && configured.log && !configured.useServerStats && configured.maxRecords==2,"INI overrides");
    std::ofstream(ini)<<"[SrcStats]\nAutoSave=2\nLog=-1\nMaxRecords=0\n";
    auto invalid=native::LoadSettings(ini);
    Check(!invalid.autoSave && !invalid.log && invalid.maxRecords==365,"invalid config fallback");
    fs::create_directory(dir);
    const auto html=ToHtml(s),json=ToJson(s);
    std::ofstream(dir/"2025-10-10T10-10-10-000_other.html")<<"unrelated";
    std::ofstream(dir/"2025-10-10T10-10-10-000_other.json",std::ios::binary)<<json;
    std::ofstream(dir/"2025-10-10T10-10-10-000_single.html",std::ios::binary)<<html;
    for(int i=0;i<365;++i) {
        auto name="2026-12-15T10-00-00-"+std::to_string(1000+i).substr(1)+"_a_b";
        std::ofstream(dir/(name+".json"),std::ios::binary)<<json;
        std::ofstream(dir/(name+".html"),std::ios::binary)<<html;
    }
    defaults.autoSave=true;
    Check(native::SaveReport(s,dir,defaults),"366th save");
    for(auto ext:{".json",".html"}) {
        Check(!fs::exists(dir/(std::string("2026-12-15T10-00-00-000_a_b")+ext)),"oldest pair removed");
        Check(fs::exists(dir/(std::string("2026-12-15T10-00-00-001_a_b")+ext)),"remaining pairs retained");
    }
    Check(std::distance(fs::directory_iterator(dir),{})==733,"365 pairs and three unrelated files");
    Check(native::SaveReport(s,dir,configured) && fs::exists(dir/"2026-12-15T10-00-01-000_a_b_1.json"),"same timestamp protected");
    Check(std::distance(fs::directory_iterator(dir),{})==7 && fs::exists(dir/"2025-10-10T10-10-10-000_single.html"),"custom limit, preserve incomplete records");
    fs::remove_all(root);
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        Check(argc==3,"expected packet and INI");
        TestBots(argv[1]);TestAccounts();TestReports(fs::absolute(argv[2]));
        std::cout<<"PASS: 31 bots, 32 accounts, fallback, overflow, INI, 365 record retention\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
