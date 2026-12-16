#include "view.h"
#include "game.h"
#include "abi.h"
#include "platform.h"
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <utility>

namespace native {
namespace {
using Clock=std::chrono::steady_clock;
struct View {
    void* root=nullptr;
    srcstats::Snapshot snapshot;
    srcstats::Layout layout;
    srcstats::Scroll scroll;
    HWND window=nullptr;
    WNDPROC previous=nullptr;
    UINT_PTR timer=0;
    int width=0,height=0,fontTall=24;
    unsigned font=0;
    bool active=false,interactive=false,dragging=false,thumbDrag=false,notified=false,subclassInstalled=false;
    bool cursorWasLocked=true,cursorWasVisible=false,cursorStateSaved=false;
    int dragY=0;
    double dragOffset=0;
    float templateTime=57,delay=0,separation=5;
    srcstats::Rect bar,thumb,resume,status,scrollHint,skipHint;
    float toolbarBottom=0;
    Clock::time_point last;
} view;
constexpr UINT_PTR kTimer=0x53524353;
#ifdef SRCSTATS_TESTING
bool testFocused=false;
#endif

int TextWidth(const std::wstring& text) {
    int w=0,h=0;
    VCall<void>(game.surface,72,view.font,text.c_str(),&w,&h);
    return w;
}
std::wstring Ellipsis(const std::wstring& text,int width) {
    if(width<=0) return {};
    if(TextWidth(text)<=width) return text;
    const std::wstring mark=L"…";
    if(TextWidth(mark)>width) return {};
    size_t left=0,right=text.size();
    while(left<right) {
        size_t middle=(left+right+1)/2;
        if(TextWidth(text.substr(0,middle)+mark)<=width) left=middle;else right=middle-1;
    }
    // Never cut between UTF-16 surrogate halves.
    if(left>0 && text[left-1]>=0xd800 && text[left-1]<=0xdbff) --left;
    return text.substr(0,left)+mark;
}
void Fill(srcstats::Rect r,int red,int green,int blue,int alpha=255) {
    VCall<void>(game.surface,11,red,green,blue,alpha);
    VCall<void>(game.surface,12,static_cast<int>(r.x),static_cast<int>(r.y),static_cast<int>(r.x+r.w),static_cast<int>(r.y+r.h));
}
void Text(const std::wstring& full,srcstats::Rect r,bool local=false,int align=0,int alpha=255) {
    if(r.y < -view.fontTall || r.y>view.height || r.w<=0) return;
    auto text=Ellipsis(full,static_cast<int>(r.w));
    int x=static_cast<int>(r.x);
    if(align==1) x+=std::max(0,static_cast<int>(r.w)-TextWidth(text))/2;
    if(align==2) x+=std::max(0,static_cast<int>(r.w)-TextWidth(text));
    VCall<void>(game.surface,17,view.font);
    VCall<void>(game.surface,19,local?255:245,local?255:245,local?70:245,alpha);
    VCall<void>(game.surface,20,x,static_cast<int>(r.y));
    VCall<void>(game.surface,22,text.c_str(),static_cast<int>(text.size()),0);
}
srcstats::Rect OnScreen(srcstats::Rect r) {r.y-=static_cast<float>(view.scroll.Offset());return r;}

BOOL CALLBACK FindWindow(HWND hwnd,LPARAM param) {
    DWORD process=0; GetWindowThreadProcessId(hwnd,&process);
    if(process==GetCurrentProcessId() && IsWindowVisible(hwnd) && GetWindow(hwnd,GW_OWNER)==nullptr) {
        *reinterpret_cast<HWND*>(param)=hwnd;return FALSE;
    }
    return TRUE;
}
bool Focused() {
#ifdef SRCSTATS_TESTING
    return testFocused;
#else
    DWORD process=0; GetWindowThreadProcessId(GetForegroundWindow(),&process);
    return process==GetCurrentProcessId();
#endif
}
void ReleaseDrag() {
    if(view.dragging && GetCapture()==view.window) ReleaseCapture();
    view.dragging=false;view.thumbDrag=false;
}
void Interactive(bool enabled) {
    if(!game.surface) return;
    if(!enabled) {
        ReleaseDrag();
        if(view.interactive) {
            VCall<void>(game.surface,49,false); // SetCursorAlwaysVisible
            // Restore a hidden cursor BEFORE locking: SetCursor is ignored
            // once the material surface's cursor lock is engaged.
            if(Focused() && !game.MenuVisible()) {
                VCall<void>(game.surface,48,static_cast<unsigned>(view.cursorWasVisible?2:1));
                if(view.cursorWasLocked) VCall<void>(game.surface,59);
            }
        }
    } else {
        if(!view.interactive) {
            if(!view.cursorStateSaved) {
                view.cursorWasLocked=VCall<bool>(game.surface,101);
                view.cursorWasVisible=VCall<bool>(game.surface,50);
                view.cursorStateSaved=true;
            }
            // This is a push/pop counter in VGUI, not an idempotent setter.
            VCall<void>(game.surface,49,true);
        }
        VCall<void>(game.surface,58); // UnlockCursor
        VCall<void>(game.surface,48,static_cast<unsigned>(2)); // dc_arrow
    }
    view.interactive=enabled;
}
bool ValidScreen() {
    return view.active && Readable(view.root,0x5a8) && At<int>(view.root,0x2a8)==0 && game.engine && VCall<bool>(game.engine,27);
}
void CALLBACK Timer(HWND,UINT,UINT_PTR,DWORD) {
    if(!ValidScreen()) {StopView();return;}
    if(!Focused() || game.MenuVisible()) Interactive(false);
}
void Coords(LPARAM lparam,int& x,int& y) {
    RECT client{}; GetClientRect(view.window,&client);
    x=GET_X_LPARAM(lparam);y=GET_Y_LPARAM(lparam);
    if(client.right>0) x=MulDiv(x,view.width,client.right);
    if(client.bottom>0) y=MulDiv(y,view.height,client.bottom);
}
LRESULT CALLBACK WindowProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    auto previous=view.previous;
    if(message==WM_NCDESTROY) {
        StopView();view.window=nullptr;view.previous=nullptr;view.subclassInstalled=false;
        return previous?CallWindowProcW(previous,window,message,wp,lp):DefWindowProcW(window,message,wp,lp);
    }
    const bool enabled=view.active&&view.interactive&&Focused()&&!game.MenuVisible();
    if(message==WM_KILLFOCUS || message==WM_CANCELMODE) Interactive(false);
    if(message==WM_CAPTURECHANGED) {view.dragging=false;view.thumbDrag=false;}
    if(enabled) {
        int x=0,y=0;Coords(lp,x,y);
        if(message==WM_MOUSEWHEEL) {
            view.scroll.ScrollBy(-static_cast<double>(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA*(view.fontTall+view.separation)*3);
            return 0;
        }
        if(message==WM_LBUTTONDOWN) {
            if(view.resume.Contains(static_cast<float>(x),static_cast<float>(y))&&view.scroll.Paused()) {view.scroll.Resume();view.last=Clock::now();return 0;}
            view.scroll.Seek(view.scroll.Offset());
            view.dragging=true;view.thumbDrag=view.bar.Contains(static_cast<float>(x),static_cast<float>(y));
            view.dragY=y;view.dragOffset=view.scroll.Offset();
            if(view.thumbDrag && !view.thumb.Contains(static_cast<float>(x),static_cast<float>(y))) {
                const double fraction=std::clamp((y-view.bar.y-view.thumb.h/2)/(view.bar.h-view.thumb.h),0.f,1.f);
                view.scroll.Seek(view.scroll.MinOffset()+fraction*(view.scroll.MaxOffset()-view.scroll.MinOffset()));
                view.dragOffset=view.scroll.Offset();
            }
            SetCapture(window);return 0;
        }
        if(message==WM_MOUSEMOVE && view.dragging) {
            const double delta=y-view.dragY;
            if(view.thumbDrag) view.scroll.Seek(view.dragOffset+delta/std::max(1.f,view.bar.h-view.thumb.h)*(view.scroll.MaxOffset()-view.scroll.MinOffset()));
            else view.scroll.Seek(view.dragOffset-delta);
            return 0;
        }
        if(message==WM_LBUTTONUP) {ReleaseDrag();return 0;}
        if(message==WM_LBUTTONDBLCLK || message==WM_RBUTTONDOWN || message==WM_RBUTTONUP || message==WM_MBUTTONDOWN || message==WM_MBUTTONUP) return 0;
        if(message==WM_SETCURSOR) {SetCursor(LoadCursorW(nullptr,IDC_ARROW));return TRUE;}
    }
    return previous?CallWindowProcW(previous,window,message,wp,lp):DefWindowProcW(window,message,wp,lp);
}
void InstallInput() {
    if(!view.window || !IsWindow(view.window)) {
        view.window=nullptr;EnumWindows(FindWindow,reinterpret_cast<LPARAM>(&view.window));
    }
    if(!view.window) {Log("game HWND unavailable; mouse input disabled");return;}
    if(!view.subclassInstalled) {
        SetLastError(0);
        auto previous=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(view.window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(WindowProc)));
        if(!previous && GetLastError()!=0) {Log("window subclass failed: %lu",GetLastError());return;}
        view.previous=previous;view.subclassInstalled=true;
    }
    view.timer=SetTimer(view.window,kTimer,50,Timer);
}
void Relayout() {
    srcstats::LayoutOptions options;
    options.width=static_cast<float>(view.width)-24;
    options.lineHeight=static_cast<float>(view.fontTall);
    options.rowGap=view.separation;
    options.blockGap=view.fontTall*1.1f;
    options.margin=std::max(20.f,view.width*.025f);
    options.measureText=[](const std::wstring& text){return static_cast<float>(TextWidth(text));};
    view.layout=srcstats::BuildLayout(view.snapshot,options);
    auto baseline=view.snapshot;
    // The template's four-player layout defines the speed. Extra horizontal
    // columns never accelerate it; the actual height determines duration.
    for(auto& block:baseline.blocks) if(block.rows.size()>4) block.rows.resize(4);
    auto four=srcstats::BuildLayout(baseline,options);
    double speed=(view.height+four.lastCenter-view.height*.5)/std::max(1.f,view.templateTime);
    if(view.width==0) speed=30;
    if(view.layout.height==0) speed=30;
    view.scroll.Configure(view.layout.height,view.height,std::max(1.,speed),view.delay,view.layout.lastCenter);
}
void DrawBlocks() {
    int alpha=static_cast<int>(255*view.scroll.Alpha());
    for(const auto& placement:view.layout.blocks) {
        const auto& block=view.snapshot.blocks[placement.block];
        auto r=OnScreen(placement.title);
        const bool center=block.value.empty() && (block.rows.empty()||block.rows.size()>4||block.header||block.memorial);
        const auto contentText=[&](const std::wstring& text,srcstats::Rect bounds,bool local,int alignment){
            // Reserve the toolbar. Never show a partially obscured line or a
            // faint heading underneath its controls.
            if(bounds.y>=view.toolbarBottom) Text(text,bounds,local,alignment,alpha);
        };
        contentText(block.title,r,false,center?1:2);
        if(!block.value.empty()) contentText(block.value,OnScreen(placement.value),false,0);
        std::array<int,8> columnValueWidths{};
        for(const auto& cell:placement.cells) if(cell.column<columnValueWidths.size()) {
            columnValueWidths[cell.column]=std::max(columnValueWidths[cell.column],TextWidth(block.rows[cell.row].value));
        }
        for(const auto& cell:placement.cells) {
            const auto& row=block.rows[cell.row];
            if(row.player>=view.snapshot.players.size()) continue;
            const auto& player=view.snapshot.players[row.player];
            auto bounds=OnScreen(cell.bounds);bounds.w-=10;
            if(block.id=="cast") contentText(player.name+L" "+row.value,bounds,player.local,block.rows.size()<=4?1:0);
            else if(block.memorial) contentText(player.name,bounds,player.local,block.rows.size()<=4?1:0);
            else {
                const int valueWidth=columnValueWidths[cell.column];
                auto valueRect=bounds;valueRect.w=static_cast<float>(valueWidth+4);
                contentText(row.value,valueRect,player.local,2);
                bounds.x+=valueWidth+8;bounds.w-=valueWidth+8;
                contentText(player.name,bounds,player.local,0);
            }
        }
    }
}
constexpr const wchar_t* kScrollHint=L"滚轮 / 拖动查看";
constexpr const wchar_t* kSkipHint=L"空格投票跳过";
void ArrangeControls() {
    const float pad=std::max(12.f,view.height*.015f);
    const float gap=std::max(8.f,view.fontTall*.4f);
    const float right=view.width-24.f-pad;
    const float buttonWidth=TextWidth(L"继续自动滚动")+pad*2;
    view.status={pad,pad,std::max(0.f,right-pad-buttonWidth-gap),static_cast<float>(view.fontTall)};
    view.resume={right-buttonWidth,pad,buttonWidth,view.fontTall+gap};
    const float hintY=pad+view.resume.h+gap;
    const float scrollWidth=TextWidth(kScrollHint)+view.fontTall*.5f;
    const float skipWidth=TextWidth(kSkipHint)+view.fontTall*.5f;
    view.scrollHint={pad,hintY,scrollWidth,static_cast<float>(view.fontTall)};
    view.skipHint={pad+scrollWidth+view.fontTall,hintY,skipWidth,static_cast<float>(view.fontTall)};
    if(view.skipHint.x+skipWidth>right) {
        view.skipHint.x=pad;view.skipHint.y+=view.fontTall+gap;
    }
    view.toolbarBottom=view.skipHint.y+view.fontTall+pad;
}
void Controls() {
    const float pad=std::max(12.f,view.height*.015f);
    view.bar={static_cast<float>(view.width)-18,pad,10,view.height-pad*2};
    float thumbHeight=std::max(28.f,view.bar.h*static_cast<float>(view.height/std::max(1.f,view.layout.height+view.height)));
    view.thumb={view.bar.x,view.bar.y+static_cast<float>(view.scroll.Progress())*(view.bar.h-thumbHeight),view.bar.w,thumbHeight};
    Fill(view.bar,45,45,45,200);Fill(view.thumb,160,160,160,220);
    Fill({0,0,static_cast<float>(view.width)-24,view.toolbarBottom},0,0,0,255);
    wchar_t remaining[100];
    auto seconds=static_cast<int>(std::ceil(view.scroll.Remaining()));
    if(view.scroll.Paused()) wcscpy_s(remaining,L"已暂停");
    else swprintf_s(remaining,L"预计结束 %02d:%02d",seconds/60,seconds%60);
    Text(remaining,view.status);
    if(view.scroll.Paused()) {
        Fill(view.resume,55,55,55);Text(L"继续自动滚动",view.resume,false,1);
    }
    Text(kScrollHint,view.scrollHint);
    Text(kSkipHint,view.skipHint);
}
}

bool ViewActive() {return view.active;}
bool OwnsPanel(void* panel) {return view.active && panel==static_cast<unsigned char*>(view.root)+0x38;}
void StopView() {
    if(!view.active) return;
    Interactive(false);
    if(view.timer&&view.window) KillTimer(view.window,kTimer);
    view.timer=0;view.active=false;view.root=nullptr;
    // Respect later subclasses from other plugins. If another subclass is above
    // us, keep our inert forwarding node alive instead of breaking its chain.
    if(view.window && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(view.window,GWLP_WNDPROC))==WindowProc) {
        SetWindowLongPtrW(view.window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(view.previous));
        view.previous=nullptr;view.subclassInstalled=false;
    }
    Log("statistics view closed; input released");
}
void StartView(void* root,srcstats::Snapshot snapshot,float templateTime,float delay,float separation) {
    StopView();
    view.root=root;view.snapshot=std::move(snapshot);view.active=true;view.notified=false;
    view.cursorStateSaved=false;
    view.templateTime=std::isfinite(templateTime)&&templateTime>0?templateTime:57;
    view.delay=std::isfinite(delay)&&delay>=0?delay:0;
    view.separation=std::isfinite(separation)?std::clamp(separation,0.f,30.f):5;
    view.font=At<unsigned>(root,0x56c);
    view.fontTall=std::clamp(VCall<int>(game.surface,66,view.font),12,96);
    VCall<void>(game.surface,35,&view.width,&view.height);
    Relayout();view.last=Clock::now();
    Save(view.snapshot);
    InstallInput();
    Log("view ready: %dx%d font=%u tall=%d estimated=%.1f",view.width,view.height,view.font,view.fontTall,view.scroll.Remaining());
}
void PaintView(void*) {
    if(!ValidScreen()) {StopView();return;}
    const auto now=Clock::now();
    const double dt=std::chrono::duration<double>(now-view.last).count();view.last=now;
    int width=0,height=0;VCall<void>(game.surface,35,&width,&height);
    if(width!=view.width||height!=view.height) {
        const double progress=view.scroll.Progress();const bool paused=view.scroll.Paused();
        view.width=width;view.height=height;
        view.font=At<unsigned>(view.root,0x56c);
        view.fontTall=std::clamp(VCall<int>(game.surface,66,view.font),12,96);
        Relayout();view.scroll.Seek(view.scroll.MinOffset()+progress*(view.scroll.MaxOffset()-view.scroll.MinOffset()));
        if(!paused) view.scroll.Resume();
    }
    const bool available=Focused()&&!game.MenuVisible();
    Interactive(available);
    if(available) view.scroll.Advance(std::min(dt,.25));
    Fill({0,0,static_cast<float>(view.width),static_cast<float>(view.height)},0,0,0);
    ArrangeControls();DrawBlocks();Controls();
    if(view.scroll.Finished()&&!view.notified) {
        view.notified=true;Interactive(false);game.Command("outtro_stats_done");
        Log("statistics completed; original completion command queued");
    }
}
#ifdef SRCSTATS_TESTING
namespace testing {
void SetFocused(bool focused) {testFocused=focused;}
void SetInteractive(bool enabled) {Interactive(enabled);}
LRESULT Input(UINT message,WPARAM wp,LPARAM lp) {return WindowProc(nullptr,message,wp,lp);}
double Offset() {return view.scroll.Offset();}
double MinOffset() {return view.scroll.MinOffset();}
double MaxOffset() {return view.scroll.MaxOffset();}
double Remaining() {return view.scroll.Remaining();}
bool Paused() {return view.scroll.Paused();}
bool Dragging() {return view.dragging;}
bool IsInteractive() {return view.interactive;}
bool Finished() {return view.scroll.Finished();}
void Advance(double seconds) {view.scroll.Advance(seconds);}
srcstats::Rect Scrollbar() {return view.bar;}
srcstats::Rect Thumb() {return view.thumb;}
srcstats::Rect ResumeButton() {return view.resume;}
} // namespace testing
#endif
}
