#include "core/matrix.h"

#include <bit>
#include <sstream>

#include "core/inspect.h"

unsigned gfMultiply(unsigned a, unsigned b, int bits, unsigned poly)
{
    if (bits == 1)
        return a & b;
    unsigned result = 0;
    for (; b != 0; b >>= 1) {
        if ((b & 1) != 0)
            result ^= a;
        a <<= 1;
        if ((a >> bits & 1) != 0)
            a ^= poly;
    }
    return result;
}

unsigned defaultPoly(int bits)
{
    return bits == 4 ? 0x13 : bits == 8 ? 0x11B : bits == 1 ? 0x3 : 0;
}

std::string readMatrix(const std::string& text, int bits, unsigned poly, GfMatrix& matrix)
{
    if (bits != 1 && bits != 4 && bits != 8)
        return "A matrix works on elements of 1, 4 or 8 bits, not " + std::to_string(bits);
    if (bits > 1 && std::bit_width(poly) != bits + 1)
        return "The polynomial must have degree " + std::to_string(bits) + ", such as " + hexText({static_cast<std::uint8_t>(defaultPoly(bits) >> 8)})
               + hexText({static_cast<std::uint8_t>(defaultPoly(bits))});
    matrix = {0, bits, poly, {}};
    std::istringstream lines(text);
    int row = 0;
    for (std::string line; std::getline(lines, line);) {
        for (char& c : line)
            if (c == ',' || c == ';' || c == '[' || c == ']')
                c = ' ';
        std::istringstream words(line);
        std::vector<unsigned> cells;
        for (std::string word; words >> word;) {
            if (word.starts_with("0x") || word.starts_with("0X"))
                word.erase(0, 2);
            std::size_t used = 0;
            unsigned long value = 0;
            try {
                value = std::stoul(word, &used, 16);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != word.size())
                return "\"" + word.substr(0, 20) + "\" is not a hex number";
            if (value >> bits != 0)
                return "Row " + std::to_string(row + 1) + ": " + word + " does not fit in " + std::to_string(bits) + (bits == 1 ? " bit" : " bits");
            cells.push_back(static_cast<unsigned>(value));
        }
        if (cells.empty())
            continue;
        if (row == 0)
            matrix.size = static_cast<int>(cells.size());
        else if (static_cast<int>(cells.size()) != matrix.size)
            return "Row " + std::to_string(row + 1) + " has " + std::to_string(cells.size()) + " elements, row 1 has " + std::to_string(matrix.size);
        matrix.cells.insert(matrix.cells.end(), cells.begin(), cells.end());
        ++row;
    }
    if (row == 0)
        return "Type the matrix, one row per line";
    if (row != matrix.size)
        return "The matrix must be square: " + std::to_string(row) + " rows of " + std::to_string(matrix.size);
    if (matrix.size > 256)
        return "The matrix has more than 256 rows";
    return {};
}

namespace {

unsigned gfInverse(unsigned a, int bits, unsigned poly)
{
    for (unsigned b = 1; b < (1U << bits); ++b)
        if (gfMultiply(a, b, bits, poly) == 1)
            return b;
    return 0;
}

// Hạng của ma trận con chọn bởi hai tập hàng và cột (bit mask).
int rank(const GfMatrix& m, unsigned rows, unsigned cols)
{
    std::vector<std::vector<unsigned>> a;
    for (int r = 0; r < m.size; ++r) {
        if ((rows >> r & 1) == 0)
            continue;
        std::vector<unsigned> line;
        for (int c = 0; c < m.size; ++c)
            if ((cols >> c & 1) != 0)
                line.push_back(m.at(r, c));
        a.push_back(std::move(line));
    }
    int found = 0;
    const std::size_t width = a.empty() ? 0 : a[0].size();
    for (std::size_t c = 0; c < width && found < static_cast<int>(a.size()); ++c) {
        std::size_t pivot = static_cast<std::size_t>(found);
        while (pivot < a.size() && a[pivot][c] == 0)
            ++pivot;
        if (pivot == a.size())
            continue;
        std::swap(a[pivot], a[static_cast<std::size_t>(found)]);
        const std::vector<unsigned>& top = a[static_cast<std::size_t>(found)];
        const unsigned scale = gfInverse(top[c], m.bits, m.poly);
        for (std::size_t r = 0; r < a.size(); ++r) {
            if (r == static_cast<std::size_t>(found) || a[r][c] == 0)
                continue;
            const unsigned factor = gfMultiply(a[r][c], scale, m.bits, m.poly);
            for (std::size_t k = 0; k < width; ++k)
                a[r][k] ^= gfMultiply(factor, top[k], m.bits, m.poly);
        }
        ++found;
    }
    return found;
}

// Ít nhất bao nhiêu phần tử khác 0 ở x và Mx cộng lại, với x khác 0. Với mỗi tập cột S mà x nằm trong đó,
// tìm tập hàng R lớn nhất để Mx bằng 0 trên R được: khi đó ma trận con R x S có hạng nhỏ hơn |S|.
int branch(const GfMatrix& m)
{
    const unsigned all = (1U << m.size) - 1;
    int best = 2 * m.size;
    for (unsigned cols = 1; cols <= all; ++cols) {
        int most = -1;
        for (unsigned rows = 0; rows <= all; ++rows)
            if (std::popcount(rows) > most && rank(m, rows, cols) < std::popcount(cols))
                most = std::popcount(rows);
        if (most >= 0)
            best = std::min(best, std::popcount(cols) + m.size - most);
    }
    return best;
}

}  // namespace

std::string invertMatrix(const GfMatrix& matrix, GfMatrix& inverse)
{
    const int n = matrix.size;
    std::vector<std::vector<unsigned>> a(static_cast<std::size_t>(n));
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c)
            a[static_cast<std::size_t>(r)].push_back(matrix.at(r, c));
        for (int c = 0; c < n; ++c)
            a[static_cast<std::size_t>(r)].push_back(r == c ? 1 : 0);
    }
    for (int c = 0; c < n; ++c) {
        int pivot = c;
        while (pivot < n && a[static_cast<std::size_t>(pivot)][static_cast<std::size_t>(c)] == 0)
            ++pivot;
        if (pivot == n)
            return "This matrix has no inverse";
        std::swap(a[static_cast<std::size_t>(pivot)], a[static_cast<std::size_t>(c)]);
        std::vector<unsigned>& top = a[static_cast<std::size_t>(c)];
        const unsigned scale = gfInverse(top[static_cast<std::size_t>(c)], matrix.bits, matrix.poly);
        if (scale == 0)
            return "The polynomial is not irreducible, so some elements have no inverse";
        for (unsigned& v : top)
            v = gfMultiply(v, scale, matrix.bits, matrix.poly);
        for (int r = 0; r < n; ++r) {
            std::vector<unsigned>& line = a[static_cast<std::size_t>(r)];
            const unsigned factor = line[static_cast<std::size_t>(c)];
            if (r == c || factor == 0)
                continue;
            for (std::size_t k = 0; k < line.size(); ++k)
                line[k] ^= gfMultiply(factor, top[k], matrix.bits, matrix.poly);
        }
    }
    inverse = {n, matrix.bits, matrix.poly, {}};
    for (int r = 0; r < n; ++r)
        inverse.cells.insert(inverse.cells.end(), a[static_cast<std::size_t>(r)].begin() + n, a[static_cast<std::size_t>(r)].end());
    return {};
}

std::vector<unsigned> multiply(const GfMatrix& matrix, const std::vector<unsigned>& column)
{
    std::vector<unsigned> out(static_cast<std::size_t>(matrix.size));
    for (int r = 0; r < matrix.size; ++r)
        for (int c = 0; c < matrix.size; ++c)
            out[static_cast<std::size_t>(r)] ^= gfMultiply(matrix.at(r, c), column[static_cast<std::size_t>(c)], matrix.bits, matrix.poly);
    return out;
}

MatrixFacts studyMatrix(const GfMatrix& matrix)
{
    MatrixFacts facts;
    GfMatrix inverse;
    facts.invertible = invertMatrix(matrix, inverse).empty();
    if (matrix.size > maxBranchSize)
        return facts;
    GfMatrix turned = matrix;
    for (int r = 0; r < matrix.size; ++r)
        for (int c = 0; c < matrix.size; ++c)
            turned.cells[static_cast<std::size_t>(r * matrix.size + c)] = matrix.at(c, r);
    facts.differentialBranch = branch(matrix);
    facts.linearBranch = branch(turned);
    facts.mds = facts.differentialBranch == matrix.size + 1;
    return facts;
}
