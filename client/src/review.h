#pragma once
#include <windows.h>
#include <cstddef>
#include <vector>
#include "native_blocks.h"

namespace native {
// The native last block remains the server's completion clock. The reader
// moves independently once E has been pressed, even after LevelShutdown.
struct Reader {
    double position=0, target=0, limit=0, speed=0, hold=0;
    bool engaged=false, paused=false, detached=false;
    void Layout(double distance,double pixelsPerSecond);
    void Pause(double nativePosition);
    void Resume();
    void Scroll(double pixels);
    void Advance(double seconds);
    double Offset(bool footer) const;
    bool Finished() const {return !paused && hold>=6;}
};

void ResetReview();
void PrepareReview(void* root,const OriginalBlock* blocks,std::size_t count,
                   const std::vector<NativeColumnPair>& pairs,bool recalc,
                   unsigned (*styleFont)(void*,int));
using DrawMethod=void(__thiscall*)(void*,OriginalBlock*,bool);
bool DrawReview(void* root,OriginalBlock* block,bool last,DrawMethod draw);
void DrawHint(void* root);
void RecordNativeScroll(void* root,const OriginalBlock* block);
}
