#include "../src/view.cpp"
#include <array>
#include <iostream>
#include <stdexcept>

namespace native {Game game;}
namespace {
using namespace native;
void Check(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
struct VTable {void** table;};
struct Label {int x,y;std::wstring text;};
std::vector<Label> labels;
int xPos,yPos,depth,originalLast;
bool online=true,menu=false,visible=false;
bool __fastcall Connected(void*,void*) {return online;}
bool __fastcall Menu(void*,void*) {return menu;}
bool __fastcall NoConsole(void*,void*) {return false;}
void __fastcall Push(void*,void*,Panel,bool) {++depth;}
void __fastcall Pop(void*,void*,Panel) {--depth;}
void __fastcall Empty(void*,void*,Panel) {}
void __fastcall Visible(void*,void*,Panel,bool value) {visible=value;}
void __fastcall Size(void*,void*,Panel,int,int) {}
void __fastcall Color(void*,void*,int,int,int,int) {}
void __fastcall Position(void*,void*,int x,int y) {xPos=x;yPos=y;}
void __fastcall Print(void*,void*,const wchar_t* s,int len,int) {labels.push_back({xPos,yPos,std::wstring(s,len)});}
void __fastcall Screen(void*,void*,int* w,int* h) {*w=1280;*h=720;}
int __fastcall Tall(void*,void*,unsigned) {return 24;}
void __fastcall Measure(void*,void*,unsigned,const wchar_t* s,int* w,int* h) {*w=int(wcslen(s))*12;*h=24;}
unsigned Style(void*,int) {return 10;}
void __fastcall Draw(void* root,void*,OriginalBlock* b,bool last) {
    if(last) {
        ++originalLast;
        Check(!*b->main.name,"native footer runs invisibly");
        b->main.y-=3;
        return;
    }
    Check(!At<bool>(root,0x27d) && At<int>(root,0x284)==255,"native manual blocks stay still and opaque");
    if(b->count) labels.push_back({At<int>(root,0x20c)/2+16+b->players[0].valueWidth,
                                    int(b->players[0].y),b->players[0].name});
    else if(*b->main.name) labels.push_back({0,int(b->main.y),b->main.name});
}
Label Find(const wchar_t* name) {
    for(auto& l:labels) if(l.text==name) return l;
    throw std::runtime_error("missing label");
}
void TestMotion() {
    Reader r;
    r.Layout(3000,100);
    r.Scroll(90);r.Advance(1);
    Check(!r.engaged && !r.position && !r.target,"automatic playback untouched");
    r.Pause(450);r.Scroll(90);r.Pause(0);r.Advance(.02);
    Check(r.position>450 && r.position<540,"smooth input");
    r.Advance(1);r.Layout(6000,200);
    Check(r.position==1080 && r.paused,"resize preserves scroll fraction");
    r.Scroll(-1e6);r.Advance(1);
    Check(r.position==0,"top clamp");
    r.Scroll(1e6);r.Advance(300);
    Check(r.position==6000 && !r.Finished(),"indefinite manual footer");
    r.Resume();r.Advance(5.5);
    Check(!r.Finished() && r.Offset(true)==6000 && r.Offset(false)==7100,"only footer holds");
    r.Advance(.5);
    Check(r.Finished(),"end fade");
    Reader atEnd;
    atEnd.Layout(1000,100);
    atEnd.Pause(1120);
    Check(atEnd.Offset(true)==1000 && atEnd.Offset(false)==1120,"E during native hold never rewinds");
    atEnd.Scroll(90);atEnd.Advance(2);
    Check(atEnd.position==1120,"wheel down at pinned end has no effect");
    atEnd.Scroll(-150);atEnd.Advance(2);
    Check(atEnd.Offset(true)==970 && atEnd.Offset(false)==970,"wheel can return to earlier items");
    atEnd.Resume();atEnd.Advance(.8);
    Check(atEnd.Offset(true)==1000 && atEnd.Offset(false)==1050 && std::abs(atEnd.hold-.5)<.001,
          "cross center between frames");
}
void TestPanel() {
    std::array<void*,73> surface{},panels{},engine{},gui{};
#define SLOT(t,i,f) t[i]=reinterpret_cast<void*>(&f)
    SLOT(surface,8,Push);SLOT(surface,9,Pop);SLOT(surface,11,Color);SLOT(surface,12,Color);
    SLOT(surface,17,Empty);SLOT(surface,19,Color);SLOT(surface,20,Position);SLOT(surface,22,Print);
    SLOT(surface,35,Screen);SLOT(surface,66,Tall);SLOT(surface,72,Measure);
    SLOT(engine,26,Connected);SLOT(engine,11,NoConsole);SLOT(gui,2,Menu);
    SLOT(panels,4,Size);SLOT(panels,14,Visible);SLOT(panels,21,Empty);SLOT(gui,19,Empty);
#undef SLOT
    VTable s{surface.data()},p{panels.data()},g{gui.data()},e{engine.data()};
    game.surface=&s;game.engine=&e;game.engineVgui=&g;
    overlay.id=123;overlay.panels=&p;overlay.vgui=&g;
    alignas(4) std::array<unsigned char,0x600> data{};
    auto root=data.data();
    std::vector<OriginalBlock> blocks(4);
    blocks[0].main.preset=true;blocks[0].main.y=348;
    for(int i=1;i<=2;++i) {
        auto& b=blocks[i];
        b.main.y=b.players[0].y=720;
        b.count=i==1?4:1;
        auto& row=b.players[0];
        wcscpy_s(row.name,i==1?L"阿岳":L"小满");
        wcscpy_s(row.value,L"123");
        row.valueWidth=36;row.nameWidth=48;
    }
    blocks.back().main.y=3000;wcscpy_s(blocks.back().main.name,L"合计");
    At<int>(root,0x20c)=1280;At<int>(root,0x210)=720;
    At<float>(root,0x26c)=57;At<float>(root,0x270)=5;At<float>(root,0x258)=4;
    At<unsigned>(root,0x56c)=10;At<unsigned>(root,0x55c)=11;
    At<OriginalBlock*>(root,0x1cc)=blocks.data();At<int>(root,0x1d8)=int(blocks.size());
    At<int>(root,0x284)=23;At<bool>(root,0x27d)=true;
    auto start=[&](){
        PrepareReview(root,blocks.data(),blocks.size(),{{1,2}},false,Style);
        overlay.window=reinterpret_cast<HWND>(UINT_PTR(1));
    };
    start();
    online=false;overlay.OnTick();
    Check(!visible && !view.root && view.page.empty(),"no local overlay without E");
    online=true;start();
    DrawHint(root);Check(Find(L"按 E 自由查看").x>0,"auto hint");
    Check(!HandleInput(WM_KEYDOWN,'E',0),"unfocused input ignored");
    view.input=true;
    Check(!HandleInput(WM_KEYDOWN,VK_SPACE,0),"space vote forwarded");
    const WPARAM wheel=MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA));
    Check(!HandleInput(WM_MOUSEWHEEL,wheel,0),"automatic wheel forwarded");
    for(auto& b:blocks) b.main.y-=400;
    const auto draw=reinterpret_cast<DrawMethod>(&Draw);
    Check(!DrawReview(root,blocks.data(),false,draw),"normal paint path");
    RecordNativeScroll(root,blocks.data());
    HandleInput(WM_KEYDOWN,'E',1L<<30);
    Check(!view.reader.engaged,"held E ignored");
    Check(HandleInput(WM_KEYDOWN,'E',0) && view.reader.position==400,"E captures position");
    HandleInput(WM_MOUSEWHEEL,wheel,0);view.reader.Advance(1);
    Check(view.reader.position==487,"three-line wheel");
    for(auto& b:blocks) Check(DrawReview(root,&b,&b==&blocks.back(),draw),"manual native draw");
    Check(Find(L"按 Q 键恢复").x>0,"review hint");
    auto before=Find(L"小满");
    Check(before.y==233 && before.x>Find(L"阿岳").x && originalLast==1,"right column and native clock");
    Check(At<bool>(root,0x27d) && At<int>(root,0x284)==23 && At<int>(root,0x20c)==1280 &&
          std::wstring(blocks.back().main.name)==L"合计","engine state restored");
    // Model the final ranking immediately above the closing line.
    const auto checkpoint=view.reader;
    const auto page=view.page;
    for(int i=1;i<=2;++i) {
        auto& b=view.page[i].block;
        b.main.y=b.players[0].y=2800;
    }
    view.reader.Scroll(5000);view.reader.Advance(1);
    HandleInput(WM_KEYDOWN,'Q',0);
    auto frame=[&](int expected){
        labels.clear();
        for(auto& b:blocks) DrawReview(root,&b,&b==&blocks.back(),draw);
        Check(Find(L"合计").y==348 && Find(L"阿岳").y==expected && Find(L"小满").y==expected,
              "native closing line centered while both columns move");
    };
    frame(148);
    view.reader.Advance(1);
    frame(97);
    HandleInput(WM_KEYDOWN,'E',0);view.reader.Advance(2);
    frame(97);
    view.reader=checkpoint;view.page=page;
    blocks.clear();blocks.shrink_to_fit();data.fill(0xcc);
    online=false;menu=true;overlay.OnTick();
    Check(visible && !view.root && view.reader.paused,"detached on server exit");
    labels.clear();overlay.PaintTraverse(true,true);
    auto after=Find(L"小满");
    Check(!depth && after.x==before.x && after.y==before.y && Find(L"本地回看   Esc 关闭").x>0,
          "identical detached position without native memory");
    view.input=true;
    HandleInput(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA/2),0);view.reader.Advance(1);
    Check(view.reader.position==443.5,"half notch reverse");
    HandleInput(WM_KEYDOWN,'Q',0);view.reader.Advance(1);
    Check(!view.reader.paused && view.reader.position>443.5,"resume from local position");
    view.page[1].block.main.y=view.page[1].block.players[0].y=2800;
    view.reader.Advance((view.reader.limit-view.reader.position)/view.reader.speed+.1);
    labels.clear();overlay.PaintTraverse(true,true);
    Check(Find(L"合计").y==348 && Find(L"阿岳").y==142,"local closing frame");
    view.reader.Advance(1);
    labels.clear();overlay.PaintTraverse(true,true);
    Check(Find(L"合计").y==348 && Find(L"阿岳").y==92,"local ranking keeps scrolling");
    HandleInput(WM_KEYDOWN,VK_ESCAPE,0);overlay.OnTick();
    Check(!visible && view.page.empty(),"Esc dismisses and clears page");
    overlay.id=0;
}
}
int main() {
    try {TestMotion();TestPanel();std::cout<<"PASS: E / wheel / Q, native footer, local replay and Esc\n";return 0;}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
