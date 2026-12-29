#include "core/bit_trails.h"

#include <bit>

namespace {

void flip(TrailBits& bits, int i)
{
    bits[static_cast<std::size_t>(i / 64)] ^= std::uint64_t{1} << (i % 64);
}

bool test(const TrailBits& bits, int i)
{
    return (bits[static_cast<std::size_t>(i / 64)] >> (i % 64) & 1) != 0;
}

void add(TrailBits& to, const TrailBits& from)
{
    to[0] ^= from[0];
    to[1] ^= from[1];
}

// Tìm theo từng S-box, như Matsui: biết B(1..r-1) thì hỏi có đường đi r vòng với tối đa `bound` S-box hoạt động không.
class Search {
public:
    Search(const BitRound& round, bool linear, const RepeatProgress& progress) : progress_(progress), boxes_(round.boxes)
    {
        const int size = static_cast<int>(round.box.size());
        width_ = std::countr_zero(static_cast<unsigned>(size));
        const std::vector<int> table = linear ? linearTable(round.box) : differenceTable(round.box);
        next_.resize(static_cast<std::size_t>(size));
        for (int a = 1; a < size; ++a)
            for (int b = 1; b < size; ++b)
                if (table[static_cast<std::size_t>(a * size + b)] != 0)
                    next_[static_cast<std::size_t>(a)].push_back(b);
        // Ảnh qua lớp tuyến tính của giá trị v ở S-box k, tính sẵn.
        image_.assign(static_cast<std::size_t>(boxes_ * size), TrailBits{});
        for (int k = 0; k < boxes_; ++k)
            for (int v = 1; v < size; ++v)
                for (int j = 0; j < width_; ++j)
                    if ((v >> j & 1) != 0)
                        add(image_[static_cast<std::size_t>(k * size + v)], round.columns[static_cast<std::size_t>(k * width_ + j)]);
    }

    // B(r) cho r = 1, 2, ..., biết các B nhỏ hơn.
    int next(int rounds)
    {
        rounds_ = rounds;
        for (bound_ = best_.empty() ? 1 : best_.back() + 1;; ++bound_) {
            found_ = false;
            first(0, TrailBits{}, 0);
            if (found_ || progress_.cancel)
                break;
        }
        best_.push_back(bound_);
        return bound_;
    }

private:
    const RepeatProgress& progress_;
    int boxes_;
    int width_ = 0;
    std::vector<std::vector<int>> next_;
    std::vector<TrailBits> image_;
    std::vector<int> best_;  // best_[i] = B(i + 1)
    int rounds_ = 0;
    int bound_ = 0;
    bool found_ = false;
    std::int64_t steps_ = 0;

    int value(const TrailBits& bits, int k) const
    {
        int v = 0;
        for (int j = 0; j < width_; ++j)
            v |= static_cast<int>(test(bits, k * width_ + j)) << j;
        return v;
    }

    int active(const TrailBits& bits) const
    {
        int count = 0;
        for (int k = 0; k < boxes_; ++k)
            count += value(bits, k) != 0;
        return count;
    }

    // B của n vòng, 0 khi n <= 0.
    int least(int n) const { return n <= 0 ? 0 : best_[static_cast<std::size_t>(n - 1)]; }

    bool stop()
    {
        return found_ || ((++steps_ & 0xfff) == 0 && progress_.cancel);
    }

    // Vòng 1: hiệu vào tùy ý, nên chọn thẳng hiệu ra của từng S-box (S-box khả nghịch thì hiệu ra nào khác 0 cũng có).
    void first(int from, TrailBits out, int cost)
    {
        if (stop())
            return;
        if (cost > 0) {
            if (rounds_ == 1) {
                found_ = true;
                return;
            }
            const int ahead = active(out);
            if (cost + ahead + least(rounds_ - 2) <= bound_)
                at(1, out, cost);
        }
        if (cost + 1 + least(rounds_ - 1) > bound_)
            return;
        const int size = 1 << width_;
        for (int k = from; k < boxes_ && !found_; ++k)
            for (int v = 1; v < size && !found_; ++v) {
                TrailBits more = out;
                add(more, image_[static_cast<std::size_t>(k * size + v)]);
                first(k + 1, more, cost + 1);
            }
    }

    // Vòng r (đếm từ 0) với hiệu vào `in`.
    void at(int r, const TrailBits& in, int cost)
    {
        cost += active(in);
        if (cost + least(rounds_ - r - 1) > bound_)
            return;
        if (r == rounds_ - 1) {
            found_ = true;
            return;
        }
        box(r, in, 0, TrailBits{}, cost);
    }

    // Chọn hiệu ra cho S-box hoạt động thứ k trở đi của vòng r; out là ảnh qua lớp tuyến tính của phần đã chọn.
    void box(int r, const TrailBits& in, int k, const TrailBits& out, int cost)
    {
        if (stop())
            return;
        // S-box hoạt động ở vòng sau chỉ tăng khi chọn thêm, nên đã quá thì cắt.
        const int ahead = active(out);
        if (cost + std::max(ahead, 1) + least(rounds_ - r - 2) > bound_)
            return;
        while (k < boxes_ && value(in, k) == 0)
            ++k;
        if (k == boxes_) {
            at(r + 1, out, cost);
            return;
        }
        const int size = 1 << width_;
        for (const int v : next_[static_cast<std::size_t>(value(in, k))]) {
            TrailBits more = out;
            add(more, image_[static_cast<std::size_t>(k * size + v)]);
            box(r, in, k + 1, more, cost);
            if (found_)
                return;
        }
    }
};

}  // namespace

std::string invertColumns(const std::vector<TrailBits>& columns, std::vector<TrailBits>& inverse)
{
    // Khử Gauss trên các cột: giữ song song cột của M và cột của ma trận đơn vị, cộng cột cho tới khi M thành đơn vị.
    const int n = static_cast<int>(columns.size());
    std::vector<TrailBits> m = columns;
    inverse.assign(static_cast<std::size_t>(n), TrailBits{});
    for (int i = 0; i < n; ++i)
        flip(inverse[static_cast<std::size_t>(i)], i);
    for (int row = 0; row < n; ++row) {
        int pivot = row;
        while (pivot < n && !test(m[static_cast<std::size_t>(pivot)], row))
            ++pivot;
        if (pivot == n)
            return "The linear layer is not invertible";
        std::swap(m[static_cast<std::size_t>(row)], m[static_cast<std::size_t>(pivot)]);
        std::swap(inverse[static_cast<std::size_t>(row)], inverse[static_cast<std::size_t>(pivot)]);
        for (int c = 0; c < n; ++c)
            if (c != row && test(m[static_cast<std::size_t>(c)], row)) {
                add(m[static_cast<std::size_t>(c)], m[static_cast<std::size_t>(row)]);
                add(inverse[static_cast<std::size_t>(c)], inverse[static_cast<std::size_t>(row)]);
            }
    }
    // Phép cộng cột là nhân bên phải: M · E = I nên E = M^-1, và inverse giữ đúng các cột của E.
    return {};
}

std::vector<int> fewestActiveBits(const BitRound& round, std::int64_t rounds, bool linear, const RepeatProgress& progress, std::atomic<std::int64_t>& done)
{
    BitRound used = round;
    if (linear) {
        // Mặt nạ: a·x = b·(M x) với mọi x khi a = M^T b, nên b = (M^-1)^T a. Cột i của (M^-1)^T là hàng i của M^-1.
        std::vector<TrailBits> inverse;
        if (!invertColumns(round.columns, inverse).empty())
            return {};
        const int n = static_cast<int>(round.columns.size());
        for (int i = 0; i < n; ++i) {
            TrailBits row{};
            for (int c = 0; c < n; ++c)
                if (test(inverse[static_cast<std::size_t>(c)], i))
                    flip(row, c);
            used.columns[static_cast<std::size_t>(i)] = row;
        }
    }
    Search search(used, linear, progress);
    std::vector<int> result;
    for (std::int64_t r = 1; r <= rounds && !progress.cancel; ++r) {
        const int count = search.next(static_cast<int>(r));
        if (progress.cancel)
            break;
        result.push_back(count);
        ++done;
    }
    return result;
}
