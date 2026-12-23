#pragma once
#include "endstats/core.h"
#include <cstddef>
#include <vector>

namespace native {
constexpr std::size_t kTeamStatCapacity=8;
// Binary layouts consumed by the game's existing stats-crawl renderer.
// Leave their fixed capacities and strides unchanged.
struct OriginalLine {
    wchar_t name[256]{},value[256]{};
    int nameWidth=0,valueWidth=0;
    unsigned color=0xffffffff;
    float y=0;
    bool preset=false,active=false;
    char padding[2]{};
};
struct OriginalBlock {OriginalLine main,players[4];int style=-1,count=0;};
static_assert(sizeof(OriginalLine)==0x414);
static_assert(sizeof(OriginalBlock)==0x146c);
static_assert(offsetof(OriginalBlock,style)==0x1464);
static_assert(offsetof(OriginalBlock,count)==0x1468);

struct NativeBlocks {
    std::vector<OriginalBlock> blocks;
    std::size_t count=0;
};
// Each output block fits the unmodified engine's four-row ABI. The first block
// retains the original title and positions; each pair forms a band of up to eight ranks.
NativeBlocks SplitNativeRanking(const OriginalBlock& prototype,
                               const std::vector<OriginalLine>& ranked);
struct NativeColumnPair {std::size_t primary=0,continuation=0;};
// Called after the original layout method: remove continuation-only vertical
// space and align its four rows to the original first column. Returns removed Y.
float AlignNativeColumns(OriginalBlock* blocks,std::size_t count,
                         const std::vector<NativeColumnPair>& pairs,float lineStep);
int NativeColumnAdvance(const OriginalBlock& primary,int gap);
}
