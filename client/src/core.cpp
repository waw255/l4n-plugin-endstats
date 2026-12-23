#include "endstats/core.h"

#include <algorithm>
#include <cmath>
#include <climits>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace endstats {
namespace {

constexpr double kHoldSeconds = 5.0;
constexpr double kFadeSeconds = 1.0;

double FiniteNonnegative(double value) {
    return std::isfinite(value) ? (std::max)(0.0, value) : 0.0;
}

std::string Quote(const std::string& value) {
    return "\"" + EscapeJson(value) + "\"";
}

std::string Html(const std::wstring& value) {
    return EscapeHtml(ToUtf8(value));
}

void AppendUtf8(std::string& out, std::uint32_t point) {
    if (point <= 0x7f) {
        out.push_back(static_cast<char>(point));
    } else if (point <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (point >> 6)));
        out.push_back(static_cast<char>(0x80 | (point & 0x3f)));
    } else if (point <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (point >> 12)));
        out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (point & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (point >> 18)));
        out.push_back(static_cast<char>(0x80 | ((point >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (point & 0x3f)));
    }
}

} // namespace

std::wstring DisplayName(const Snapshot& snapshot,std::size_t player) {
    const auto& name=snapshot.players.at(player).name;
    for(std::size_t i=0;i<snapshot.players.size();++i) {
        if(i!=player && snapshot.players[i].name==name) return L"["+std::to_wstring(player+1)+L"] "+name;
    }
    return name;
}

Block BuildStatBlock(const Snapshot& snapshot, const StatSpec& spec) {
    Block block;
    block.id = spec.id;
    block.title = spec.title;
    if (spec.type < 0 || spec.type >= static_cast<int>(kStatCount)) {
        return block;
    }
    const auto type = static_cast<std::size_t>(spec.type);
    std::vector<std::size_t> ranking;
    const auto count = (std::min)(snapshot.players.size(), kMaxPlayers);
    for (std::size_t i = 0; i < count; ++i) {
        if (snapshot.players[i].stats[type] != INT_MIN) {
            ranking.push_back(i);
        }
    }
    std::stable_sort(ranking.begin(), ranking.end(), [&](std::size_t a, std::size_t b) {
        const int left = snapshot.players[a].stats[type];
        const int right = snapshot.players[b].stats[type];
        return spec.descending ? left > right : left < right;
    });
    for (const auto index : ranking) {
        block.rows.push_back({index, std::to_wstring(snapshot.players[index].stats[type]) +
                                        (spec.percent ? L"%" : L"")});
    }
    return block;
}

Snapshot BuildSnapshot(std::vector<Player> players,
                       const std::vector<StatSpec>& specs,
                       std::string map, std::string timestamp) {
    Snapshot snapshot;
    snapshot.map = std::move(map);
    snapshot.timestamp = std::move(timestamp);
    if (players.size() > kMaxPlayers) {
        players.resize(kMaxPlayers);
    }
    snapshot.players = std::move(players);
    for (const auto& player : snapshot.players) {
        if (player.stats[1] > 0) {
            snapshot.totalKills += player.stats[1];
        }
    }
    for (const auto& spec : specs) {
        snapshot.blocks.push_back(BuildStatBlock(snapshot, spec));
    }
    return snapshot;
}

bool Rect::Contains(float px, float py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
}

Layout BuildLayout(const Snapshot& snapshot, const LayoutOptions& options) {
    Layout result;
    const float width = (std::max)(64.0f, options.width);
    const float line = (std::max)(1.0f, options.lineHeight);
    const float gap = (std::max)(0.0f, options.rowGap);
    const float blockGap = (std::max)(0.0f, options.blockGap);
    const float margin = (std::min)((std::max)(0.0f, options.margin), width / 4);
    const float available = width - margin * 2;
    const auto measure = [&](const std::wstring& text) {
        if (options.measureText) return options.measureText(text);
        float pixels = 0;
        for (const auto c : text) pixels += c < 128 ? line * 0.5f : line;
        return pixels;
    };
    float y = 0;
    unsigned blankRun = 0;
    for (std::size_t i = 0; i < snapshot.blocks.size(); ++i) {
        const auto& block = snapshot.blocks[i];
        LayoutBlock placement;
        placement.block = i;
        placement.top = y;
        const auto count = (std::min)(block.rows.size(), kMaxPlayers);
        const bool blank = count == 0 && block.title.empty() && block.value.empty();
        const bool heading = count > 4 || block.header || block.memorial;
        if (blank) {
            // Template spacer runs must not multiply the normal inter-section
            // gap; two small spacer lines are sufficient for any run.
            placement.height = blankRun++ < 2 ? line * 0.4f : 0;
        } else if (count == 0) {
            if (block.value.empty()) {
                placement.title = {margin, y, available, line};
            } else {
                placement.title = {margin, y, available * 0.49f, line};
                placement.value = {width / 2, y, available * 0.5f, line};
            }
            placement.height = line;
        } else if (heading) {
            const auto columns = (count + 3) / 4;
            const float columnGap = (std::min)((std::max)(line, gap * 2),
                available / static_cast<float>(columns * 4));
            float preferredWidth = line * 6;
            for (std::size_t index = 0; index < count; ++index) {
                const auto& row = block.rows[index];
                if (row.player >= snapshot.players.size()) continue;
                const auto& player = snapshot.players[row.player];
                const auto text = block.id == "cast" ? player.name + L" " + row.value :
                    row.value.empty() ? player.name : row.value + L" " + player.name;
                preferredWidth = (std::max)(preferredWidth, measure(text) + gap + 12);
            }
            preferredWidth = (std::min)(preferredWidth, line * 14);
            const float columnWidth = (std::min)(preferredWidth,
                (available - columnGap * static_cast<float>(columns - 1)) / static_cast<float>(columns));
            const float gridWidth = columnWidth * static_cast<float>(columns) +
                columnGap * static_cast<float>(columns - 1);
            const float gridLeft = (width - gridWidth) / 2;
            placement.title = {margin, y, available, line};
            const auto rows = (std::min)(count, std::size_t{4});
            for (std::size_t index = 0; index < count; ++index) {
                const auto column = index / 4;
                placement.cells.push_back({index, column,
                    {gridLeft + static_cast<float>(column) * (columnWidth + columnGap),
                     y + line + gap + static_cast<float>(index % 4) * (line + gap),
                     columnWidth, line}});
            }
            placement.height = line + gap + static_cast<float>(rows) * line +
                               static_cast<float>(rows - 1) * gap;
        } else {
            const float split = width / 2;
            placement.title = {margin, y, split - margin - gap, line};
            const float columnWidth = width - margin - split;
            for (std::size_t index = 0; index < count; ++index) {
                placement.cells.push_back({index, 0,
                    {split, y + static_cast<float>(index) * (line + gap), columnWidth, line}});
            }
            placement.height = static_cast<float>(count) * line +
                               static_cast<float>(count - 1) * gap;
        }
        if (!blank) blankRun = 0;
        result.lastCenter = placement.top + placement.height / 2;
        const bool gameLine = !block.value.empty() && count == 0;
        const bool nextGameLine = i + 1 < snapshot.blocks.size() &&
            !snapshot.blocks[i + 1].value.empty() && snapshot.blocks[i + 1].rows.empty();
        const float followingGap = blank ? 0 : gameLine && nextGameLine ? gap : blockGap;
        y += placement.height + (i + 1 < snapshot.blocks.size() ? followingGap : 0);
        result.blocks.push_back(std::move(placement));
    }
    result.height = y;
    return result;
}

void Scroll::Configure(double contentHeight, double viewportHeight, double speed,
                       double delay, double lastCenter) {
    content_ = FiniteNonnegative(contentHeight);
    viewport_ = FiniteNonnegative(viewportHeight);
    speed_ = std::isfinite(speed) && speed > 0 ? speed : 1;
    target_ = (std::max)(0.0, (lastCenter >= 0 && std::isfinite(lastCenter)
                                ? lastCenter : content_) - viewport_ / 2);
    offset_ = -viewport_;
    delay_ = FiniteNonnegative(delay);
    hold_ = 0;
    fade_ = 0;
    paused_ = false;
    finished_ = content_ == 0;
}

void Scroll::Resize(double contentHeight, double viewportHeight, double lastCenter) {
    const double progress = Progress();
    content_ = FiniteNonnegative(contentHeight);
    viewport_ = FiniteNonnegative(viewportHeight);
    target_ = (std::max)(0.0, (lastCenter >= 0 && std::isfinite(lastCenter)
                                ? lastCenter : content_) - viewport_ / 2);
    offset_ = -viewport_ + progress * (target_ + viewport_);
}

void Scroll::Advance(double seconds) {
    if (paused_ || finished_ || !std::isfinite(seconds) || seconds <= 0) {
        return;
    }
    const auto consume = [&](double& phase, double limit) {
        const double used = (std::min)(seconds, (std::max)(0.0, limit - phase));
        phase += used;
        seconds -= used;
    };
    if (delay_ > 0) {
        const double consumed = (std::min)(delay_, seconds);
        delay_ -= consumed;
        seconds -= consumed;
    }
    if (offset_ < target_) {
        const double movingTime = (target_ - offset_) / speed_;
        const double used = (std::min)(seconds, movingTime);
        offset_ = (std::min)(target_, offset_ + used * speed_);
        seconds -= used;
    }
    if (offset_ >= target_) {
        consume(hold_, kHoldSeconds);
        if (hold_ >= kHoldSeconds) {
            consume(fade_, kFadeSeconds);
        }
        finished_ = fade_ >= kFadeSeconds;
    }
}

void Scroll::Seek(double offset) {
    if (!std::isfinite(offset)) {
        return;
    }
    offset_ = std::clamp(offset, -viewport_, target_);
    delay_ = 0;
    hold_ = 0;
    fade_ = 0;
    finished_ = false;
    paused_ = true;
}

void Scroll::ScrollBy(double pixels) {
    if (std::isfinite(pixels)) {
        Seek(offset_ + pixels);
    }
}

void Scroll::Pause() {
    paused_ = true;
}

void Scroll::Resume() {
    if (!finished_) {
        paused_ = false;
    }
}

double Scroll::Remaining() const {
    if (finished_) {
        return 0;
    }
    return delay_ + (std::max)(0.0, target_ - offset_) / speed_ +
           (kHoldSeconds - hold_) + (kFadeSeconds - fade_);
}

double Scroll::Progress() const {
    const double length = target_ + viewport_;
    return length > 0 ? std::clamp((offset_ + viewport_) / length, 0.0, 1.0) : 1.0;
}

double Scroll::Alpha() const {
    return finished_ ? 0 : std::clamp(1.0 - fade_ / kFadeSeconds, 0.0, 1.0);
}

std::string ToUtf8(const std::wstring& text) {
    std::string result;
    result.reserve(text.size() * 3);
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto point = static_cast<std::uint32_t>(text[i]);
        if (point >= 0xd800 && point <= 0xdbff) {
            if (i + 1 < text.size()) {
                const auto low = static_cast<std::uint32_t>(text[i + 1]);
                if (low >= 0xdc00 && low <= 0xdfff) {
                    point = 0x10000 + ((point - 0xd800) << 10) + low - 0xdc00;
                    ++i;
                } else {
                    point = 0xfffd;
                }
            } else {
                point = 0xfffd;
            }
        } else if ((point >= 0xdc00 && point <= 0xdfff) || point > 0x10ffff) {
            point = 0xfffd;
        }
        AppendUtf8(result, point);
    }
    return result;
}

std::string EscapeJson(const std::string& text) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (const unsigned char ch : text) {
        switch (ch) {
        case '\"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (ch < 0x20) {
                result += "\\u00";
                result += digits[ch >> 4];
                result += digits[ch & 0xf];
            } else {
                result.push_back(static_cast<char>(ch));
            }
        }
    }
    return result;
}

std::string EscapeHtml(const std::string& text) {
    std::string result;
    for (const char ch : text) {
        switch (ch) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '\"': result += "&quot;"; break;
        case '\'': result += "&#39;"; break;
        case '\0': result += "&#xfffd;"; break;
        default: result.push_back(ch);
        }
    }
    return result;
}

std::string ToJson(const Snapshot& snapshot) {
    std::ostringstream out;
    out << "{\n  \"schemaVersion\":1,\n  \"map\":" << Quote(snapshot.map)
        << ",\n  \"timestamp\":" << Quote(snapshot.timestamp)
        << ",\n  \"totalKills\":" << snapshot.totalKills << ",\n  \"players\":[";
    const auto playerCount = (std::min)(snapshot.players.size(), kMaxPlayers);
    for (std::size_t i = 0; i < playerCount; ++i) {
        const auto& player = snapshot.players[i];
        if (i != 0) out << ',';
        out << "\n    {\"index\":" << i << ",\"name\":" << Quote(ToUtf8(player.name))
            << ",\"cast\":" << Quote(ToUtf8(player.cast))
            << ",\"character\":" << player.character << ",\"friendsId\":" << player.friendsId
            << ",\"local\":" << (player.local ? "true" : "false")
            << ",\"bot\":" << (player.bot ? "true" : "false")
            << ",\"placeholder\":" << (player.placeholder ? "true" : "false")
            << ",\"active\":" << (player.active ? "true" : "false")
            << ",\"firstOut\":" << (player.firstOut ? "true" : "false") << ",\"stats\":[";
        for (std::size_t stat = 0; stat < player.stats.size(); ++stat) {
            if (stat != 0) out << ',';
            if (player.stats[stat] == INT_MIN) out << "null";
            else out << player.stats[stat];
        }
        out << "]}";
    }
    out << "\n  ],\n  \"blocks\":[";
    for (std::size_t i = 0; i < snapshot.blocks.size(); ++i) {
        const auto& block = snapshot.blocks[i];
        if (i != 0) out << ',';
        out << "\n    {\"id\":" << Quote(block.id) << ",\"title\":" << Quote(ToUtf8(block.title))
            << ",\"value\":" << Quote(ToUtf8(block.value))
            << ",\"header\":" << (block.header ? "true" : "false")
            << ",\"memorial\":" << (block.memorial ? "true" : "false") << ",\"rows\":[";
        std::size_t emitted = 0;
        for (const auto& row : block.rows) {
            if (row.player >= playerCount || emitted >= kMaxPlayers) continue;
            if (emitted++ != 0) out << ',';
            out << "{\"player\":" << row.player << ",\"value\":" << Quote(ToUtf8(row.value)) << '}';
        }
        out << "]}";
    }
    out << "\n  ]\n}\n";
    return out.str();
}

std::string ToHtml(const Snapshot& snapshot) {
    std::ostringstream out;
    out << "<!doctype html>\n<html lang=\"zh-CN\"><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
           "<title>终局统计 — " << EscapeHtml(snapshot.map) << "</title>\n"
           "<style>"
           "*{box-sizing:border-box}body{margin:0;background:#000;color:#fff;"
           "font:20px/1.5 'Microsoft YaHei','Noto Sans CJK SC',sans-serif}"
           "main{max-width:1920px;margin:0 auto;padding:64px 32px 100px}"
           "h1{font-size:27px;text-align:center;margin:0 0 12px}"
           ".meta{text-align:center;color:#aaa;font-size:14px;margin-bottom:60px}"
           ".block{margin:0 0 28px}.title{margin:0;font-size:20px;font-weight:400}"
           ".single{display:grid;grid-template-columns:1fr 1fr;gap:18px}"
           ".single>.title{text-align:right}.center{text-align:center}"
           ".header>.title{font-size:23px}.grid>.title{text-align:center;margin-bottom:14px}"
           ".rows{display:grid;grid-auto-flow:column;grid-template-rows:repeat(var(--rows),auto);"
           "grid-template-columns:repeat(var(--cols),minmax(0,1fr));gap:5px 18px}"
           ".grid .rows{width:calc(var(--cols)*14em + (var(--cols) - 1)*1.25em);"
           "max-width:100%;margin-inline:auto;column-gap:1.25em}"
           ".compact{margin-bottom:5px}.spacer{height:.4em;margin:0}"
           ".row{display:flex;gap:8px;min-width:0;white-space:nowrap}.number{flex-shrink:0}"
           ".name{overflow:hidden;text-overflow:ellipsis}.local{color:#f3f544}"
           ".single .rows{display:flex;flex-direction:column;gap:5px}"
           ".roster-center .row{justify-content:center}"
           ".value{text-align:left}.blank{height:12px}"
           "@media(max-width:1250px){.grid .rows{grid-template-columns:repeat(min(var(--cols),2),minmax(0,1fr));"
           "grid-template-rows:repeat(var(--half),auto)}}"
           "@media(max-width:900px){body{font-size:17px}main{padding:40px 24px}.rows{column-gap:12px}}"
           "@media(max-width:650px){.grid .rows,.single{display:flex;flex-direction:column}.single>.title{text-align:left}}"
           "</style>\n<main><h1>终局统计</h1><div class=\"meta\">"
        << EscapeHtml(snapshot.map) << " · " << EscapeHtml(snapshot.timestamp) << "</div>\n";
    const auto playerCount = (std::min)(snapshot.players.size(), kMaxPlayers);
    unsigned blankRun = 0;
    for (std::size_t blockIndex = 0; blockIndex < snapshot.blocks.size(); ++blockIndex) {
        const auto& block = snapshot.blocks[blockIndex];
        std::vector<const Row*> rows;
        for (const auto& row : block.rows) {
            if (row.player < playerCount && rows.size() < kMaxPlayers) rows.push_back(&row);
        }
        const bool grid = rows.size() > 4 || block.header || block.memorial;
        const bool centerRoster = rows.size() <= 4 && (block.id == "cast" || block.memorial);
        const bool blank = rows.empty() && block.title.empty() && block.value.empty();
        if (blank) {
            if (blankRun++ < 2) out << "<div class=\"spacer\"></div>\n";
            continue;
        }
        blankRun = 0;
        const bool compact = !block.value.empty() && rows.empty() &&
            blockIndex + 1 < snapshot.blocks.size() &&
            !snapshot.blocks[blockIndex + 1].value.empty() && snapshot.blocks[blockIndex + 1].rows.empty();
        out << "<section class=\"block " << (rows.empty() && block.value.empty() ? "center" : grid ? "grid" : "single")
            << (block.header ? " header" : "") << (centerRoster ? " roster-center" : "")
            << (compact ? " compact" : "") << "\">";
        out << "<h2 class=\"title\">" << Html(block.title) << "</h2>";
        if (!block.value.empty()) out << "<div class=\"value\">" << Html(block.value) << "</div>";
        if (!rows.empty()) {
            const auto cols = (std::min)(std::size_t{4}, (rows.size() + 3) / 4);
            const auto lines = (rows.size() + cols - 1) / cols;
            out << "<div class=\"rows\" style=\"--rows:" << (rows.size()<=8 ? (std::min)(rows.size(),std::size_t{4}) : lines)
                << ";--cols:" << cols << ";--half:" << (std::max)(lines,(rows.size()+1)/2) << "\">";
            for (const auto* row : rows) {
                const auto& player = snapshot.players[row->player];
                out << "<div class=\"row" << (player.local ? " local" : "") << "\">";
                const auto name = "<span class=\"name\" title=\"" + Html(player.name) + "\">" +
                                  Html(DisplayName(snapshot,row->player)) + "</span>";
                if (block.id == "cast") {
                    out << name << "<span class=\"name\" title=\"" << Html(row->value) << "\">"
                        << Html(row->value) << "</span>";
                } else {
                    out << "<span class=\"number\">" << Html(row->value) << "</span>" << name;
                }
                out << "</div>";
            }
            out << "</div>";
        }
        out << "</section>\n";
    }
    out << "</main></html>\n";
    return out.str();
}

} // namespace endstats
