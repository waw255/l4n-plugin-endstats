// Runs the actual native renderer against a deterministic x86 ISurface double.
// No game process, window, cursor capture, or user input is required.
#include <windows.h>
#include "game.h"
#include "platform.h"
#include "view.h"

#include <array>
#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
HDC previewDc=nullptr;

struct PreviewCanvas {
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HFONT font=nullptr;
    HGDIOBJ oldBitmap=nullptr,oldFont=nullptr;
    void* pixels=nullptr;
    BITMAPINFO info{};
    PreviewCanvas(int width,int height,int fontTall,bool enabled) {
        if(!enabled) return;
        dc=CreateCompatibleDC(nullptr);
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        font=CreateFontW(fontTall,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
        if(!dc||!bitmap||!font) throw std::runtime_error("GDI preview canvas creation failed");
        oldBitmap=SelectObject(dc,bitmap);oldFont=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);previewDc=dc;
    }
    void Save(const std::filesystem::path& path) {
        if(!dc) return;
        GdiFlush();
        BITMAPFILEHEADER header{};header.bfType=0x4d42;
        header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);
        const auto bytes=static_cast<DWORD>(info.bmiHeader.biWidth*(-info.bmiHeader.biHeight)*4);
        header.bfSize=header.bfOffBits+bytes;
        std::ofstream out(path,std::ios::binary);
        out.write(reinterpret_cast<const char*>(&header),sizeof(header));
        out.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));
        out.write(static_cast<const char*>(pixels),bytes);
    }
    ~PreviewCanvas() {
        if(!dc) return;
        previewDc=nullptr;SelectObject(dc,oldFont);SelectObject(dc,oldBitmap);
        DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);
    }
};

bool menuVisible = false;
std::vector<std::string> commands;

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Printed {
    std::wstring text;
    int x = 0;
    int y = 0;
    int red=245,green=245,blue=245;
};
struct Filled {int x0,y0,x1,y1,red,green,blue;};

struct SurfaceDouble {
    void** table = nullptr;
    int width = 1920;
    int height = 1080;
    unsigned font = 0;
    int lineHeight = 24;
    int red=0,green=0,blue=0;
    int x = 0;
    int y = 0;
    unsigned positionCalls = 0;
    unsigned printCalls = 0;
    unsigned getPositionCalls = 0;
    unsigned rectangles = 0;
    unsigned measuredValues = 0;
    bool locked = true;
    bool visible = false;
    int visibilityBalance = 0;
    std::vector<std::string> cursorEvents;
    std::vector<Printed> printed;
    std::vector<Filled> filled;
};

struct EngineDouble {
    void** table = nullptr;
    bool connected = true;
};

void __fastcall UnexpectedSlot(void*, void*) {
    throw std::runtime_error("renderer called an unconfigured virtual slot");
}

void __fastcall Color(SurfaceDouble* surface, void*, int r, int g, int b, int a) {
    Check(r >= 0 && r <= 255 && g >= 0 && g <= 255 && b >= 0 && b <= 255 && a >= 0 && a <= 255,
          "surface color argument corruption");
    surface->red=r;surface->green=g;surface->blue=b;
}

void __fastcall FilledRect(SurfaceDouble* surface, void*, int x0, int y0, int x1, int y1) {
    Check(x1 >= x0 && y1 >= y0, "surface rectangle argument corruption");
    ++surface->rectangles;
    surface->filled.push_back({x0,y0,x1,y1,surface->red,surface->green,surface->blue});
    if(previewDc) {
        RECT r{x0,y0,x1,y1};SetDCBrushColor(previewDc,RGB(surface->red,surface->green,surface->blue));
        FillRect(previewDc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
}

void __fastcall TextFont(SurfaceDouble* surface, void*, unsigned font) {
    Check(font == 88, "font handle argument corruption");
    surface->font = font;
}

void __fastcall TextPosition(SurfaceDouble* surface, void*, int x, int y) {
    // These are integer coordinates. Calling slot 21 instead would treat these
    // small integers as writable addresses and crash inside GetTextPos.
    Check(x >= 0 && x < surface->width && y >= -24 && y <= surface->height,
          "SetTextPos received invalid integer coordinates");
    surface->x = x;
    surface->y = y;
    ++surface->positionCalls;
}

void __fastcall GetPositionTrap(SurfaceDouble* surface, void*, int*, int*) {
    ++surface->getPositionCalls;
    throw std::runtime_error("regression: slot 21 GetTextPos called instead of slot 20 SetTextPos");
}

void __fastcall PrintText(SurfaceDouble* surface, void*, const wchar_t* text, int length, int flags) {
    Check(text != nullptr && length >= 0 && length == static_cast<int>(wcslen(text)),
          "DrawPrintText string or length argument corruption");
    Check(flags == 0 && surface->font == 88, "DrawPrintText flags or font argument corruption");
    Check(surface->positionCalls == surface->printCalls + 1, "every text draw must set its position");
    surface->printed.push_back({std::wstring(text, static_cast<std::size_t>(length)), surface->x, surface->y,
        surface->red,surface->green,surface->blue});
    ++surface->printCalls;
    if(previewDc) {
        SetTextColor(previewDc,RGB(surface->red,surface->green,surface->blue));
        TextOutW(previewDc,surface->x,surface->y,text,length);
    }
}

void __fastcall ScreenSize(SurfaceDouble* surface, void*, int* width, int* height) {
    Check(width != nullptr && height != nullptr, "GetScreenSize reference arguments");
    *width = surface->width;
    *height = surface->height;
}

void __fastcall Cursor(SurfaceDouble* surface, void*, unsigned value) {
    Check(value == 1 || value == 2, "unexpected cursor enum");
    surface->visible = value == 2;
    surface->cursorEvents.push_back(value == 2 ? "arrow" : "hidden");
}

void __fastcall AlwaysVisible(SurfaceDouble* surface, void*, bool enabled) {
    surface->visibilityBalance += enabled ? 1 : -1;
    surface->cursorEvents.push_back(enabled ? "push" : "pop");
    Check(surface->visibilityBalance >= 0 && surface->visibilityBalance <= 1,
          "cursor push/pop visibility balance");
}

bool __fastcall CursorVisible(SurfaceDouble* surface, void*) { return surface->visible || surface->visibilityBalance > 0; }
bool __fastcall CursorLocked(SurfaceDouble* surface, void*) { return surface->locked; }
void __fastcall Unlock(SurfaceDouble* surface, void*) { surface->locked = false; surface->cursorEvents.push_back("unlock"); }
void __fastcall Lock(SurfaceDouble* surface, void*) { surface->locked = true; surface->cursorEvents.push_back("lock"); }

int __fastcall FontTall(SurfaceDouble* surface, void*, unsigned font) {
    Check(font == 88, "GetFontTall font argument corruption");
    return surface->lineHeight;
}

void __fastcall TextSize(SurfaceDouble* surface, void*, unsigned font, const wchar_t* text, int* width, int* height) {
    Check(font == 88 && text != nullptr && width != nullptr && height != nullptr,
          "GetTextSize reference arguments");
    int pixels = 0;
    bool numeric = *text != 0;
    for (const wchar_t* c = text; *c; ++c) {
        pixels += *c < 128 ? surface->lineHeight/3 : surface->lineHeight*2/3;
        if (*c < L'0' || *c > L'9') numeric = false;
    }
    if (numeric) ++surface->measuredValues;
    *width = pixels;
    *height = surface->lineHeight;
    if(previewDc) {
        SIZE size{};GetTextExtentPoint32W(previewDc,text,static_cast<int>(wcslen(text)),&size);
        *width=size.cx;
    }
}

bool __fastcall Connected(EngineDouble* engine, void*) { return engine->connected; }

std::array<void*, 120> SurfaceVTable() {
    std::array<void*, 120> table;
    table.fill(reinterpret_cast<void*>(&UnexpectedSlot));
    table[11] = reinterpret_cast<void*>(&Color);
    table[12] = reinterpret_cast<void*>(&FilledRect);
    table[17] = reinterpret_cast<void*>(&TextFont);
    table[19] = reinterpret_cast<void*>(&Color);
    table[20] = reinterpret_cast<void*>(&TextPosition);
    table[21] = reinterpret_cast<void*>(&GetPositionTrap);
    table[22] = reinterpret_cast<void*>(&PrintText);
    table[35] = reinterpret_cast<void*>(&ScreenSize);
    table[48] = reinterpret_cast<void*>(&Cursor);
    table[49] = reinterpret_cast<void*>(&AlwaysVisible);
    table[50] = reinterpret_cast<void*>(&CursorVisible);
    table[58] = reinterpret_cast<void*>(&Unlock);
    table[59] = reinterpret_cast<void*>(&Lock);
    table[66] = reinterpret_cast<void*>(&FontTall);
    table[72] = reinterpret_cast<void*>(&TextSize);
    table[101] = reinterpret_cast<void*>(&CursorLocked);
    return table;
}

srcstats::Snapshot Fixture(std::size_t count) {
    std::vector<srcstats::Player> players;
    for (std::size_t i = 0; i < count; ++i) {
        srcstats::Player player;
        player.name = L"红魔の测试 \"<&> " + std::to_wstring(i);
        player.cast = L"扮演 比尔";
        player.local = i == 0;
        player.active = i % 2 == 0;
        player.stats.fill(INT_MIN);
        player.stats[1] = static_cast<int>(i + 1);
        player.stats[28] = static_cast<int>(count - i);
        players.push_back(std::move(player));
    }
    auto snapshot = srcstats::BuildSnapshot(std::move(players),
        {{28, "common", L"杀死的普通感染者数", true, false}},
        "renderer_test_" + std::to_string(count), native::Timestamp());
    srcstats::Block cast;
    cast.id = "cast";
    cast.title = L"生还者";
    cast.header = true;
    for (std::size_t i = 0; i < count; ++i) cast.rows.push_back({i, snapshot.players[i].cast});
    snapshot.blocks.push_back(std::move(cast));
    srcstats::Block time;
    time.id = "time";
    time.title = L"战役总时间";
    time.value = L"1 小时，32 分钟";
    snapshot.blocks.push_back(std::move(time));
    return snapshot;
}

std::string Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    Check(static_cast<bool>(file), "saved report readable");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void TestRendererAtResolution(int width, int height, std::size_t count) {
    commands.clear();
    native::testing::SetFocused(false);
    auto surfaceTable = SurfaceVTable();
    SurfaceDouble surface;
    surface.table = surfaceTable.data(); surface.width = width; surface.height = height;
    std::array<void*, 28> engineTable{};
    engineTable.fill(reinterpret_cast<void*>(&UnexpectedSlot));
    engineTable[27] = reinterpret_cast<void*>(&Connected);
    EngineDouble engine{engineTable.data(), true};
    native::game.surface = &surface;
    native::game.engine = &engine;
    alignas(4) std::array<unsigned char, 0x600> root{};
    const unsigned font = 88;
    std::memcpy(root.data() + 0x56c, &font, sizeof(font));
    native::StartView(root.data(), Fixture(count), 57, 0, 5);
    Check(native::ViewActive(), "StartView activates custom renderer");
    Check(native::OwnsPanel(root.data() + 0x38) && !native::OwnsPanel(root.data()), "correct multiple-inheritance Paint this pointer");
    native::PaintView(root.data() + 0x38);
    Check(surface.getPositionCalls == 0, "GetTextPos must never be called");
    Check(surface.positionCalls == surface.printCalls && surface.printCalls >= 3, "actual renderer text path exercised");
    Check(surface.rectangles >= 4, "background, scrollbar and controls drawn");
    Check(surface.measuredValues >= count, "every ranked numeric value measured without fixed-player array");
    bool countdown = false;
    bool mouseHint = false;
    bool heading = false;
    for (const auto& text : surface.printed) {
        if (text.text.find(L"预计结束") != std::wstring::npos) {
            countdown = true;
            Check(text.x < width / 2 && text.y < height / 4, "countdown positioned upper-left");
        }
        if (text.text.find(L"滚轮") != std::wstring::npos) mouseHint = true;
        if (text.text.find(L"普通感染者") != std::wstring::npos) heading = true;
    }
    Check(countdown && mouseHint && heading, "native controls and statistics heading rendered");
    Check(commands.empty(), "initial renderer does not prematurely notify completion");

    // Exercise actual resolution-change relayout while keeping the same view.
    surface.width += 80;
    surface.height += 60;
    native::PaintView(root.data() + 0x38);
    Check(native::ViewActive() && surface.getPositionCalls == 0, "resolution relayout keeps renderer active");

    // Original LevelShutdown resets the roll type; no obsolete content may draw.
    const int noRoll = -1;
    std::memcpy(root.data() + 0x2a8, &noRoll, sizeof(noRoll));
    const auto priorPrints = surface.printCalls;
    native::PaintView(root.data() + 0x38);
    Check(!native::ViewActive() && !native::OwnsPanel(root.data() + 0x38), "roll reset invalidates view");
    Check(surface.printCalls == priorPrints, "invalidated view does not draw");
    Check(surface.visibilityBalance == 0, "no leaked cursor visibility push");

    std::memset(root.data() + 0x2a8, 0, sizeof(int));
    native::StartView(root.data(), Fixture(count), 57, 0, 5);
    engine.connected = false;
    native::PaintView(root.data() + 0x38);
    Check(!native::ViewActive(), "disconnect invalidates view");
    native::StopView();
}

LPARAM MousePoint(float x, float y) {
    return MAKELPARAM(static_cast<WORD>(static_cast<int>(x)), static_cast<WORD>(static_cast<int>(y)));
}

void TestNativeInputAndCursor() {
    commands.clear();
    menuVisible = false;
    native::testing::SetFocused(false);
    auto surfaceTable = SurfaceVTable();
    SurfaceDouble surface;
    surface.table = surfaceTable.data();
    std::array<void*, 28> engineTable{};
    engineTable[27] = reinterpret_cast<void*>(&Connected);
    EngineDouble engine{engineTable.data(), true};
    native::game.surface = &surface;
    native::game.engine = &engine;
    alignas(4) std::array<unsigned char, 0x600> root{};
    const unsigned font = 88;
    std::memcpy(root.data() + 0x56c, &font, sizeof(font));
    native::StartView(root.data(), Fixture(32), 57, 0, 5);
    native::PaintView(root.data() + 0x38);
    Check(!native::testing::IsInteractive() && surface.visibilityBalance == 0,
          "background renderer does not capture cursor");
    const double backgroundOffset = native::testing::Offset();
    native::testing::Input(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), 0);
    Check(native::testing::Offset() == backgroundOffset, "background wheel ignored");

    native::testing::SetFocused(true);
    native::PaintView(root.data() + 0x38);
    Check(native::testing::IsInteractive() && surface.visibilityBalance == 1 && !surface.locked && surface.visible,
          "foreground stats owns one visible cursor push");
    for (unsigned i = 0; i < 12; ++i) {
        native::testing::SetInteractive(true);
        native::PaintView(root.data() + 0x38);
    }
    Check(surface.visibilityBalance == 1, "repeated frames do not push visibility repeatedly");
    const double beforeWheel = native::testing::Offset();
    native::testing::Input(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), 0);
    Check(native::testing::Paused() && native::testing::Offset() > beforeWheel,
          "wheel scrolls and pauses automatic playback");
    const double pausedRemaining = native::testing::Remaining();
    native::testing::Advance(100);
    Check(native::testing::Remaining() == pausedRemaining, "mouse pause freezes remaining time");

    // Content drag: moving the mouse upward moves further into the document.
    const double beforeDrag = native::testing::Offset();
    native::testing::Input(WM_LBUTTONDOWN, MK_LBUTTON, MousePoint(200, 400));
    Check(native::testing::Dragging(), "content drag begins");
    native::testing::Input(WM_MOUSEMOVE, MK_LBUTTON, MousePoint(200, 300));
    Check(native::testing::Offset() == beforeDrag + 100, "content drag distance maps to content pixels");
    native::testing::Input(WM_LBUTTONUP, 0, MousePoint(200, 300));
    Check(!native::testing::Dragging(), "button release ends content drag");

    // Click the end of the track, then drag back to the beginning.
    native::PaintView(root.data() + 0x38);
    const auto bar = native::testing::Scrollbar();
    native::testing::Input(WM_LBUTTONDOWN, MK_LBUTTON, MousePoint(bar.x + bar.w / 2, bar.y + bar.h - 1));
    Check(native::testing::Offset() == native::testing::MaxOffset() && native::testing::Paused(),
          "track click reaches end while paused");
    native::testing::Advance(10000);
    native::PaintView(root.data() + 0x38);
    Check(!native::testing::Finished() && commands.empty(), "manual end never queues automatic completion");
    native::testing::Input(WM_LBUTTONUP, 0, MousePoint(bar.x, bar.y + bar.h - 1));
    native::PaintView(root.data() + 0x38);
    const auto thumb = native::testing::Thumb();
    native::testing::Input(WM_LBUTTONDOWN, MK_LBUTTON, MousePoint(thumb.x + 2, thumb.y + thumb.h / 2));
    native::testing::Input(WM_MOUSEMOVE, MK_LBUTTON, MousePoint(thumb.x + 2, bar.y - 200));
    Check(native::testing::Offset() == native::testing::MinOffset(), "thumb drag clamps at top");
    native::testing::Input(WM_LBUTTONUP, 0, MousePoint(thumb.x + 2, bar.y - 200));
    Check(!native::testing::Dragging(), "thumb drag release clears capture state");

    // Continue starts at the selected position rather than resetting the list.
    native::PaintView(root.data() + 0x38);
    const auto resume = native::testing::ResumeButton();
    const double beforeResume = native::testing::Offset();
    native::testing::Input(WM_LBUTTONDOWN, MK_LBUTTON, MousePoint(resume.x + 2, resume.y + 2));
    Check(!native::testing::Paused() && native::testing::Offset() == beforeResume,
          "resume click continues from current position");
    native::testing::Advance(1);
    Check(native::testing::Offset() > beforeResume, "resumed automatic playback advances");

    // Lost focus and menu/console open must release dragging and the push, while
    // retaining the ORIGINAL hidden/locked state for the eventual view exit.
    native::testing::Input(WM_LBUTTONDOWN, MK_LBUTTON, MousePoint(200, 400));
    native::testing::SetFocused(false);
    native::testing::Input(WM_KILLFOCUS);
    Check(!native::testing::Dragging() && !native::testing::IsInteractive() && surface.visibilityBalance == 0,
          "focus loss releases drag and cursor visibility");
    native::testing::SetFocused(true);
    native::PaintView(root.data() + 0x38);
    Check(surface.visibilityBalance == 1, "focus return reacquires exactly one push");
    menuVisible = true;
    native::PaintView(root.data() + 0x38);
    Check(!native::testing::IsInteractive() && surface.visibilityBalance == 0 && !surface.locked,
          "menu opening releases cursor without locking over menu");
    const double menuOffset = native::testing::Offset();
    native::testing::Input(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), 0);
    Check(native::testing::Offset() == menuOffset, "menu wheel not consumed by stats");
    menuVisible = false;
    native::PaintView(root.data() + 0x38);
    Check(surface.visibilityBalance == 1, "closing menu reacquires cursor");
    native::StopView();
    Check(surface.visibilityBalance == 0 && surface.locked && !surface.visible,
          "view exit restores original hidden locked cursor after focus/menu transitions");
    Check(surface.cursorEvents.size() >= 3 &&
          surface.cursorEvents[surface.cursorEvents.size() - 2] == "hidden" &&
          surface.cursorEvents.back() == "lock", "hidden cursor restored before lock");
    native::testing::SetFocused(false);
}

void TestReportsWrittenByPlatform() {
    auto snapshot = Fixture(32);
    snapshot.map = "renderer_export_unsafe<>&\"";
    snapshot.timestamp = "renderer_export_" + native::Timestamp();
    native::Save(snapshot);
    const auto directory = native::ModuleDirectory() / L"Statistical_Screen";
    std::filesystem::path json;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto name = entry.path().filename().wstring();
        if (name.find(L"renderer_export_") == 0 && entry.path().extension() == L".json") {
            if (Read(entry.path()).find(snapshot.timestamp) != std::string::npos) {
                json = entry.path();
                break;
            }
        }
    }
    Check(!json.empty(), "platform wrote JSON with sanitized unique filename");
    auto html = json;
    html.replace_extension(L".html");
    const auto jsonText = Read(json);
    const auto htmlText = Read(html);
    Check(jsonText.find("\"player\":31") != std::string::npos, "platform report preserves 32 players");
    Check(htmlText.find("--rows:4;--cols:8") != std::string::npos, "platform HTML uses eight columns");
    Check(htmlText.find("&lt;&amp;&gt;") != std::string::npos, "platform HTML escapes player markup");
    Check(jsonText.find("\\\"") != std::string::npos, "platform JSON escapes player quotes");
}

void TestCenteredEightPlayersAndCompleteToolbar(int width,int height,int lineHeight,
                                               const char* capture=nullptr) {
    PreviewCanvas canvas(width,height,lineHeight,capture!=nullptr);
    commands.clear(); menuVisible=false;
    native::testing::SetFocused(false);
    auto table=SurfaceVTable();
    SurfaceDouble surface;surface.table=table.data();surface.width=width;surface.height=height;
    surface.lineHeight=lineHeight;
    std::array<void*,28> engineTable{};engineTable[27]=reinterpret_cast<void*>(&Connected);
    EngineDouble engine{engineTable.data(),true};native::game.surface=&surface;native::game.engine=&engine;
    alignas(4) std::array<unsigned char,0x600> root{};
    const unsigned font=88;std::memcpy(root.data()+0x56c,&font,sizeof(font));
    auto snapshot=Fixture(8);
    const wchar_t* names[]={L"董小姐ᓚᘏᗢ",L"dychan",L"无为无用",L"咏春莉莉白",
                           L"Lycorisradiata",L"sparkling",L"红魔の呆芙兰",L"(-^O^-)咩鸭"};
    const int incaps[]={3,6,5,1,3,4,0,2};
    for(size_t i=0;i<8;++i) {
        snapshot.players[i].name=names[i];snapshot.players[i].local=i==5;
        snapshot.players[i].stats[12]=i==6?2:0;snapshot.players[i].stats[5]=incaps[i];
    }
    srcstats::Block heading;heading.title=L"游戏统计";heading.header=true;
    srcstats::Block time;time.id="time";time.title=L"战役总时间";time.value=L"1 小时，32 分钟";
    srcstats::Block difficulty;difficulty.id="difficulty";difficulty.title=L"难度";difficulty.value=L"高级";
    srcstats::Block restarts;restarts.id="restarts";restarts.title=L"重新启动的次数";restarts.value=L"1";
    srcstats::Block spacer;
    snapshot.blocks={heading,spacer,spacer,time,difficulty,restarts,spacer,
        srcstats::BuildStatBlock(snapshot,{12,"deaths",L"死亡数",false,false}),spacer,
        srcstats::BuildStatBlock(snapshot,{5,"incaps",L"被制服的次数",false,false})};
    native::StartView(root.data(),std::move(snapshot),57,0,5);
    native::testing::SetFocused(true);native::PaintView(root.data()+0x38);
    // Place this real-renderer fixture below the toolbar using the actual drag
    // input path; no direct access to private layout state is required.
    const int desiredTop=std::max(lineHeight*5,height/8);
    native::testing::Input(WM_LBUTTONDOWN,MK_LBUTTON,MousePoint(200,static_cast<float>(height/2)));
    native::testing::Input(WM_MOUSEMOVE,MK_LBUTTON,MousePoint(200,static_cast<float>(height/2-(height-desiredTop))));
    native::testing::Input(WM_LBUTTONUP,0,MousePoint(200,static_cast<float>(height/2)));
    surface.printed.clear();surface.filled.clear();
    native::PaintView(root.data()+0x38);
    bool status=false,resume=false,scroll=false,skip=false;
    std::vector<const Printed*> namesDrawn;
    for(const auto& text:surface.printed) {
        if(text.text==L"已暂停") status=true;
        if(text.text==L"继续自动滚动") resume=true;
        if(text.text==L"滚轮 / 拖动查看") scroll=true;
        if(text.text==L"空格投票跳过") skip=true;
        Check(text.text.find(L"·")==std::wstring::npos,"toolbar does not depend on a missing separator glyph");
        for(const auto* name:names) if(text.text==name) namesDrawn.push_back(&text);
    }
    Check(status&&resume&&scroll&&skip,"all toolbar labels drawn completely at the current font size");
    const auto resumeRect=native::testing::ResumeButton();
    Check(resumeRect.x>=width/2&&resumeRect.x+resumeRect.w<width-18,"resume button fits at top right");
    if(width>=1920) {
        Check(namesDrawn.size()>=8,"all eight full player names are visible in compact columns");
        for(const auto* name:namesDrawn) Check(name->x>width/4&&name->x<width*3/4,
            "eight-player columns do not cling to the screen edge");
    }
    for(const auto& text:surface.printed) {
        const bool control=text.text==L"已暂停"||text.text==L"继续自动滚动"||
            text.text==L"滚轮 / 拖动查看"||text.text==L"空格投票跳过";
        if(!control) Check(text.y>lineHeight*2,"scrolling text never appears underneath the toolbar");
    }
    if(capture) {
        std::ofstream file(capture,std::ios::binary);
        file<<"{\"width\":"<<width<<",\"height\":"<<height<<",\"fontTall\":"<<lineHeight<<",\"rects\":[";
        bool comma=false;
        for(const auto& r:surface.filled) {
            if(comma) file<<',';comma=true;
            file<<'['<<r.x0<<','<<r.y0<<','<<r.x1<<','<<r.y1<<','<<r.red<<','<<r.green<<','<<r.blue<<']';
        }
        file<<"],\"text\":[";comma=false;
        for(const auto& text:surface.printed) {
            if(comma) file<<',';comma=true;
            file<<"{\"x\":"<<text.x<<",\"y\":"<<text.y<<",\"r\":"<<text.red<<",\"g\":"<<text.green<<",\"b\":"<<text.blue
                <<",\"text\":\""<<srcstats::EscapeJson(srcstats::ToUtf8(text.text))<<"\"}";
        }
        file<<"]}";
        Check(static_cast<bool>(file),"layout preview trace written");
        auto bitmapPath=std::filesystem::path(capture);bitmapPath.replace_extension(L".bmp");
        canvas.Save(bitmapPath);
    }
    native::StopView();native::testing::SetFocused(false);
}

} // namespace

namespace native {
Game game;
bool Game::MenuVisible() const { return menuVisible; }
void Game::Command(const char* command) const { commands.emplace_back(command); }
} // namespace native

int main(int argc,char** argv) {
    try {
        for (const auto count : {1u, 4u, 5u, 32u}) {
            TestRendererAtResolution(1024, 768, count);
            TestRendererAtResolution(1920, 1080, count);
            TestRendererAtResolution(3840, 2160, count);
        }
        TestNativeInputAndCursor();
        TestReportsWrittenByPlatform();
        TestCenteredEightPlayersAndCompleteToolbar(1024,768,24);
        TestCenteredEightPlayersAndCompleteToolbar(1024,768,46);
        TestCenteredEightPlayersAndCompleteToolbar(1920,1080,32);
        TestCenteredEightPlayersAndCompleteToolbar(2560,1600,46,argc>1?argv[1]:nullptr);
        TestCenteredEightPlayersAndCompleteToolbar(3840,2160,64);
        std::cout << "native renderer regression passed: exact surface slots, text arguments, player counts, resolutions, input, cursor restore, lifecycle, export\n";
        return 0;
    } catch (const std::exception& error) {
        native::StopView();
        std::cerr << "native renderer regression failed: " << error.what() << '\n';
        return 1;
    }
}
