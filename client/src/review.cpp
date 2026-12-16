#include "review.h"
#include <algorithm>
#include <cmath>

namespace native {
void Reader::Layout(double distance,double pixelsPerSecond) {
    const double scale=limit>0?distance/limit:0;
    limit=std::max(0.,distance);
    position=std::max(0.,position*scale);
    target=std::max(0.,target*scale);
    speed=std::max(1.,pixelsPerSecond);
}
void Reader::Pause(double nativePosition) {
    if(paused) return;
    if(!engaged) position=std::max(0.,nativePosition);
    target=position;
    hold=0;
    engaged=paused=true;
}
void Reader::Resume() {
    if(!paused) return;
    paused=false;
    target=position;
    hold=0;
}
void Reader::Scroll(double pixels) {
    if(paused) target=std::clamp(target+pixels,0.,std::max(target,limit));
}
double Reader::Offset(bool footer) const {
    // Only the tagline stops at screen center. Rankings keep moving above it.
    return footer?std::min(position,limit):position;
}
void Reader::Advance(double seconds) {
    if(!engaged || seconds<=0 || !std::isfinite(seconds)) return;
    if(paused) {
        position+=(target-position)*(-std::expm1(-19.*seconds));
        if(std::abs(target-position)<.25) position=target;
        return;
    }
    if(Finished()) return;
    const double travel=std::clamp((limit-position)/speed,0.,seconds);
    position+=seconds*speed;
    target=position;
    hold+=seconds-travel;
}
}
