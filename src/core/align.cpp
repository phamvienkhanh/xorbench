#include "core/align.h"

#include <algorithm>

namespace {

constexpr int maxEdits = 2000;             // nhiều hơn thì coi là quá khác nhau; bộ nhớ tăng theo bình phương
constexpr std::size_t maxSteps = 60'000'000;  // dữ liệu lặp nhiều (toàn 0) có thể làm việc tìm rất lâu

// Một chỗ sửa: bỏ `removed` byte của a, thêm `added` byte của b, sau `same` byte giống nhau.
struct Hunk {
    std::size_t same;
    std::size_t removed;
    std::size_t added;
};

// Thuật toán Myers: ít byte thêm và bớt nhất. v[d][(k + d) / 2] là x xa nhất trên đường chéo k = x - y sau d lần sửa.
class EditSearch {
public:
    EditSearch(const std::uint8_t* a, int n, const std::uint8_t* b, int m) : a_(a), b_(b), n_(n), m_(m) {}

    std::optional<std::vector<Hunk>> run()
    {
        for (int d = 0; d <= std::min<long long>(maxEdits, static_cast<long long>(n_) + m_); ++d) {
            v_.emplace_back(static_cast<std::size_t>(d) + 1, unreachable);
            for (int k = -d; k <= d; k += 2) {
                int x = d == 0 ? 0 : start(d, k).first;
                if (x == unreachable)
                    continue;
                const int from = x;
                while (x < n_ && x - k < m_ && a_[x] == b_[x - k])
                    ++x;
                steps_ += static_cast<std::size_t>(x - from);
                v_.back()[static_cast<std::size_t>((k + d) / 2)] = x;
                if (x == n_ && x - k == m_)
                    return trace(d);
                if (steps_ > maxSteps)
                    return std::nullopt;
            }
        }
        return std::nullopt;
    }

private:
    static constexpr int unreachable = -1;

    int reached(int d, int k) const { return k < -d || k > d ? unreachable : v_[static_cast<std::size_t>(d)][static_cast<std::size_t>((k + d) / 2)]; }

    // x ngay sau lần sửa thứ d, và lần sửa đó có phải là bỏ một byte của a không.
    std::pair<int, bool> start(int d, int k) const
    {
        const int removed = reached(d - 1, k - 1);
        const int added = reached(d - 1, k + 1);
        const int right = removed != unreachable && removed < n_ ? removed + 1 : unreachable;
        const int down = added != unreachable && added - k <= m_ ? added : unreachable;
        return right > down ? std::pair(right, true) : std::pair(down, false);
    }

    std::vector<Hunk> trace(int d) const
    {
        std::vector<Hunk> hunks;
        int x = n_;
        int k = n_ - m_;
        for (; d > 0; --d) {
            const auto [from, removed] = start(d, k);
            const auto same = static_cast<std::size_t>(x - from);
            // Ghi ngược: phần giống nhau ở đây nằm sau lần sửa này.
            if (same > 0 || hunks.empty())
                hunks.push_back({same, 0, 0});
            hunks.back().removed += removed ? 1 : 0;
            hunks.back().added += removed ? 0 : 1;
            x = removed ? from - 1 : from;
            k = removed ? k - 1 : k + 1;
        }
        // Đổi `same` từ "phần sau" thành "phần trước".
        std::reverse(hunks.begin(), hunks.end());
        std::size_t before = static_cast<std::size_t>(x);
        for (Hunk& hunk : hunks)
            before = std::exchange(hunk.same, before);
        return hunks;
    }

    const std::uint8_t* a_;
    const std::uint8_t* b_;
    int n_;
    int m_;
    std::size_t steps_ = 0;
    std::vector<std::vector<int>> v_;
};

// Vài byte tình cờ giống nhau giữa hai chỗ sửa lớn thì gộp vào cho dễ đọc.
std::vector<Hunk> joined(const std::vector<Hunk>& hunks)
{
    std::vector<Hunk> result;
    for (Hunk hunk : hunks) {
        while (!result.empty() && hunk.same <= std::max(result.back().removed, result.back().added)
               && hunk.same <= std::max(hunk.removed, hunk.added)) {
            const Hunk last = result.back();
            result.pop_back();
            hunk = {last.same, last.removed + hunk.same + hunk.removed, last.added + hunk.same + hunk.added};
        }
        result.push_back(hunk);
    }
    return result;
}

void addDifferent(Differences& different, std::size_t begin, std::size_t end, std::size_t limit)
{
    different.bytes += end - begin;
    if (!different.ranges.empty() && different.ranges.back().second == begin)
        different.ranges.back().second = end;
    else if (different.ranges.size() < limit)
        different.ranges.emplace_back(begin, end);
}

}  // namespace

std::optional<std::size_t> Alignment::source(std::size_t at, bool second) const
{
    const auto after = std::upper_bound(parts.begin(), parts.end(), at, [](std::size_t value, const Part& part) { return value < part.at; });
    if (after == parts.begin() || at >= length)
        return std::nullopt;
    const Part& part = *(after - 1);
    const std::size_t first = second ? part.b : part.a;
    return first == gap ? std::nullopt : std::optional(first + (at - part.at));
}

std::size_t Alignment::sourceFrom(std::size_t at, bool second) const
{
    if (const auto here = source(at, second))
        return *here;
    std::size_t end = 0;  // không còn byte nào phía sau: vị trí sau byte cuối
    for (const Part& part : parts) {
        const std::size_t first = second ? part.b : part.a;
        if (first == gap)
            continue;
        if (part.at >= at)
            return first;
        end = first + part.length;
    }
    return end;
}

Alignment byPosition(const Bytes& a, const Bytes& b, std::size_t limit)
{
    Alignment result;
    const std::size_t shorter = std::min(a.size(), b.size());
    result.length = std::max(a.size(), b.size());
    if (shorter > 0)
        result.parts.push_back({0, shorter, 0, 0});
    if (result.length > shorter)
        result.parts.push_back({shorter, result.length - shorter, a.size() > shorter ? shorter : Alignment::gap,
                                b.size() > shorter ? shorter : Alignment::gap});
    result.different = differences(a, b, limit);
    return result;
}

std::optional<Alignment> lineUp(const Bytes& a, const Bytes& b, std::size_t limit)
{
    const std::size_t shorter = std::min(a.size(), b.size());
    const auto split = static_cast<std::ptrdiff_t>(shorter);
    const auto head = static_cast<std::size_t>(std::mismatch(a.begin(), a.begin() + split, b.begin()).first - a.begin());
    const auto tail = static_cast<std::size_t>(
        std::mismatch(a.rbegin(), a.rbegin() + static_cast<std::ptrdiff_t>(shorter - head), b.rbegin()).first - a.rbegin());
    const std::size_t n = a.size() - head - tail;
    const std::size_t m = b.size() - head - tail;
    if (n > 0x3FFFFFFF || m > 0x3FFFFFFF)
        return std::nullopt;

    std::vector<Hunk> hunks;
    if (n == 0 || m == 0) {
        hunks.push_back({0, n, m});
    } else {
        std::optional<std::vector<Hunk>> found =
            EditSearch(a.data() + head, static_cast<int>(n), b.data() + head, static_cast<int>(m)).run();
        if (!found)
            return std::nullopt;
        hunks = joined(*found);
    }

    Alignment result;
    std::size_t x = 0;
    std::size_t y = 0;
    const auto add = [&](std::size_t length, bool inA, bool inB) {
        if (length == 0)
            return;
        result.parts.push_back({result.length, length, inA ? x : Alignment::gap, inB ? y : Alignment::gap});
        result.length += length;
        x += inA ? length : 0;
        y += inB ? length : 0;
    };
    std::size_t before = head;
    for (const Hunk& hunk : hunks) {
        add(before + hunk.same, true, true);
        before = 0;
        const std::size_t both = std::min(hunk.removed, hunk.added);
        for (std::size_t i = 0; i < both; ++i)
            if (a[x + i] != b[y + i])
                addDifferent(result.different, result.length + i, result.length + i + 1, limit);
        add(both, true, true);
        const std::size_t extra = std::max(hunk.removed, hunk.added) - both;
        if (extra > 0)
            addDifferent(result.different, result.length, result.length + extra, limit);
        add(extra, hunk.removed > both, hunk.added > both);
    }
    add(a.size() - x, true, true);
    return result;
}
