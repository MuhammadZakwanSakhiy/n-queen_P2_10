#include "nqueens.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>

namespace {

using Queen = std::pair<int, int>;
using Board = std::vector<Queen>;
using Boards = std::vector<Board>;
using Grid = std::vector<std::string>;
using Word = std::uint64_t;
constexpr int maxSize = 12;
constexpr int maxCells = maxSize * maxSize;
constexpr int maxWords = 3;
constexpr int maxSlots = 64 * maxWords;

int bitCount(Word bits) {
    return static_cast<int>(std::bitset<64>(bits).count());
}

int firstBit(Word bits) {
    return bitCount((bits & (Word{0} - bits)) - 1);
}

class SparseSolver {
public:
    explicit SparseSolver(int n) : n(n), full((1u << n) - 1) {}

    Boards empty() {
        for (int col = 0; col < n / 2; ++col) start(col, true);
        if (n % 2 != 0) start(n / 2, false);
        return std::move(answers);
    }

    Boards singleWall(int wallRow, int wallCol) {
        wall = 1u << wallCol;
        splitRow = wallRow;
        firstSegment = wall - 1;
        for (int r = n - 1; r >= 0; --r) {
            open[r] = r == wallRow ? full ^ wall : full;
            remainingRows[r] = remainingRows[r + 1] + 1;
            if (r == wallRow && wallCol > 0 && wallCol + 1 < n) ++remainingRows[r];
            remainingCols[r] = remainingCols[r + 1] + bitCount(open[r] & ~open[r + 1]);
        }
        if (wallCol == 0 || wallCol + 1 == n) {
            for (int row = 0; row < n; ++row) chosen[row].first = row;
            fillRows(0, 0, 0, 0);
            if (!answers.empty()) return std::move(answers);
        }
        // Try exact cardinalities from the segment upper bound down.
        for (best = std::min(remainingRows[0], remainingCols[0]); best >= 0; --best) {
            withWall(0, 0, 0, 0, 0);
            if (!answers.empty()) break;
        }
        return std::move(answers);
    }

private:
    int n;
    unsigned full;
    int splitRow;
    unsigned wall;
    unsigned firstSegment;
    unsigned open[maxSize + 1]{};
    int remainingRows[maxSize + 1]{};
    int remainingCols[maxSize + 1]{};
    Queen chosen[maxSize + 1];
    Boards answers;
    int best = 0;

    void start(int col, bool reflect) {
        const unsigned bit = 1u << col;
        chosen[0] = {0, col};
        withoutWalls(1, bit, bit << 1, bit >> 1, reflect);
    }

    void withoutWalls(int row, unsigned cols, unsigned left, unsigned right, bool reflect) {
        if (cols == full) {
            answers.emplace_back(chosen, chosen + n);
            if (reflect) {
                auto& mirror = answers.emplace_back(chosen, chosen + n);
                for (auto& queen : mirror) queen.second = n - 1 - queen.second;
            }
            return;
        }
        unsigned available = full & ~(cols | left | right);
        while (available != 0) {
            const unsigned bit = available & (0u - available);
            available ^= bit;
            chosen[row] = {row, firstBit(bit)};
            withoutWalls(row + 1, cols | bit, (left | bit) << 1, (right | bit) >> 1, reflect);
        }
    }

    void fillRows(int row, unsigned cols, unsigned left, unsigned right) {
        if (row == splitRow) {
            cols &= open[row];
            left &= open[row];
            right &= open[row];
        }
        unsigned available = open[row] & ~(cols | left | right);
        if (row == n - 2) {
            const unsigned ends = open[row + 1] & ~(cols | (left << 1) | (right >> 1));
            if (!ends) return;
            while (available) {
                const unsigned bit = available & (0u - available);
                available ^= bit;
                unsigned final = ends & ~(bit | (bit << 1) | (bit >> 1));
                chosen[row].second = static_cast<int>(std::bitset<maxSize>(bit - 1).count());
                while (final) {
                    const unsigned lastBit = final & (0u - final);
                    final ^= lastBit;
                    chosen[row + 1].second = static_cast<int>(std::bitset<maxSize>(lastBit - 1).count());
                    answers.emplace_back(chosen, chosen + n);
                }
            }
            return;
        }
        while (available != 0) {
            const unsigned bit = available & (0u - available);
            available ^= bit;
            chosen[row].second = static_cast<int>(std::bitset<maxSize>(bit - 1).count());
            fillRows(row + 1, cols | bit, (left | bit) << 1, (right | bit) >> 1);
        }
    }

    void withWall(int row, int depth, unsigned cols, unsigned left, unsigned right) {
        if (depth + remainingRows[row] < best) return;
        if (row == n) {
            answers.emplace_back(chosen, chosen + depth);
            return;
        }

        // An absorbed vertical attack leaves one placed queen outside the remaining segments.
        if (row == splitRow) {
            const unsigned absorbed = static_cast<unsigned>((cols & wall) != 0);
            cols = (cols & open[row]) | (absorbed << maxSize);
            left &= open[row];
            right &= open[row];
        }
        if (remainingCols[row] + static_cast<int>(cols >> maxSize) < best) return;
        const unsigned available = open[row] & ~(cols | left | right);
        if (row == splitRow) {
            unsigned first = available & firstSegment;
            const unsigned second = available & ~firstSegment;
            while (first != 0) {
                const unsigned bit = first & (0u - first);
                first ^= bit;
                chosen[depth] = {row, firstBit(bit)};
                finishRow(row, depth + 1, cols | bit, left | bit, right | bit, second);
            }
            finishRow(row, depth, cols, left, right, second);
        } else {
            finishRow(row, depth, cols, left, right, available);
        }
    }

    void finishRow(int row, int depth, unsigned cols, unsigned left, unsigned right,
                   unsigned available) {
        while (available != 0) {
            const unsigned bit = available & (0u - available);
            available ^= bit;
            chosen[depth] = {row, firstBit(bit)};
            withWall(row + 1, depth + 1, cols | bit, (left | bit) << 1, (right | bit) >> 1);
        }
        if (depth + remainingRows[row + 1] >= best)
            withWall(row + 1, depth, cols, left << 1, right >> 1);
    }
};

struct Segment {
    std::uint8_t cells[maxSize]{};
    int count = 0;
    int weight = 0;
};

struct Layout {
    // Each segment occupies a contiguous field wholly contained in one word.
    Word first[maxWords]{};
    Word last[maxWords]{};
    Word occupied[maxWords]{};
    Word segments[maxSlots]{};
    std::uint8_t vertices[maxSlots]{};
    std::uint8_t slotOf[maxCells]{};
    Word spread[maxWords][4]{};
    int words = 0;

    void pack(const Segment* groups, int count) {
        int length[maxWords]{};
        for (int i = 0; i < count; ++i) {
            const auto& group = groups[i];
            int w = 0;
            while (length[w] + group.count > 64) ++w;
            words = std::max(words, w + 1);
            const int start = length[w];
            const int end = start + group.count - 1;
            first[w] |= Word{1} << start;
            last[w] |= Word{1} << end;
            const Word mask = ((Word{1} << group.count) - 1) << start;
            segments[w * 64 + end] = mask;
            occupied[w] |= mask;
            for (int j = 0; j < group.count; ++j) {
                const int slot = w * 64 + start + j;
                vertices[slot] = group.cells[j];
                slotOf[group.cells[j]] = slot;
            }
            length[w] += group.count;
        }
        for (int w = 0; w < words; ++w) {
            spread[w][0] = occupied[w] & ~last[w];
            for (int i = 1; i < 4; ++i)
                spread[w][i] = spread[w][i - 1] & (spread[w][i - 1] >> (1 << (i - 1)));
        }
    }
};

struct Graph {
    Queen position[maxCells];
    Word adjacency[maxCells][maxWords]{};
    Layout primary, secondary;
    int count = 0;

    Graph(int n, const Grid& grid) {
        int index[maxSize][maxSize];
        for (int r = 0; r < n; ++r) {
            for (int c = 0; c < n; ++c) {
                index[r][c] = -1;
                if (grid[r][c] == 'W') continue;
                index[r][c] = count;
                position[count++] = {r, c};
            }
        }
        Segment groups[4][maxCells];
        const int counts[] = {
            build(n, index, 0, 1, groups[0]),
            build(n, index, 1, 0, groups[1]),
            build(n, index, 1, 1, groups[2]),
            build(n, index, 1, -1, groups[3]),
        };
        std::array<int, 4> axes = {0, 1, 2, 3};
        if (std::min(counts[2], counts[3]) + 3 < std::min(counts[0], counts[1])) {
            std::sort(axes.begin(), axes.end(), [&](int a, int b) { return counts[a] < counts[b]; });
        }
        const int first = axes[0], second = axes[1];
        if (n * n * 3 >= count * 4) {
            order(groups[first], counts[first]);
            order(groups[second], counts[second]);
        }
        primary.pack(groups[first], counts[first]);
        secondary.pack(groups[second], counts[second]);
    }


    void order(Segment* groups, int numGroups) const {
        for (int i = 0; i < numGroups; ++i) {
            auto& group = groups[i];
            int degree = 0;
            for (int j = 0; j < group.count; ++j) {
                const auto* adj = adjacency[group.cells[j]];
                for (int k = 0; k < maxWords; ++k) degree += bitCount(adj[k]);
            }
            group.weight = degree * 16 / group.count;
        }
        std::sort(groups, groups + numGroups, [](const auto& a, const auto& b) {
            return a.weight > b.weight;
        });
    }

    int build(int n, const int (&index)[maxSize][maxSize], int dr, int dc, Segment* groups) {
        auto free = [&](int r, int c) {
            return r >= 0 && r < n && c >= 0 && c < n && index[r][c] >= 0;
        };
        int count = 0;
        for (int r = 0; r < n; ++r) {
            for (int c = 0; c < n; ++c) {
                if (index[r][c] < 0 || free(r - dr, c - dc)) continue;
                Segment segment;
                Word mask[maxWords]{};
                for (int y = r, x = c; free(y, x); y += dr, x += dc) {
                    const int cell = index[y][x];
                    segment.cells[segment.count++] = cell;
                    mask[cell / 64] |= Word{1} << (cell % 64);
                }
                for (int i = 0; i < segment.count; ++i) {
                    auto* neighbors = adjacency[segment.cells[i]];
                    for (int w = 0; w < maxWords; ++w) neighbors[w] |= mask[w];
                }
                groups[count++] = segment;
            }
        }
        return count;
    }
};

template<int Words>
struct Bits {
    Word word[Words]{};

    bool any() const {
        Word combined = 0;
        for (auto value : word) combined |= value;
        return combined != 0;
    }

    bool single() const {
        Word found = 0;
        for (auto word : word) {
            if (!word) continue;
            if (found || (word & (word - 1))) return false;
            found = word;
        }
        return found != 0;
    }

    void set(int slot) { word[slot / 64] |= Word{1} << (slot % 64); }
    void clear(int slot) { word[slot / 64] &= ~(Word{1} << (slot % 64)); }

    int first() const {
        for (int i = 0; i < Words - 1; ++i)
            if (word[i]) return i * 64 + firstBit(word[i]);
        return (Words - 1) * 64 + firstBit(word[Words - 1]);
    }

    int count() const {
        int total = 0;
        for (auto value : word) total += bitCount(value);
        return total;
    }

    Bits without(const Bits& other) const {
        Bits result;
        for (int w = 0; w < Words; ++w) result.word[w] = word[w] & ~other.word[w];
        return result;
    }

    Bits intersect(const Bits& other) const {
        Bits result;
        for (int w = 0; w < Words; ++w) result.word[w] = word[w] & other.word[w];
        return result;
    }
};

template<int Words>
class PackedSolver {
    using B = Bits<Words>;

    struct State {
        B primary, secondary;

        State without(const State& other) const {
            return {primary.without(other.primary), secondary.without(other.secondary)};
        }
    };

    struct Status {
        B active, afterFirst;
        int count = 0;
    };

public:
    explicit PackedSolver(const Graph& graph) : graph(graph) {
        for (int i = 0; i < graph.count; ++i) {
            for (int w = 0; w < maxWords; ++w) {
                for (Word neighbors = graph.adjacency[i][w]; neighbors; neighbors &= neighbors - 1) {
                    const int id = w * 64 + firstBit(neighbors);
                    attacks[i].primary.set(graph.primary.slotOf[id]);
                    attacks[i].secondary.set(graph.secondary.slotOf[id]);
                }
            }
        }
    }

    Boards run() {
        State candidates;
        for (int w = 0; w < Words; ++w) {
            candidates.primary.word[w] = graph.primary.occupied[w];
            candidates.secondary.word[w] = graph.secondary.occupied[w];
        }
        while (candidates.primary.any()) {
            const auto component = connected(candidates);
            const int lower = initialBest(component);
            const int upper = std::min(status(component.primary, graph.primary).count,
                                       status(component.secondary, graph.secondary).count);
            best = lower + 1;
            if (lower < upper) search<false>(component, 0);
            components.push_back({component, best - 1, component.primary.count()});
            candidates = candidates.without(component);
        }
        // Process larger components first so that repeated searches handle smaller sets.
        std::sort(components.begin(), components.end(), [](const auto& a, const auto& b) {
            return a.cells > b.cells;
        });
        // With one queen per component, each of its cells is an entire local choice.
        // The product counts the final boards without constructing any partial boards.
        std::size_t combinations = 1;
        for (const auto& component : components) {
            if (component.maximum != 1 || combinations > answers.max_size() / component.cells) {
                combinations = 0;
                break;
            }
            combinations *= component.cells;
        }
        answers.reserve(combinations);
        enumerate(0, 0);
        return std::move(answers);
    }

private:
    const Graph& graph;
    State attacks[maxCells];
    Queen chosen[maxCells];
    int best = 0;
    Boards answers;

    struct Component {
        State candidates;
        int maximum;
        int cells;
    };
    std::vector<Component> components;
    std::size_t active = 0;

    static Status status(const B& candidates, const Layout& layout) {
        Status result;
        for (int w = 0; w < Words; ++w) {
            const Word high = layout.last[w];
            const Word cells = candidates.word[w];

            // Set each last bit to stop borrows at segment boundaries. Intersecting with
            // the original cells clears the first surviving bit in each segment.
            const Word difference = (cells | high) - layout.first[w];
            const Word active = (cells | difference) & high;
            result.active.word[w] = active;
            result.afterFirst.word[w] = cells & difference;
            result.count += bitCount(active);
        }
        return result;
    }

    static B singletons(const Status& info, const Layout& layout) {
        B result;
        for (int w = 0; w < Words; ++w) {
            const Word high = layout.last[w];
            const Word rest = info.afterFirst.word[w];
            const Word multiple = (rest | ((rest | high) - layout.first[w])) & high;
            result.word[w] = info.active.word[w] ^ multiple;
        }
        return result;
    }

    static int pivot(const B& candidates, const Layout& layout, const B& active, const B& single) {
        if (single.any()) return single.first();
        int selected = 0;
        int smallest = maxSize + 1;
        for (int w = 0; w < Words; ++w) {
            for (Word groups = active.word[w]; groups; groups &= groups - 1) {
                const int head = w * 64 + firstBit(groups);
                const int size = bitCount(candidates.word[w] & layout.segments[head]);
                if (size == 2) return head;
                if (size < smallest) {
                    selected = head;
                    smallest = size;
                }
            }
        }
        return selected;
    }

    int greedy(State available, unsigned seed = 0) const {
        int size = 0;
        while (available.primary.any()) {
            int selected = 0;
            int smallest = maxCells + 1;
            for (int w = 0; w < Words && smallest > 1; ++w) {
                for (Word options = available.primary.word[w]; options; options &= options - 1) {
                    const int cell = graph.primary.vertices[w * 64 + firstBit(options)];
                    const int degree = available.primary.intersect(attacks[cell].primary).count();
                    bool choose = degree < smallest;
                    if (seed != 0 && degree == smallest) {
                        seed ^= seed << 13;
                        seed ^= seed >> 17;
                        seed ^= seed << 5;
                        choose = (seed & 3u) == 0;
                    }
                    if (choose) {
                        smallest = degree;
                        selected = cell;
                        if (degree == 1) break;
                    }
                }
            }
            available = available.without(attacks[selected]);
            ++size;
        }
        return size;
    }

    int initialBest(const State& candidates) const {
        int result = greedy(candidates);
        if (graph.count >= 70 && graph.count < 125) {
            for (unsigned seed : {0x96a525b7u, 0x35f4fe87u, 0x1345b1edu, 0x24afe197u,
                                  0x3435ca53u, 0x65aa791bu, 0xe3ccadd3u}) {
                result = std::max(result, greedy(candidates, seed));
            }
        }
        return result;
    }

    template<bool Emit>
    void record(int depth) {
        if (depth < best) return;
        if constexpr (Emit) {
            if (active + 1 == components.size())
                answers.emplace_back(chosen, chosen + depth);
            else
                enumerate(active + 1, depth);
        } else {
            best = depth + 1;
        }
    }

    void enumerate(std::size_t index, int depth) {
        const int previousBest = best;
        const auto previousIndex = active;
        active = index;
        best = depth + components[index].maximum;
        search<true>(components[index].candidates, depth);
        best = previousBest;
        active = previousIndex;
    }

    static B singletonCells(const B& candidates, const Layout& layout, const B& single) {
        B result;
        for (int w = 0; w < Words; ++w) {
            Word expanded = single.word[w];
            expanded |= (expanded >> 1) & layout.spread[w][0];
            expanded |= (expanded >> 2) & layout.spread[w][1];
            expanded |= (expanded >> 4) & layout.spread[w][2];
            expanded |= (expanded >> 8) & layout.spread[w][3];
            result.word[w] = candidates.word[w] & expanded;
        }
        return result;
    }

    template<bool Primary>
    bool singletonBoundFails(B remaining, const Layout& layout, int spare) const {
        // A mutually attacking group of k singleton cells reduces the upper bound by k - 1.
        for (int w = 0; w < Words; ++w) {
            while (remaining.word[w]) {
                const int slot = w * 64 + firstBit(remaining.word[w]);
                remaining.word[w] &= remaining.word[w] - 1;
                const auto& attack = attacks[layout.vertices[slot]];
                B conflicts = remaining.intersect(Primary ? attack.primary : attack.secondary);
                while (conflicts.any()) {
                    if (--spare < 0) return true;
                    const int other = conflicts.first();
                    const Word bit = Word{1} << (other % 64);
                    remaining.word[other / 64] &= ~bit;
                    conflicts.word[other / 64] &= ~bit;
                    const auto& otherAttack = attacks[layout.vertices[other]];
                    conflicts = conflicts.intersect(Primary ? otherAttack.primary : otherAttack.secondary);
                }
            }
        }
        return false;
    }

    template<bool Emit>
    void search(const State& candidates, int depth) {
        const auto primary = status(candidates.primary, graph.primary);
        if (depth + primary.count < best) return;
        if (primary.count == 0) {
            record<Emit>(depth);
            return;
        }
        const auto secondary = status(candidates.secondary, graph.secondary);
        if (depth + secondary.count < best) return;

        B primarySingles, secondarySingles;
        if (primary.count <= secondary.count) primarySingles = singletons(primary, graph.primary);
        if (secondary.count <= primary.count) secondarySingles = singletons(secondary, graph.secondary);

        if (primary.count < secondary.count ||
            (primary.count == secondary.count && primarySingles.count() >= secondarySingles.count())) {
            branch<Emit, true>(candidates, depth, graph.primary, primary, primarySingles);
        } else {
            branch<Emit, false>(candidates, depth, graph.secondary, secondary, secondarySingles);
        }
    }

    template<bool Emit, bool Primary>
    void branch(const State& candidates, int depth, const Layout& layout, const Status& info,
                const B& single) {
        const auto& onAxis = Primary ? candidates.primary : candidates.secondary;
        const int spare = depth + info.count - best;
        // A tight segment bound makes every singleton compulsory.
        if (spare == 0 && single.any()) {
            State next = candidates;
            const auto cells = singletonCells(onAxis, layout, single);
            for (int w = 0; w < Words; ++w) {
                for (Word forced = cells.word[w]; forced; forced &= forced - 1) {
                    const auto& side = Primary ? next.primary : next.secondary;
                    const Word bit = forced & (Word{0} - forced);
                    if ((side.word[w] & bit) == 0) return;
                    const int cell = layout.vertices[w * 64 + firstBit(bit)];
                    if constexpr (Emit) chosen[depth] = graph.position[cell];
                    ++depth;
                    next = next.without(attacks[cell]);
                }
            }
            search<Emit>(next, depth);
            return;
        }
        if (spare <= 2 && single.any() &&
            singletonBoundFails<Primary>(singletonCells(onAxis, layout, single), layout, spare)) return;
        const int head = pivot(onAxis, layout, info.active, single);
        const int word = head / 64;
        const Word choices = onAxis.word[word] & layout.segments[head];
        if (info.count == 1) {
            for (Word cells = choices; cells; cells &= cells - 1) {
                if constexpr (Emit) chosen[depth] = graph.position[layout.vertices[word * 64 + firstBit(cells)]];
                record<Emit>(depth + 1);
            }
            return;
        }
        if ((choices & (choices - 1)) == 0 && spare > 0) {
            // Every maximum placement contains this cell or at least one of its neighbors.
            const int cell = layout.vertices[word * 64 + firstBit(choices)];
            const auto& attack = attacks[cell];
            B neighbors = onAxis.intersect(Primary ? attack.primary : attack.secondary);
            neighbors.word[word] ^= choices;
            if (!neighbors.any()) {
                if constexpr (Emit) chosen[depth] = graph.position[cell];
                search<Emit>(candidates.without(attack), depth + 1);
                return;
            }
            const int first = neighbors.first();
            neighbors.clear(first);
            if (!neighbors.any() || neighbors.single()) {
                if constexpr (Emit) chosen[depth] = graph.position[cell];
                search<Emit>(candidates.without(attack), depth + 1);
                if (depth + info.count <= best) return;

                const int firstCell = layout.vertices[first];
                if constexpr (Emit) chosen[depth] = graph.position[firstCell];
                search<Emit>(candidates.without(attacks[firstCell]), depth + 1);
                if (!neighbors.any() || depth + info.count <= best) return;

                const int secondCell = layout.vertices[neighbors.first()];
                if constexpr (Emit) chosen[depth] = graph.position[secondCell];
                auto rest = candidates.without(attacks[secondCell]);
                rest.primary.clear(graph.primary.slotOf[firstCell]);
                rest.secondary.clear(graph.secondary.slotOf[firstCell]);
                search<Emit>(rest, depth + 1);
                return;
            }
        }
        for (Word cells = choices; cells; cells &= cells - 1) {
            const int cell = layout.vertices[word * 64 + firstBit(cells)];
            if constexpr (Emit) chosen[depth] = graph.position[cell];
            search<Emit>(candidates.without(attacks[cell]), depth + 1);
        }
        if (depth + info.count <= best) return;

        State skipped = candidates;
        auto& side = Primary ? skipped.primary : skipped.secondary;
        auto& opposite = Primary ? skipped.secondary : skipped.primary;
        const auto& otherLayout = Primary ? graph.secondary : graph.primary;
        side.word[word] &= ~choices;
        for (Word cells = choices; cells; cells &= cells - 1) {
            const int cell = layout.vertices[word * 64 + firstBit(cells)];
            const int slot = otherLayout.slotOf[cell];
            opposite.word[slot / 64] &= ~(Word{1} << (slot % 64));
        }
        search<Emit>(skipped, depth);
    }

    State connected(State remaining) const {
        State component;
        B next;
        const int first = remaining.primary.first();
        next.set(first);
        remaining.primary.word[first / 64] &= ~(Word{1} << (first % 64));
        while (next.any()) {
            const int slot = next.first();
            next.word[slot / 64] &= ~(Word{1} << (slot % 64));
            const int cell = graph.primary.vertices[slot];
            component.primary.set(slot);
            component.secondary.set(graph.secondary.slotOf[cell]);
            for (int w = 0; w < Words; ++w) {
                const Word adjacent = remaining.primary.word[w] & attacks[cell].primary.word[w];
                next.word[w] |= adjacent;
                remaining.primary.word[w] ^= adjacent;
            }
        }
        return component;
    }

};

template<int Words>
Boards solvePacked(const Graph& graph) {
    return PackedSolver<Words>(graph).run();
}

}  // namespace

Boards solveWalled(int n, const Grid& grid) {
    if (n < 1 || n > maxSize || grid.size() != static_cast<std::size_t>(n)) return {};
    int walls = 0;
    int wallRow = 0, wallCol = 0;
    for (int r = 0; r < n; ++r) {
        const auto& row = grid[r];
        if (row.size() != static_cast<std::size_t>(n)) return {};
        const auto first = row.find('W');
        if (first == std::string::npos) continue;
        if (walls++ == 0) {
            wallRow = r;
            wallCol = static_cast<int>(first);
            if (row.find('W', first + 1) != std::string::npos) ++walls;
        }
    }
    if (walls == 0 && (n == 1 || n >= 4)) return SparseSolver(n).empty();
    if (walls == 1 && n >= 4) {
        if (wallRow == 0 || wallRow + 1 == n) {
            auto solutions = SparseSolver(n).singleWall(wallCol, wallRow);
            for (auto& board : solutions)
                for (auto& queen : board) std::swap(queen.first, queen.second);
            return solutions;
        }
        return SparseSolver(n).singleWall(wallRow, wallCol);
    }
    const Graph graph(n, grid);
    if (graph.count == 0) return {Board{}};
    const int words = std::max(graph.primary.words, graph.secondary.words);
    if (words == 1) return solvePacked<1>(graph);
    if (words == 2) return solvePacked<2>(graph);
    return solvePacked<3>(graph);
}
