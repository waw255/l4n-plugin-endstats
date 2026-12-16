#include "srcstats/core.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <string>

namespace {

void Check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}

void Near(double actual, double expected, const char* description) {
    Check(std::abs(actual - expected) < 0.00001, description);
}

srcstats::Snapshot MakeSnapshot(std::size_t count) {
    std::vector<srcstats::Player> players;
    for (std::size_t i = 0; i < count; ++i) {
        srcstats::Player player;
        player.name = L"幸存者 " + std::to_wstring(i);
        player.cast = L"扮演 Nick";
        player.character = static_cast<int>(i % 8);
        player.friendsId = static_cast<std::uint32_t>(10000 + i);
        player.local = i == 2;
        player.bot = i % 3 == 0;
        player.placeholder = i % 6 == 0;
        player.active = i % 5 != 0;
        player.firstOut = i == 1;
        player.stats.fill(0);
        player.stats[1] = static_cast<int>(i + 1);
        player.stats[11] = static_cast<int>(i);
        player.stats[12] = static_cast<int>(count - i);
        players.push_back(player);
    }
    return srcstats::BuildSnapshot(std::move(players),
        {{11, "accuracy", L"整体准确度", true, true},
         {12, "deaths", L"死亡数", false, false}}, "c1m4_atrium", "2026-12-06T12:34:56+08:00");
}

void TestRostersAndRanking() {
    for (const std::size_t count : {0u, 1u, 4u, 5u, 8u, 9u, 16u, 31u, 32u}) {
        auto snapshot = MakeSnapshot(count);
        Check(snapshot.players.size() == count, "roster count");
        Check(snapshot.blocks[0].rows.size() == count, "ranking count");
        Check(snapshot.totalKills == static_cast<std::int64_t>(count * (count + 1) / 2), "kill total");
        for (std::size_t i = 0; i < count; ++i) {
            Check(snapshot.blocks[0].rows[i].player == count - i - 1, "accuracy descending");
            Check(snapshot.blocks[1].rows[i].player == count - i - 1, "deaths ascending");
            Check(snapshot.blocks[0].rows[i].value.back() == L'%', "percent format");
            Check(snapshot.players[i].placeholder == (i % 6 == 0), "placeholder metadata");
            Check(snapshot.players[i].active == (i % 5 != 0), "alive metadata");
        }
    }
    auto capped = MakeSnapshot(40);
    Check(capped.players.size() == 32 && capped.blocks[0].rows.size() == 32, "hard cap");
    Check(capped.totalKills == 528, "capped total");
    auto snapshot = MakeSnapshot(4);
    snapshot.players[0].stats[0] = 7;
    snapshot.players[1].stats[0] = 7;
    snapshot.players[2].stats[0] = INT_MIN;
    snapshot.players[3].stats[0] = 0;
    const auto ascending = srcstats::BuildStatBlock(snapshot, {0, "ff", L"友伤", false, false});
    Check(ascending.rows.size() == 3, "unavailable values omitted");
    Check(ascending.rows[0].player == 3 && ascending.rows[1].player == 0 && ascending.rows[2].player == 1,
          "stable ascending tie ordering");
    const auto descending = srcstats::BuildStatBlock(snapshot, {0, "ff", L"友伤", true, false});
    Check(descending.rows[0].player == 0 && descending.rows[1].player == 1 && descending.rows[2].player == 3,
          "stable descending tie ordering");
    Check(srcstats::BuildStatBlock(snapshot, {-1, "bad", L"", true, false}).rows.empty(), "negative type");
    Check(srcstats::BuildStatBlock(snapshot, {64, "bad", L"", true, false}).rows.empty(), "invalid type");
}

void TestLayout() {
    for (const std::size_t count : {0u, 1u, 4u, 5u, 8u, 9u, 16u, 31u, 32u}) {
        const auto snapshot = MakeSnapshot(count);
        for (const float width : {1024.0f, 1920.0f, 3840.0f}) {
            srcstats::LayoutOptions options;
            options.width = width;
            auto layout = srcstats::BuildLayout(snapshot, options);
            Check(layout.blocks.size() == snapshot.blocks.size(), "all layout blocks");
            for (const auto& block : layout.blocks) {
                Check(block.cells.size() == count, "all cells placed");
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& cell = block.cells[i];
                    Check(cell.row == i && cell.column == (count > 4 ? i / 4 : 0), "column-major order");
                    Check(cell.bounds.x >= options.margin && cell.bounds.x + cell.bounds.w <= width - options.margin + 0.01f,
                          "horizontal screen bounds");
                    Check(cell.bounds.y >= block.top && cell.bounds.y + cell.bounds.h <= block.top + block.height + 0.01f,
                          "vertical block bounds");
                    if (count > 4) {
                        Near(cell.bounds.y, block.top + options.lineHeight + options.rowGap +
                             static_cast<float>(i % 4) * (options.lineHeight + options.rowGap), "four row grid");
                    }
                    for (std::size_t j = 0; j < i; ++j) {
                        const auto& other = block.cells[j].bounds;
                        Check(!other.Contains(cell.bounds.x + 0.1f, cell.bounds.y + 0.1f), "cells never overlap");
                    }
                }
                if (count > 4) {
                    const auto& first = block.cells.front().bounds;
                    const auto& last = block.cells.back().bounds;
                    Near(first.x + last.x + last.w, width, "player grid centered as a group");
                    if (count == 8) {
                        Check(first.x > width * 0.15f, "two columns stay near the center, not the screen edge");
                        Check(block.cells[4].bounds.x - first.x <= options.lineHeight * 15,
                              "two columns have a compact content-sized separation");
                    }
                }
            }
            Check(layout.height > 0 && layout.lastCenter <= layout.height, "content bounds");
        }
    }
    srcstats::Snapshot empty;
    Check(srcstats::BuildLayout(empty, {}).height == 0, "empty content height");
    auto snapshot = MakeSnapshot(32);
    snapshot.blocks[0].header = true;
    snapshot.blocks[1].memorial = true;
    const auto layout = srcstats::BuildLayout(snapshot, {});
    Check(layout.blocks[0].cells.back().column == 7, "eight columns at 32 players");
    Check(layout.blocks[0].cells.front().bounds.y > layout.blocks[0].title.y, "heading above grid");
    srcstats::Block gameStat;
    gameStat.id = "time";
    gameStat.title = L"战役总时间";
    gameStat.value = L"1 小时，32 分钟";
    snapshot.blocks.push_back(gameStat);
    const auto withGameStats = srcstats::BuildLayout(snapshot, {});
    const auto& valueBlock = withGameStats.blocks.back();
    Check(valueBlock.cells.empty() && valueBlock.value.w > 0, "game statistic has value rectangle");
    Check(valueBlock.title.x + valueBlock.title.w <= valueBlock.value.x, "title and game value do not overlap");
    Check(withGameStats.height > layout.height && withGameStats.lastCenter > layout.lastCenter, "game statistic included in content height");
    srcstats::Snapshot compact;
    compact.blocks = {gameStat,gameStat,gameStat};
    const auto info = srcstats::BuildLayout(compact, {});
    Near(info.blocks[1].top-info.blocks[0].top,29,"consecutive game information uses one line and a small gap");
    srcstats::Block blank;
    compact.blocks = {blank,blank,blank,blank,blank,gameStat};
    const auto spacers = srcstats::BuildLayout(compact, {});
    Near(spacers.blocks.back().top,19.2,"template blank runs do not accumulate section-sized gaps");
    auto measured = MakeSnapshot(8);
    srcstats::LayoutOptions metrics;
    metrics.width = 2560; metrics.lineHeight=46;
    metrics.measureText=[](const std::wstring&){return 400.f;};
    const auto measuredGrid=srcstats::BuildLayout(measured,metrics).blocks[0];
    Near(measuredGrid.cells.front().bounds.w,417,"grid uses supplied native font width");
    Near(measuredGrid.cells[4].bounds.x-measuredGrid.cells[0].bounds.x,463,"column gap stays close to one text line");
}

void TestScroll() {
    srcstats::Scroll scroll;
    scroll.Configure(1000, 400, 100, 2);
    Near(scroll.Offset(), -400, "initial entry below viewport");
    Near(scroll.Remaining(), 20, "estimated total includes delay hold fade");
    scroll.Advance(1);
    Near(scroll.Offset(), -400, "delay honored");
    Near(scroll.Remaining(), 19, "countdown tracks delay");
    scroll.Advance(3);
    Near(scroll.Offset(), -200, "automatic movement");
    scroll.Pause();
    const auto pausedRemaining = scroll.Remaining();
    scroll.Advance(999);
    Near(scroll.Remaining(), pausedRemaining, "paused timer");
    scroll.Seek(99999);
    Check(scroll.Paused() && !scroll.Finished() && scroll.AtEnd(), "manual seek to end pauses");
    scroll.Advance(999);
    Check(!scroll.Finished(), "manual end cannot finish");
    Near(scroll.Remaining(), 6, "resume retains final hold fade");
    scroll.Resume();
    scroll.Advance(5);
    Near(scroll.Alpha(), 1, "final hold opaque");
    scroll.Advance(0.5);
    Near(scroll.Alpha(), 0.5, "final fade");
    scroll.Advance(0.5);
    Check(scroll.Finished(), "automatic finish");
    Near(scroll.Remaining(), 0, "finished countdown");
    scroll.ScrollBy(-100);
    Check(scroll.Paused() && !scroll.Finished(), "manual review after ending fade resets timer");
    scroll.Seek(-99999);
    Near(scroll.Offset(), scroll.MinOffset(), "top boundary");
    scroll.Resume();
    scroll.Advance(4);
    const auto progress = scroll.Progress();
    scroll.Resize(2000, 800);
    Near(scroll.Progress(), progress, "resize preserves progress");
    Check(!scroll.Paused(), "resize keeps playback state");
    scroll.Pause();
    scroll.Resize(1000, 400, 900);
    Check(scroll.Paused(), "resize preserves manual pause");
    scroll.Configure(0, 400, 100);
    Check(scroll.Finished() && scroll.Remaining() == 0, "empty scroll ends safely");
    scroll.Configure(1000, 400, -1, 0, 900);
    Check(std::isfinite(scroll.Remaining()) && scroll.MaxOffset() == 700, "invalid speed and last center");
    scroll.Advance(-10);
    Near(scroll.Offset(), -400, "negative delta ignored");
}

void TestReportsAndEncoding() {
    auto snapshot = MakeSnapshot(5);
    snapshot.players[2].name = L"红魔の呆芙兰 <script>\" '&\\\n\U0001f31f";
    snapshot.players[2].cast = L"扮演 比尔（死者）";
    snapshot.players[0].stats[2] = INT_MIN;
    snapshot.map = "test<map>\"";
    const auto json = srcstats::ToJson(snapshot);
    Check(json.find("\\\"") != std::string::npos, "json quote escaping");
    Check(json.find("\\n") != std::string::npos, "json newline escaping");
    Check(json.find("\\\\") != std::string::npos, "json slash escaping");
    Check(json.find("null") != std::string::npos, "unavailable stat json null");
    const auto statStart = json.find("\"stats\":[") + std::string("\"stats\":[").size();
    const auto statEnd = json.find(']', statStart);
    Check(statStart < statEnd && std::count(json.begin() + static_cast<std::ptrdiff_t>(statStart),
          json.begin() + static_cast<std::ptrdiff_t>(statEnd), ',') == 63, "raw stat array matches 64-value client enum");
    Check(json.find("\"local\":true") != std::string::npos, "local player export");
    Check(json.find("\"placeholder\":true") != std::string::npos, "placeholder export");
    Check(json.find(srcstats::ToUtf8(L"红魔の呆芙兰")) != std::string::npos, "unicode names preserved");
    Check(srcstats::ToUtf8(L"\U0001f31f") == "\xf0\x9f\x8c\x9f", "astral unicode encoding");
    Check(srcstats::ToUtf8(std::wstring(1, static_cast<wchar_t>(0xd800))) == "\xef\xbf\xbd", "malformed surrogate replaced");
    const auto html = srcstats::ToHtml(snapshot);
    Check(html.find("<script>") == std::string::npos, "player html cannot inject markup");
    Check(html.find("&lt;script&gt;") != std::string::npos, "html text escaping");
    Check(html.find("&quot;") != std::string::npos && html.find("&#39;") != std::string::npos, "html attribute escaping");
    Check(html.find("class=\"row local\"") != std::string::npos, "local yellow row");
    Check(html.find("--rows:4;--cols:2") != std::string::npos, "html column-major grid");
    Check(html.find("title=\"") != std::string::npos, "full name tooltip");
    Check(html.find("test&lt;map&gt;&quot;") != std::string::npos, "map escaped");
    Check(srcstats::EscapeJson(std::string(1, '\x01')) == "\\u0001", "json control characters");
    snapshot.blocks[0].rows.push_back({999, L"42"});
    Check(srcstats::ToJson(snapshot).find("\"player\":999") == std::string::npos, "invalid report rows excluded");
    Check(srcstats::ToHtml(MakeSnapshot(32)).find("--rows:4;--cols:8") != std::string::npos, "32-person html grid");
    srcstats::Block cast;
    cast.id = "cast";
    cast.title = L"生还者";
    cast.header = true;
    cast.rows = {{2, snapshot.players[2].cast}};
    srcstats::Block gameStat;
    gameStat.id = "time";
    gameStat.title = L"战役总时间";
    gameStat.value = L"1 小时，32 分钟";
    snapshot.blocks = {cast, gameStat};
    const auto castHtml = srcstats::ToHtml(snapshot);
    const auto nameText = srcstats::EscapeHtml(srcstats::ToUtf8(snapshot.players[2].name));
    const auto castText = srcstats::EscapeHtml(srcstats::ToUtf8(snapshot.players[2].cast));
    Check(castHtml.find(nameText + "</span><span class=\"name\" title=\"" + castText) != std::string::npos,
          "HTML cast lists name before role with escaped tooltips");
    Check(castHtml.find("class=\"block grid header roster-center\"") != std::string::npos,
          "small cast roster centers names and roles");
    snapshot.blocks[0].id = "memorial";
    snapshot.blocks[0].header = false;
    snapshot.blocks[0].memorial = true;
    Check(srcstats::ToHtml(snapshot).find("class=\"block grid roster-center\"") != std::string::npos,
          "small memorial roster centers names");
    Check(srcstats::ToHtml(MakeSnapshot(4)).find("class=\"block single roster-center\"") == std::string::npos,
          "normal four-player statistics retain split alignment");
    Check(castHtml.find(srcstats::ToUtf8(gameStat.value)) != std::string::npos, "game value shown in HTML");
    Check(srcstats::ToJson(snapshot).find("\"value\":\"" + srcstats::ToUtf8(gameStat.value) + "\"") != std::string::npos,
          "game value preserved in JSON");
}

} // namespace

int main() {
    try {
        TestRostersAndRanking();
        TestLayout();
        TestScroll();
        TestReportsAndEncoding();
        std::cout << "core tests passed: rosters, rankings, layout, scroll, UTF-8, HTML, JSON\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "core test failure: " << error.what() << '\n';
        return 1;
    }
}
