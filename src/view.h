#pragma once
#include "srcstats/core.h"
#ifdef SRCSTATS_TESTING
#include <windows.h>
#endif
namespace native {
void StartView(void* crawl, srcstats::Snapshot snapshot, float templateTime, float delay, float separation);
void PaintView(void* panel);
void StopView();
bool OwnsPanel(void* panel);
bool ViewActive();
#ifdef SRCSTATS_TESTING
namespace testing {
void SetFocused(bool focused);
void SetInteractive(bool enabled);
LRESULT Input(UINT message,WPARAM wp=0,LPARAM lp=0);
double Offset();
double MinOffset();
double MaxOffset();
double Remaining();
bool Paused();
bool Dragging();
bool IsInteractive();
bool Finished();
void Advance(double seconds);
srcstats::Rect Scrollbar();
srcstats::Rect Thumb();
srcstats::Rect ResumeButton();
} // namespace testing
#endif
}
