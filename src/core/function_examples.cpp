#include "core/function_examples.h"

const std::vector<FunctionExample>& functionExamples()
{
    const FunctionPort s{0, "s", ValueType::State};
    const FunctionPort out{0, "out", ValueType::State};
    static const std::vector<FunctionExample> all = {
        {"S-box", "Replace each element, here with the AES table", {{s}, {out}, R"(# The AES S-box: invert in GF(2^8), then mix the bits.
# For your own S-box, write the values here: BOX = [0xC, 0x5, ...]
def make_box():
    box = []
    for x in range(256):
        y = next((y for y in range(256) if gf_mul(x, y) == 1), 0)
        box.append(y ^ rotl(y, 1, 8) ^ rotl(y, 2, 8) ^ rotl(y, 3, 8) ^ rotl(y, 4, 8) ^ 0x63)
    return box

BOX = make_box()

def transform(s):
    out = s.copy()
    for r in range(s.rows):
        for c in range(s.cols):
            out[r][c] = BOX[s[r][c]]
    return {"out": out}
)"}},
        {"ShiftRows", "Rotate row r left by r, as in AES", {{s}, {out}, R"(def transform(s):
    out = s.copy()
    for r in range(s.rows):
        for c in range(s.cols):
            out[r][c] = s[r][c + r]  # the column wraps around
    return {"out": out}
)"}},
        {"MixColumns", "Multiply each column by a matrix, as in AES", {{s}, {out}, R"(def transform(s):
    out = s.copy()
    for r in range(4):
        for c in range(s.cols):
            out[r][c] = gf_mul(2, s[r][c]) ^ gf_mul(3, s[r+1][c]) ^ s[r+2][c] ^ s[r+3][c]
    return {"out": out}
)"}},
        {"Bit permutation", "Move each bit of a 64 x 1 bit array, as in PRESENT", {{s}, {out}, R"(# s is an array of 64 elements of 1 bit.
# The PRESENT paper counts bits from the right, so its bit i is s[-1 - i].
def transform(s):
    out = s.copy()
    for i in range(64):
        to = 63 if i == 63 else 16 * i % 63
        out[-1 - to] = s[-1 - i]
    return {"out": out}
)"}},
        {"ChaCha20 double round", "Quarter rounds on columns, then diagonals", {{s}, {out}, R"(# s is an array of 16 elements of 32 bit, little endian.
def quarter(s, a, b, c, d):
    s[a] += s[b]
    s[d] = rotl(s[d] ^ s[a], 16, 32)
    s[c] += s[d]
    s[b] = rotl(s[b] ^ s[c], 12, 32)
    s[a] += s[b]
    s[d] = rotl(s[d] ^ s[a], 8, 32)
    s[c] += s[d]
    s[b] = rotl(s[b] ^ s[c], 7, 32)

def transform(s):
    for i in range(4):
        quarter(s, i, 4 + i, 8 + i, 12 + i)
    for i in range(4):
        quarter(s, i, 4 + (i + 1) % 4, 8 + (i + 2) % 4, 12 + (i + 3) % 4)
    return {"out": s}
)"}},
        {"AES-128 key schedule", "Round key n (0 to 10) from the key",
         {{{0, "key", ValueType::Bytes}, {1, "n", ValueType::Number}}, {{0, "k", ValueType::State}}, R"(def make_box():
    box = []
    for x in range(256):
        y = next((y for y in range(256) if gf_mul(x, y) == 1), 0)
        box.append(y ^ rotl(y, 1, 8) ^ rotl(y, 2, 8) ^ rotl(y, 3, 8) ^ rotl(y, 4, 8) ^ 0x63)
    return box

BOX = make_box()

def transform(key, n):
    words = [list(key[i:i+4]) for i in range(0, 16, 4)]
    rcon = 1
    for i in range(4, 4 * n + 4):
        t = words[i-1]
        if i % 4 == 0:
            t = [BOX[b] for b in t[1:] + t[:1]]
            t[0] ^= rcon
            rcon = gf_mul(rcon, 2)
        words.append([a ^ b for a, b in zip(words[i-4], t)])
    data = bytes(b for word in words[4*n:4*n+4] for b in word)
    return {"k": State.load(data, (4, 4), 8, fill="columns")}
)"}},
    };
    return all;
}
