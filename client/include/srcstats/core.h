#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace srcstats {

constexpr std::size_t kMaxPlayers = 32;
constexpr std::size_t kStatCount = 64;

struct Player {
    std::wstring name;
    std::wstring cast;
    int character = 0;
    std::uint32_t friendsId = 0;
    bool local = false;
    bool bot = false;
    bool placeholder = false;
    bool active = false;
    bool firstOut = false;
    std::array<int, kStatCount> stats{};
};

struct Row {
    std::size_t player = 0;
    std::wstring value;
};

struct Block {
    std::string id;
    std::wstring title;
    std::wstring value;
    std::vector<Row> rows;
    bool header = false;
    bool memorial = false;
};

struct Snapshot {
    std::string map;
    std::string timestamp;
    std::vector<Player> players;
    std::vector<Block> blocks;
    std::int64_t totalKills = 0;
};

// Disambiguate duplicate names in the UI without rewriting the cached name or JSON.
std::wstring DisplayName(const Snapshot& snapshot,std::size_t player);

struct StatSpec {
    int type = 0;
    std::string id;
    std::wstring title;
    bool descending = true;
    bool percent = false;
};

// Values equal to INT_MIN are unavailable and omitted. Ties retain roster order.
Block BuildStatBlock(const Snapshot& snapshot, const StatSpec& spec);
Snapshot BuildSnapshot(std::vector<Player> players,
                       const std::vector<StatSpec>& specs,
                       std::string map, std::string timestamp);

struct Rect {
    float x = 0;
    float y = 0;
    float w = 0;
    float h = 0;
    bool Contains(float px, float py) const;
};

struct Cell {
    std::size_t row = 0; // Index in Block::rows, not the player's roster index.
    std::size_t column = 0;
    Rect bounds;
};

struct LayoutBlock {
    std::size_t block = 0;
    Rect title;
    Rect value;
    std::vector<Cell> cells;
    float top = 0;
    float height = 0;
};

struct LayoutOptions {
    float width = 1920;
    float lineHeight = 24;
    float rowGap = 5;
    float blockGap = 28;
    float margin = 32;
    // Native UI supplies the active font's actual metrics. Headless callers
    // fall back to an estimate based on the line height.
    std::function<float(const std::wstring&)> measureText;
};

struct Layout {
    std::vector<LayoutBlock> blocks;
    float height = 0;
    float lastCenter = 0;
};

// Logical content coordinates: render by subtracting Scroll::Offset() from Y.
// More than four rows use a heading followed by a four-row, column-major grid.
Layout BuildLayout(const Snapshot& snapshot, const LayoutOptions& options);

class Scroll {
public:
    void Configure(double contentHeight, double viewportHeight, double speed,
                   double delay = 0, double lastCenter = -1);
    void Resize(double contentHeight, double viewportHeight,
                double lastCenter = -1);
    void Advance(double seconds);
    void Seek(double offset); // A manual seek always pauses, even at a boundary.
    void ScrollBy(double pixels);
    void Pause();
    void Resume();

    double Offset() const { return offset_; }
    double MaxOffset() const { return target_; }
    double MinOffset() const { return -viewport_; }
    double Remaining() const;
    double Progress() const;
    double Alpha() const;
    bool Paused() const { return paused_; }
    bool Finished() const { return finished_; }
    bool AtEnd() const { return offset_ >= target_; }

private:
    double content_ = 0;
    double viewport_ = 0;
    double speed_ = 1;
    double offset_ = 0;
    double target_ = 0;
    double delay_ = 0;
    double hold_ = 0;
    double fade_ = 0;
    bool paused_ = false;
    bool finished_ = false;
};

std::string ToUtf8(const std::wstring& text);
std::string EscapeJson(const std::string& text);
std::string EscapeHtml(const std::string& text);
std::string ToJson(const Snapshot& snapshot);
std::string ToHtml(const Snapshot& snapshot);

} // namespace srcstats
