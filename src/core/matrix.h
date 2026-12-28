#pragma once

#include <string>
#include <vector>

// Ma trận vuông trên GF(2^n), n từ 1 tới 8, dùng cho lớp trộn tuyến tính như MixColumns.
struct GfMatrix {
    int size = 0;
    int bits = 8;
    unsigned poly = 0x11B;        // đa thức rút gọn, bậc bằng bits; bits = 1 thì không dùng
    std::vector<unsigned> cells;  // theo từng hàng

    unsigned at(int r, int c) const { return cells[static_cast<std::size_t>(r * size + c)]; }
};

unsigned gfMultiply(unsigned a, unsigned b, int bits, unsigned poly);
unsigned defaultPoly(int bits);  // x^4 + x + 1 với 4 bit, đa thức của AES với 8 bit

// Đọc từng hàng một dòng, phần tử viết bằng hex. Trả về thông báo lỗi, rỗng = đọc được.
std::string readMatrix(const std::string& text, int bits, unsigned poly, GfMatrix& matrix);
// Trả về thông báo lỗi nếu không có ma trận ngược.
std::string invertMatrix(const GfMatrix& matrix, GfMatrix& inverse);
std::vector<unsigned> multiply(const GfMatrix& matrix, const std::vector<unsigned>& column);

struct MatrixFacts {
    bool invertible = false;
    int differentialBranch = 0;  // ít nhất bao nhiêu phần tử khác 0 ở cả vào lẫn ra, 0 = ma trận quá lớn để tính
    int linearBranch = 0;        // như trên với ma trận chuyển vị, dùng cho mặt nạ
    bool mds = false;            // branch number đạt size + 1
};
inline constexpr int maxBranchSize = 8;  // lớn hơn thì không tính branch number
MatrixFacts studyMatrix(const GfMatrix& matrix);
