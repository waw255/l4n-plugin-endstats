#include "native_blocks.h"
#include <algorithm>
namespace native {
NativeBlocks SplitNativeRanking(const OriginalBlock& prototype,const std::vector<OriginalLine>& ranked) {
    NativeBlocks result;
    const auto count=std::min(ranked.size(),endstats::kMaxPlayers);
    if(count==0) return result;
    result.count=(count+3)/4;
    result.blocks.resize(result.count);
    result.blocks[0].main=prototype.main;
    for(std::size_t i=0;i<result.count;++i) result.blocks[i].style=prototype.style;
    for(std::size_t i=0;i<count;++i) {
        auto& block=result.blocks[i/4];
        block.players[i%4]=ranked[i];
        ++block.count;
    }
    return result;
}
float AlignNativeColumns(OriginalBlock* blocks,std::size_t count,
                         const std::vector<NativeColumnPair>& pairs,float lineStep) {
    if(!blocks || lineStep<=0) return 0;
    float removed=0;
    for(std::size_t i=0;i<count;++i) {
        auto& block=blocks[i];
        if(block.main.preset) continue;
        auto pair=std::find_if(pairs.begin(),pairs.end(),[&](const auto& p){
            return p.continuation==i && p.primary<i && p.primary<count &&
                blocks[p.primary].count==4 && block.count>0 && block.count<=4;
        });
        if(pair!=pairs.end()) {
            const auto& primary=blocks[pair->primary];
            block.main.y=primary.main.y;
            for(int j=0;j<block.count;++j) block.players[j].y=primary.players[j].y;
            removed+=block.count*lineStep;
        } else {
            block.main.y-=removed;
            for(int j=0;j<std::clamp(block.count,0,4);++j) block.players[j].y-=removed;
        }
    }
    return removed;
}
int NativeColumnAdvance(const OriginalBlock& primary,int gap) {
    int nameWidth=0,valueWidth=0;
    for(int j=0;j<std::clamp(primary.count,0,4);++j) {
        nameWidth=std::max(nameWidth,primary.players[j].nameWidth);
        valueWidth=std::max(valueWidth,primary.players[j].valueWidth);
    }
    // Native right-aligned rows draw names after the widest value plus 8px.
    return nameWidth+valueWidth+8+std::max(0,gap);
}
}
