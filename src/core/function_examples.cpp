#include "core/function_examples.h"

const std::vector<FunctionExample>& functionExamples()
{
    const FunctionPort data{0, "data", ValueType::Bytes};
    const FunctionPort out{0, "out", ValueType::Bytes};
    static const std::vector<FunctionExample> all = {
        {"Length prefix", "Put the length in front, as many protocols do", {{data}, {out}, R"(def transform(data):
    return {"out": len(data).to_bytes(4, "big") + data}
)"}},
        {"CRC-32", "The checksum of zip, PNG and Ethernet", {{data}, {out}, R"(import zlib

def transform(data):
    return {"out": zlib.crc32(data).to_bytes(4, "big")}
)"}},
        {"Nonce from a counter", "A new nonce for each message, as in TLS 1.3",
         {{{0, "iv", ValueType::Bytes}, {1, "n", ValueType::Number}}, {{0, "nonce", ValueType::Bytes}}, R"(# n is the number of the message: 0, 1, 2, ...
def transform(iv, n):
    count = n.to_bytes(len(iv), "big")
    return {"nonce": bytes(a ^ b for a, b in zip(iv, count))}
)"}},
    };
    return all;
}
