#include "nodes/nodes.h"

#include <charconv>

#include <openssl/rand.h>

namespace {

std::size_t chosenSize(const Choice& choice)
{
    std::size_t size = 0;
    const std::string& text = choice.value();  // "16 bytes"
    std::from_chars(text.data(), text.data() + text.size(), size);
    return size;
}

}  // namespace

RandomNode::RandomNode()
    : Node("Random Bytes", BodyKind::Preview, {}, {{"data", ValueType::Bytes}}, {},
           {{"Length",
             {"16 bytes", "8 bytes", "12 bytes", "24 bytes", "32 bytes", "48 bytes", "64 bytes", "128 bytes",
              "256 bytes"}}})
{
}

std::string RandomNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    out[0] = stored();
    if (stored().empty())
        setStatus("Press Generate");
    else if (stored().size() != chosenSize(choices()[0]))
        setStatus("Length changed: press Generate");
    return {};
}

std::string RandomNode::act()
{
    Bytes bytes(chosenSize(choices()[0]));
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1)
        return "OpenSSL could not generate random bytes";
    setStored(std::move(bytes));
    return {};
}
