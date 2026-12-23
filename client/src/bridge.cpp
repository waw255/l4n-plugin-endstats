#include "bridge.h"
#include <algorithm>
#include <charconv>
#include <climits>

namespace endstats {
namespace {
struct Score {
    int slot, user, bot, character;
    uint32_t account;
    std::array<int,34> stats;
};
template<class T> bool Number(std::string_view& data, T& value, char delimiter) {
    const auto end=data.data()+data.size();
    const auto token=std::from_chars(data.data(),end,value);
    if(token.ec!=std::errc{} || token.ptr==end || *token.ptr!=delimiter) return false;
    data.remove_prefix(token.ptr-data.data()+1);
    return true;
}
std::string MapName(std::string_view name) {
    name.remove_prefix(name.find_last_of("/\\")+1);
    std::string result(name);
    for(auto& c:result) if(c>='A' && c<='Z') c+='a'-'A';
    if(result.size()>4 && result.substr(result.size()-4)==".bsp") result.resize(result.size()-4);
    return result;
}
}
size_t MergeScores(Snapshot& snapshot,std::string_view data,const SlotLookup& lookup) {
    if(data.size()>14999 || data.substr(0,4)!="SS1|") return 0;
    data.remove_prefix(4);
    auto split=data.find('|');
    if(!split || split>255 || MapName(snapshot.map)!=MapName(data.substr(0,split))) return 0;
    data.remove_prefix(split+1);
    size_t count=0;
    if(!Number(data,count,'\n') || !count || count>kMaxPlayers) return 0;
    std::vector<Score> rows(count);
    for(size_t i=0;i<count;++i) {
        auto& r=rows[i];
        if(!Number(data,r.slot,',') || !Number(data,r.user,',') || !Number(data,r.account,',') ||
           !Number(data,r.bot,',') || !Number(data,r.character,',') || r.user<=0 || r.slot<1 ||
           r.slot>64 || (r.bot!=0 && r.bot!=1) || (i && rows[i-1].slot>=r.slot)) return 0;
        for(size_t j=0;j<i;++j) if(rows[j].user==r.user || (r.account && rows[j].account==r.account)) return 0;
        auto& v=r.stats;
        for(size_t k=0;k<v.size();++k) if(!Number(data,v[k],k==33?'\n':',') || v[k]<0) return 0;
        int64_t specials=0;
        for(int k=20;k<=27;++k) specials+=v[k];
        if(v[2]!=specials || v[1]!=v[9] || v[1]!=specials+v[28] || v[11]>100 || v[32]>100) return 0;
    }
    if(!data.empty()) return 0;
    auto& players=snapshot.players;
    // Both the game's cache and the server walk survivor slots in ascending order.
    // Trust positional fallback only for complete, live, matching rosters.
    bool ordered=lookup && players.size()==count;
    for(size_t i=0;ordered && i<count;++i) {
        const auto& r=rows[i];const auto& p=players[i];
        ordered=(r.bot!=0)==p.bot && r.character==p.character && lookup(r.user)==r.slot &&
            (p.bot || !r.account || !p.friendsId || r.account==p.friendsId);
    }
    // A row already identified by account cannot also be borrowed by an
    // anonymous player at the same position in a partially reordered list.
    for(size_t i=0;ordered && i<count;++i) {
        if(rows[i].bot || !rows[i].account) continue;
        for(size_t j=0;j<count;++j) if(i!=j && !players[j].bot && players[j].friendsId==rows[i].account) ordered=false;
    }
    size_t merged=0;
    for(size_t i=0;i<players.size();++i) {
        auto& p=players[i];
        const Score* score=nullptr;
        if(!p.bot && p.friendsId) {
            if(std::count_if(players.begin(),players.end(),[&](const auto& q){return !q.bot && q.friendsId==p.friendsId;})!=1) continue;
            for(const auto& r:rows) if(!r.bot && r.account==p.friendsId) score=&r;
        }
        if(!score && ordered && (p.bot || !p.friendsId || !rows[i].account)) score=&rows[i];
        if(!score) continue;
        std::copy(score->stats.begin(),score->stats.end(),p.stats.begin());
        if(score->account) p.friendsId=score->account;
        ++merged;
    }
    return merged;
}
void RepairNativeKills(Player& p) {
    auto& v=p.stats;
    // The client sums signed 16-bit class counters *after* decoding them.
    // Repair the individual classes, leaving wider, already valid values intact.
    int64_t specials=0;
    if(std::any_of(v.begin()+20,v.begin()+29,[](int n){return n<SHRT_MIN;})) return;
    bool repaired=false;
    for(int i=20;i<=28;++i) {
        if(v[i]<0) {v[i]+=65536;repaired=true;}
        if(i!=28) specials+=v[i];
    }
    if(repaired && specials+v[28]<=INT_MAX) {
        v[2]=static_cast<int>(specials);
        v[1]=v[9]=v[2]+v[28];
    }
}
std::wstring FormatKills(std::int64_t kills) {
    auto text=std::to_wstring(kills);
    for(int i=static_cast<int>(text.size())-3;i>0;i-=3) text.insert(static_cast<size_t>(i),1,L',');
    return text;
}
}
