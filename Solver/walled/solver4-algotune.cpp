#include "nqueens.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>

namespace {

// Adapts the segment search from the AlgoTune queens_with_obstacles GPT-5.4 run.
// https://algotune.io/queens_with_obstacles_openrouter_openai_gpt-5.4.html
// The Walled tester requires every optimal board, so the search also visits
// branches that can tie the incumbent. It runs to completion with standard C++.
constexpr int maxSize = 12;
constexpr int maxCells = maxSize * maxSize;
constexpr int axisCount = 4;
using Cell = std::uint8_t;
using Queen = std::pair<int, int>;
using Board = std::vector<Queen>;
using Boards = std::vector<Board>;
using Grid = std::vector<std::string>;

struct Segment {
    std::array<Cell, maxSize> cells{};
    int size = 0;
};

struct Family {
    std::array<Segment, maxCells> segments{};
    std::array<Cell, maxCells> segmentOf{};
    int count = 0;
};

void buildFamily(int n, const Grid& grid, int dr, int dc, Family& family) {
    const auto open = [&](int r, int c) {
        return r >= 0 && r < n && c >= 0 && c < n && grid[r][c] != 'W';
    };

    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            if (!open(r, c) || open(r - dr, c - dc)) continue;
            const int id = family.count++;
            auto& segment = family.segments[id];
            for (int y = r, x = c; open(y, x); y += dr, x += dc) {
                const int cell = y * n + x;
                segment.cells[segment.size++] = static_cast<Cell>(cell);
                family.segmentOf[cell] = static_cast<Cell>(id);
            }
        }
    }
}

template<std::size_t MaskSize>
class SegmentSearch {
    using Mask = std::bitset<MaskSize>;
    using Masks = std::array<Mask, axisCount - 1>;

    struct Option {
        Masks conflicts;
        Cell cell;
    };

public:
    SegmentSearch(int n, const std::array<Family, axisCount>& families, int primary)
        : n(n), segmentCount(families[primary].count) {
        const auto& segments = families[primary].segments;
        std::array<int, maxCells> order;
        for (int i = 0; i < segmentCount; ++i) order[i] = i;
        std::sort(order.begin(), order.begin() + segmentCount, [&](int a, int b) {
            if (segments[a].size != segments[b].size) return segments[a].size < segments[b].size;
            return a < b;
        });

        int next = 0;
        for (int i = 0; i < segmentCount; ++i) {
            const auto& segment = segments[order[i]];
            for (int j = 0; j < segment.size; ++j) {
                const Cell cell = segment.cells[j];
                auto& option = options[next++];
                option.cell = cell;
                int maskIndex = 0;
                for (int axis = 0; axis < axisCount; ++axis) {
                    if (axis != primary) option.conflicts[maskIndex++].set(families[axis].segmentOf[cell]);
                }
            }
            offsets[i + 1] = next;
        }

        // An extension uses at most one as-yet unused segment from each family
        // per queen. The suffix masks discard segments with no remaining cells.
        for (int i = segmentCount - 1; i >= 0; --i) {
            suffix[i] = suffix[i + 1];
            for (int j = offsets[i]; j < offsets[i + 1]; ++j) {
                suffix[i] = with(suffix[i], options[j].conflicts);
            }
        }
    }

    Boards run() {
        best = greedyCount();
        search(0, 0, {});
        return std::move(answers);
    }

private:
    int n;
    int segmentCount;
    int best = 0;
    std::array<int, maxCells + 1> offsets{};
    std::array<Option, maxCells> options;
    std::array<Masks, maxCells + 1> suffix{};
    std::array<Queen, maxCells> chosen;
    Boards answers;

    static bool compatible(const Masks& used, const Masks& candidate) {
        return (used[0] & candidate[0]).none() && (used[1] & candidate[1]).none() &&
               (used[2] & candidate[2]).none();
    }

    static Masks with(const Masks& a, const Masks& b) {
        return {a[0] | b[0], a[1] | b[1], a[2] | b[2]};
    }

    int greedyCount() const {
        Masks used{};
        int count = 0;
        for (int i = 0; i < segmentCount; ++i) {
            for (int j = offsets[i]; j < offsets[i + 1]; ++j) {
                const auto& candidate = options[j].conflicts;
                if (!compatible(used, candidate)) continue;
                used = with(used, candidate);
                ++count;
                break;
            }
        }
        return count;
    }

    void search(int segment, int depth, const Masks& used) {
        const int needed = best - depth;
        const int remaining = segmentCount - segment;
        if (remaining < needed) return;
        if (remaining == 0) {
            if (depth > best) {
                best = depth;
                answers.clear();
            }
            answers.emplace_back(chosen.begin(), chosen.begin() + depth);
            return;
        }

        if (needed > 0) {
            for (int i = 0; i < axisCount - 1; ++i) {
                const auto free = (suffix[segment][i] & ~used[i]).count();
                if (free < static_cast<std::size_t>(needed)) return;
            }
        }

        for (int j = offsets[segment]; j < offsets[segment + 1]; ++j) {
            const auto& option = options[j];
            if (!compatible(used, option.conflicts)) continue;
            chosen[depth] = {option.cell / n, option.cell % n};
            search(segment + 1, depth + 1, with(used, option.conflicts));
        }
        if (depth + remaining - 1 >= best) search(segment + 1, depth, used);
    }
};

}  // namespace

std::vector<std::vector<std::pair<int, int>>> solveWalled(int n, const std::vector<std::string>& grid) {
    if (n < 1 || n > maxSize || grid.size() != static_cast<std::size_t>(n)) return {};
    for (const auto& row : grid) {
        if (row.size() != static_cast<std::size_t>(n)) return {};
    }

    constexpr int directions[axisCount][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
    std::array<Family, axisCount> families;
    int primary = 0;
    int largest = 0;
    for (int axis = 0; axis < axisCount; ++axis) {
        buildFamily(n, grid, directions[axis][0], directions[axis][1], families[axis]);
        if (families[axis].count < families[primary].count) primary = axis;
        largest = std::max(largest, families[axis].count);
    }

    if (largest <= 64) return SegmentSearch<64>(n, families, primary).run();
    return SegmentSearch<maxCells>(n, families, primary).run();
}
