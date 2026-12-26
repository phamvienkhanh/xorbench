#include "nodes/nodes.h"
#include "nodes/pkey.h"

namespace {

const std::vector<std::string> hashes = {"SHA-256", "SHA-384", "SHA-512"};

struct Curve {
    const char* label;
    const char* group;  // tên OpenSSL trả về khi đọc khóa
};

constexpr Curve curves[] = {
    {"P-256", "prime256v1"},
    {"P-384", "secp384r1"},
    {"P-521", "secp521r1"},
    {"P-224", "secp224r1"},
    {"secp256k1", "secp256k1"},
    {"brainpoolP256r1", "brainpoolP256r1"},
    {"brainpoolP384r1", "brainpoolP384r1"},
    {"brainpoolP512r1", "brainpoolP512r1"},
};

Choice curveChoice()
{
    Choice choice{"Curve", {}};
    for (const Curve& curve : curves)
        choice.options.emplace_back(curve.label);
    return choice;
}

std::string groupName(EVP_PKEY* key)
{
    char name[64] = "";
    std::size_t size = 0;
    return EVP_PKEY_get_group_name(key, name, sizeof name, &size) == 1 ? name : "";
}

// Tên quen thuộc của đường cong, ví dụ P-256 thay cho prime256v1.
std::string curveName(EVP_PKEY* key)
{
    const std::string group = groupName(key);
    for (const Curve& curve : curves)
        if (group == curve.group)
            return curve.label;
    return group;
}

std::string withCurve(const std::string& name, const std::string& keyInfo)
{
    return keyInfo.empty() ? name : name + " " + keyInfo;
}

}  // namespace

EcKeygenNode::EcKeygenNode()
    : Node("EC Keygen", BodyKind::Preview, {}, {{"private key", ValueType::Text}, {"public key", ValueType::Text}}, {},
           {curveChoice()})
{
}

std::string EcKeygenNode::label() const
{
    return "EC " + choices()[0].value() + " Keygen";
}

std::string EcKeygenNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (stored().empty()) {
        setStatus("Press Generate");
        return {};
    }
    std::string error;
    const Pkey key = readPrivatePem(stored(), "EC", error);
    if (!key)
        return error;
    if (groupName(key.get()) != curves[choices()[0].selected].group)
        setStatus("Curve changed: press Generate");
    out[0] = stored();
    out[1] = writePublicPem(key.get());
    return {};
}

std::string EcKeygenNode::act()
{
    const Curve& curve = curves[choices()[0].selected];
    const Pkey key = generateKey("EC", curve.group);
    if (!key)
        return std::string(curve.label) + " is not supported by this OpenSSL";
    setStored(writePrivatePem(key.get()));
    return {};
}

EcdhNode::EcdhNode()
    : Node("ECDH", BodyKind::Preview,
           {{"private key", ValueType::Text, InputKind::Text}, {"peer public", ValueType::Text, InputKind::Text}},
           {{"secret", ValueType::Bytes}})
{
}

std::string EcdhNode::label() const
{
    return withCurve("ECDH", keyInfo());
}

std::string EcdhNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(0).empty() && inputValue(1).empty()) {
        setStatus("Enter your private key and the peer's public key");
        return {};
    }
    std::string error;
    const Pkey key = readPrivatePem(inputValue(0), "EC", error);
    if (!key)
        return error;
    setKeyInfo(curveName(key.get()));
    const Pkey peer = readPublicPem(inputValue(1), "EC", error);
    if (!peer)
        return error;
    if (groupName(key.get()) != groupName(peer.get()))
        return "The keys use different curves: " + curveName(key.get()) + " and " + curveName(peer.get());
    return deriveSecret(key.get(), peer.get(), out[0]);
}

EcdsaSignNode::EcdsaSignNode()
    : Node("ECDSA Sign", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"private key", ValueType::Text, InputKind::Text}},
           {{"signature", ValueType::Bytes}}, {}, {{"Hash", hashes}})
{
}

std::string EcdsaSignNode::label() const
{
    return withCurve("ECDSA", keyInfo()) + " Sign";
}

std::string EcdsaSignNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(0).empty() && inputValue(1).empty()) {
        setStatus("Enter data and a private key");
        return {};
    }
    std::string error;
    const Pkey key = readPrivatePem(inputValue(1), "EC", error);
    if (!key)
        return error;
    setKeyInfo(curveName(key.get()));
    return signData(key.get(), choices()[0].value().c_str(), false, inputValue(0), out[0]);
}

EcdsaVerifyNode::EcdsaVerifyNode()
    : Node("ECDSA Verify", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"signature", ValueType::Bytes, InputKind::Hex},
            {"public key", ValueType::Text, InputKind::Text}},
           {{"result", ValueType::Bool}}, {}, {{"Hash", hashes}})
{
}

std::string EcdsaVerifyNode::label() const
{
    return withCurve("ECDSA", keyInfo()) + " Verify";
}

std::string EcdsaVerifyNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(1).empty() && inputValue(2).empty()) {
        setStatus("Enter a signature and a public key");
        return {};
    }
    std::string error;
    const Pkey key = readPublicPem(inputValue(2), "EC", error);
    if (!key)
        return error;
    setKeyInfo(curveName(key.get()));
    return verifyData(key.get(), choices()[0].value().c_str(), false, inputValue(0), inputValue(1), out[0]);
}
