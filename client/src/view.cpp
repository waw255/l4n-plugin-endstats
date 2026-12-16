#include "review.h"
#include "abi.h"
#include "game.h"
#include "platform.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <cstring>

namespace native {
namespace {
using Clock=std::chrono::steady_clock;
using Panel=unsigned;
struct PageBlock {
    OriginalBlock block;
    unsigned font;
    int column;
};
struct View {
    Reader reader;
    std::vector<PageBlock> page;
    void* root=nullptr;
    int width=0,height=0,step=0;
    unsigned hint=0;
    double natural=0;
    bool input=false,close=false;
    Clock::time_point last{},paint{};
} view;

// A top-level VGUI popup lives independently of the map HUD. This is the
// IClientPanel ABI from vgui/iclientpanel.h (no virtual destructor).
class LocalPanel final {
public:
    Panel id=0;
    void* panels=nullptr;
    void* vgui=nullptr;
    void* input=nullptr;
    HWND window=nullptr;
    bool Open();
    void Hide();
    void Show();
    virtual Panel GetVPanel() {return id;}
    virtual void Think() {}
    virtual void PerformApplySchemeSettings() {}
    virtual void PaintTraverse(bool,bool);
    virtual void Repaint() {}
    virtual Panel IsWithinTraverse(int,int,bool) {return 0;}
    virtual void GetInset(int& a,int& b,int& c,int& d) {a=b=c=d=0;}
    virtual void GetClipRect(int& a,int& b,int& c,int& d) {a=b=0;c=view.width;d=view.height;}
    virtual void OnChildAdded(Panel) {}
    virtual void OnSizeChanged(int,int) {}
    virtual void InternalFocusChanged(bool) {}
    virtual bool RequestInfo(void*) {return false;}
    virtual void RequestFocus(int) {}
    virtual bool RequestFocusPrev(Panel) {return false;}
    virtual bool RequestFocusNext(Panel) {return false;}
    virtual void OnMessage(const void*,Panel) {}
    virtual Panel GetCurrentKeyFocus() {return 0;}
    virtual int GetTabPosition() {return 0;}
    virtual const char* GetName() {return "SrcStatsReview";}
    virtual const char* GetClassName() {return "SrcStatsReview";}
    virtual unsigned GetScheme() {return 0;}
    virtual bool IsProportional() {return false;}
    virtual bool IsAutoDeleteSet() {return false;}
    virtual void DeletePanel();
    virtual void* QueryInterface(int) {return nullptr;}
    virtual void* GetPanel() {return nullptr;}
    virtual const char* GetModuleName() {return "l4n_srcstats";}
    virtual void OnTick();
} overlay;

void Text(unsigned font,const wchar_t* text,int x,int y,unsigned color,int alpha) {
    if(!*text || !font) return;
    VCall<void>(game.surface,17,font);
    VCall<void>(game.surface,19,int(color&255),int((color>>8)&255),int((color>>16)&255),alpha);
    VCall<void>(game.surface,20,x,y);
    VCall<void>(game.surface,22,text,static_cast<int>(wcslen(text)),0);
}
void Fill(int x,int y,int right,int bottom,unsigned color,int alpha) {
    VCall<void>(game.surface,11,int(color&255),int((color>>8)&255),int((color>>16)&255),alpha);
    VCall<void>(game.surface,12,x,y,right,bottom);
}
void Hint(int width,int height) {
    const auto& r=view.reader;
    const auto text=r.paused?L"按 Q 键恢复":L"按 E 自由查看";
    const int pad=std::max(8,height/56);
    int w=0,h=0;
    VCall<void>(game.surface,72,view.hint,text,&w,&h);
    Fill(pad-4,pad-3,pad+w+6,pad+h+3,0,230);
    Text(view.hint,text,pad,pad,r.paused?0x73dcff:0xf4f4f4,255);
    if(r.detached) {
        const auto label=L"本地回看   Esc 关闭";
        int lw=0,lh=0;
        VCall<void>(game.surface,72,view.hint,label,&lw,&lh);
        if(width-lw>w+3*pad) {
            Fill(width-pad-lw-5,pad-3,width-pad+3,pad+lh+3,0,230);
            Text(view.hint,label,width-pad-lw,pad,0xcbcbcb,255);
        }
    }
    if(r.paused && r.limit>0) {
        const int track=height-2*pad;
        const int thumb=std::clamp(static_cast<int>(track*height/(r.limit+height)),18,track);
        const int y=pad+static_cast<int>((track-thumb)*r.Offset(true)/r.limit);
        Fill(width-5,pad,width-2,height-pad,0x333333,215);
        Fill(width-5,y,width-2,y+thumb,0x73dcff,255);
    }
}
int PageAlpha() {
    return static_cast<int>(255.*std::clamp(6.-view.reader.hold,0.,1.));
}
// Match DrawStatLine's split, centered, and right-aligned coordinates.
// Only owned memory and Surface are used after the HUD has been cleared.
void LocalPanel::PaintTraverse(bool,bool) {
    if(!view.reader.detached || view.close) return;
    int w=0,h=0;
    VCall<void>(game.surface,35,&w,&h);
    if(w<160 || h<120) return;
    VCall<void>(game.surface,8,id,false);
    Fill(0,0,w,h,0,255);
    const int alpha=PageAlpha();
    for(const auto& item:view.page) {
        const auto offset=view.reader.Offset(&item==&view.page.back());
        const auto& b=item.block;
        const auto& line=b.main;
        const int y=static_cast<int>((line.y-offset)*h/view.height);
        if(y>h || y < -view.step*6) continue;
        const int mid=w/2+item.column;
        const int x=(b.count || *line.value)?mid-8-line.nameWidth:(w-line.nameWidth)/2;
        Text(item.font,line.name,x,y,line.color,alpha);
        Text(item.font,line.value,mid+8,y,line.color,alpha);
        int widest=0;
        for(int i=0;i<b.count;++i) widest=std::max(widest,b.players[i].valueWidth);
        for(int i=0;i<b.count;++i) {
            const auto& p=b.players[i];
            const int py=static_cast<int>((p.y-offset)*h/view.height);
            Text(item.font,p.name,mid+16+widest,py,p.color,alpha);
            Text(item.font,p.value,mid+8+widest-p.valueWidth,py,p.color,alpha);
        }
    }
    Hint(w,h);
    VCall<void>(game.surface,9,id);
}

bool HandleInput(UINT message,WPARAM key,LPARAM flags) {
    auto& r=view.reader;
    if(!view.input || view.close) return false;
    if(message==WM_KEYDOWN || message==WM_KEYUP) {
        if(key!='E' && key!='Q' && !(key==VK_ESCAPE && r.detached)) return false;
        if(message==WM_KEYDOWN && !(flags&(1L<<30))) {
            if(key=='E') r.Pause(view.natural);
            if(key=='Q') r.Resume();
            if(key==VK_ESCAPE) view.close=true;
            view.last=Clock::now();
        }
        return true;
    }
    if(message==WM_MOUSEWHEEL && r.paused) {
        r.Scroll(-static_cast<double>(GET_WHEEL_DELTA_WPARAM(key))/WHEEL_DELTA*3.*view.step);
        return true;
    }
    if(r.detached && message>=WM_MOUSEFIRST && message<=WM_MOUSELAST && message!=WM_MOUSEMOVE)
        return true;
    return false;
}
constexpr UINT_PTR kId=0x53524353;
LRESULT CALLBACK InputProc(HWND window,UINT msg,WPARAM key,LPARAM flags,UINT_PTR,DWORD_PTR) {
    if(msg==WM_NCDESTROY) {
        RemoveWindowSubclass(window,InputProc,kId);
        overlay.window=nullptr;
        view.close=true;
    }
    if(msg==WM_KILLFOCUS || msg==WM_CANCELMODE) view.input=false;
    if(GetForegroundWindow()==window && HandleInput(msg,key,flags)) return 0;
    return DefSubclassProc(window,msg,key,flags);
}
BOOL CALLBACK ChooseWindow(HWND w,LPARAM data) {
    if(!IsWindowVisible(w) || GetWindow(w,GW_OWNER)) return TRUE;
    wchar_t cls[80]{};
    GetClassNameW(w,cls,80);
    auto& result=*reinterpret_cast<HWND*>(data);
    if(!_wcsicmp(cls,L"Valve001") || !_wcsicmp(cls,L"SDL_app")) {result=w;return FALSE;}
    if(GetForegroundWindow()==w) result=w;
    return TRUE;
}
bool LocalPanel::Open() {
    if(!id) {
        panels=Interface(L"vgui2.dll","VGUI_Panel009");
        vgui=Interface(L"vgui2.dll","VGUI_ivgui008");
        input=Interface(L"vgui2.dll","VGUI_Input005");
        if(!vgui || !panels || !game.engineVgui) return false;
        id=VCall<Panel>(vgui,10);
        if(!id) return false;
        VCall<void>(panels,1,id,this);
        VCall<void>(panels,14,id,false);
        VCall<void>(game.surface,45,id,false,false,false,false,false);
        VCall<void>(panels,59,id,true);
    }
    HWND w=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),ChooseWindow,reinterpret_cast<LPARAM>(&w));
    if(!w || !SetWindowSubclass(w,InputProc,kId,0)) return false;
    window=w;
    VCall<void>(vgui,18,id,0);
    return true;
}
void LocalPanel::Hide() {
    if(window) RemoveWindowSubclass(window,InputProc,kId);
    window=nullptr;
    if(id) {
        VCall<void>(panels,14,id,false);
        VCall<void>(vgui,19,id);
    }
}
void LocalPanel::DeletePanel() {
    if(!id) return;
    ResetReview();
    VCall<void>(panels,16,id,0u);
    VCall<void>(vgui,11,id);
    id=0;
}
void LocalPanel::Show() {
    view.reader.detached=true;
    view.root=nullptr;
    VCall<void>(panels,4,id,view.width,view.height);
    VCall<void>(panels,14,id,true);
    VCall<void>(panels,21,id);
    Log("review continuing locally");
}
bool EditingText() {
    if(!overlay.input) return false;
    const auto panel=VCall<Panel>(overlay.input,4);
    if(!panel) return false;
    const char* cls=VCall<const char*>(overlay.panels,37,panel);
    return cls && (strstr(cls,"Entry") || strstr(cls,"Chat") || strstr(cls,"Console"));
}
void LocalPanel::OnTick() {
    const auto now=Clock::now();
    const double dt=std::chrono::duration<double>(now-view.last).count();
    view.last=now;
    auto& r=view.reader;
    if(view.close || !window) {ResetReview();return;}
    const bool inGame=VCall<bool>(game.engine,26);
    const bool menu=VCall<bool>(game.engineVgui,2);
    if(!r.detached && !inGame) {
        if(!r.engaged || r.Finished()) {ResetReview();return;}
        Show();
    }
    if(r.detached) {
        if((inGame && !menu) || r.Finished()) {ResetReview();return;}
        int w=0,h=0;
        VCall<void>(game.surface,35,&w,&h);
        if(w>0 && h>0) VCall<void>(panels,4,id,w,h);
    }
    const bool live=r.detached || (!menu && now-view.paint<std::chrono::milliseconds(400));
    view.input=live && GetForegroundWindow()==window && !VCall<bool>(game.engine,11)
        && (r.detached || !EditingText());
    if(view.input) r.Advance(std::min(dt,.15));
}
} // namespace

void ResetReview() {
    if(view.root || view.reader.detached || overlay.window) overlay.Hide();
    view={};
}
void PrepareReview(void* root,const OriginalBlock* blocks,size_t count,
                   const std::vector<NativeColumnPair>& pairs,bool recalc,
                   unsigned (*styleFont)(void*,int)) {
    const int w=At<int>(root,0x20c),h=At<int>(root,0x210);
    const float duration=At<float>(root,0x26c);
    if(!game.engineVgui || !count || w<160 || h<120 || !std::isfinite(duration) || duration<=0) return;
    if(recalc && root!=view.root) return;
    try {
        const auto primary=At<unsigned>(root,0x56c);
        const int step=VCall<int>(game.surface,66,primary)+static_cast<int>(At<float>(root,0x270));
        std::vector<PageBlock> page;
        page.reserve(count);
        const auto first=std::find_if(blocks,blocks+count,[](const auto& b){return !b.main.preset;});
        if(first==blocks+count || step<=0) return;
        const double natural=h-first->main.y;
        for(size_t i=0;i<count;++i) {
            const auto& b=blocks[i];
            if(b.count<0 || b.count>4 || !std::isfinite(b.main.y)) return;
            auto font=styleFont(root,b.style);
            if(!font) font=primary;
            page.push_back({b,font,0});
            auto& saved=page.back().block;
            if(!saved.main.preset) {
                saved.main.y+=static_cast<float>(natural);
                for(int j=0;j<saved.count;++j) saved.players[j].y+=static_cast<float>(natural);
            } else if(recalc && i<view.page.size()) {
                saved.main.y=view.page[i].block.main.y*h/view.height;
            }
        }
        for(const auto& pair:pairs) if(pair.primary<count && pair.continuation<count) {
            const auto& a=page[pair.primary];
            page[pair.continuation].column=NativeColumnAdvance(a.block,std::max(16,VCall<int>(game.surface,66,a.font)));
        }
        const auto& last=page.back();
        const double limit=last.block.main.y+(VCall<int>(game.surface,66,last.font)-h)*.5;
        if(!std::isfinite(limit) || limit<=0) return;
#ifndef SRCSTATS_REVIEW_TESTING
        if(!recalc && !overlay.Open()) {Log("review unavailable: VGUI or game window");return;}
#endif
        view.root=root;
        view.page=std::move(page);
        view.width=w;view.height=h;view.step=step;
        view.hint=At<unsigned>(root,0x55c);
        if(!view.hint) view.hint=primary;
        view.natural=natural;
        view.last=view.paint=Clock::now();
        view.reader.Layout(limit,std::max(1.,double(At<float>(root,0x258))*h/duration));
        Log("review ready blocks=%zu distance=%.1f speed=%.1f",count,limit,view.reader.speed);
    } catch(const std::exception& e) {ResetReview();Log("review unavailable: %s",e.what());}
}
void DrawHint(void* root) {
    if(view.root==root) Hint(view.width,view.height);
}
bool DrawReview(void* root,OriginalBlock* block,bool last,DrawMethod draw) {
    if(view.root!=root || view.page.size()!=static_cast<size_t>(At<int>(root,0x1d8))) return false;
    const auto blocks=At<OriginalBlock*>(root,0x1cc);
    const auto index=static_cast<size_t>(block-blocks);
    if(index>=view.page.size()) return false;
    if(index==0) view.paint=Clock::now();
    if(!view.reader.engaged) return false;
    // Run the real final block exactly once with its text hidden. The engine
    // owns the fade, timing and outtro_stats_done, even during manual review.
    if(last) {
        const wchar_t saved=block->main.name[0];
        block->main.name[0]=0;
        draw(root,block,true);
        block->main.name[0]=saved;
    }
    const auto& saved=view.page[index];
    const float offset=static_cast<float>(view.reader.Offset(last));
    const float y=saved.block.main.y-offset;
    if(y<=view.height && y>=-view.step*6 && !view.reader.Finished()) {
        auto copy=saved.block;
        copy.main.y=y;
        for(int i=0;i<copy.count;++i) copy.players[i].y-=offset;
        auto& width=At<int>(root,0x20c);
        auto& scrolling=At<bool>(root,0x27d);
        auto& alpha=At<int>(root,0x284);
        const int oldWidth=width,oldAlpha=alpha;
        const bool moving=scrolling;
        width+=saved.column*2;
        scrolling=false;
        alpha=PageAlpha();
        draw(root,&copy,false);
        alpha=oldAlpha;
        scrolling=moving;
        width=oldWidth;
    }
    if(last) DrawHint(root);
    return true;
}
void RecordNativeScroll(void* root,const OriginalBlock* block) {
    if(view.root==root && !view.reader.engaged && block==At<OriginalBlock*>(root,0x1cc))
        view.natural=view.page.front().block.main.y-block->main.y;
}
} // namespace native
