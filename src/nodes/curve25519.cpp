#include "nodes/nodes.h"
#include "nodes/pkey.h"

RawKeygenNode::RawKeygenNode(const char* type)
    : Node(std::string(type) + " Keygen", BodyKind::Preview, {},
           {{"private key", ValueType::Bytes}, {"public key", ValueType::Bytes}}),
      type_(type)
{
}

std::string RawKeygenNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (stored().empty()) {
        setStatus("Press Generate");
        return {};
    }
    std::string error;
    const Pkey key = readRawPrivate(stored(), type_, error);
    if (!key)
        return error;
    out[0] = stored();
    out[1] = writeRawPublic(key.get());
    return {};
}

std::string RawKeygenNode::act()
{
    const Pkey key = generateKey(type_);
    if (!key)
        return "Key generation failed";
    setStored(writeRawPrivate(key.get()));
    return {};
}

X25519Node::X25519Node()
    : Node("X25519 Derive", BodyKind::Preview,
           {{"private key", ValueType::Bytes, InputKind::Hex}, {"peer public", ValueType::Bytes, InputKind::Hex}},
           {{"secret", ValueType::Bytes}})
{
}

std::string X25519Node::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(0).empty() && inputValue(1).empty()) {
        setStatus("Enter your private key and the peer's public key");
        return {};
    }
    std::string error;
    const Pkey key = readRawPrivate(inputValue(0), "X25519", error);
    if (!key)
        return error;
    const Pkey peer = readRawPublic(inputValue(1), "X25519", error);
    if (!peer)
        return error;
    return deriveSecret(key.get(), peer.get(), out[0]);
}

Ed25519SignNode::Ed25519SignNode()
    : Node("Ed25519 Sign", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"private key", ValueType::Bytes, InputKind::Hex}},
           {{"signature", ValueType::Bytes}})
{
}

std::string Ed25519SignNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(0).empty() && inputValue(1).empty()) {
        setStatus("Enter data and a private key");
        return {};
    }
    std::string error;
    const Pkey key = readRawPrivate(inputValue(1), "ED25519", error);
    if (!key)
        return error;
    return signData(key.get(), nullptr, false, inputValue(0), out[0]);
}

Ed25519VerifyNode::Ed25519VerifyNode()
    : Node("Ed25519 Verify", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"signature", ValueType::Bytes, InputKind::Hex},
            {"public key", ValueType::Bytes, InputKind::Hex}},
           {{"result", ValueType::Bool}})
{
}

std::string Ed25519VerifyNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(1).empty() && inputValue(2).empty()) {
        setStatus("Enter a signature and a public key");
        return {};
    }
    std::string error;
    const Pkey key = readRawPublic(inputValue(2), "ED25519", error);
    if (!key)
        return error;
    return verifyData(key.get(), nullptr, false, inputValue(0), inputValue(1), out[0]);
}
