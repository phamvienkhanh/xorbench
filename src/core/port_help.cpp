#include "core/port_help.h"

#include <map>

const char* portHelp(const std::string& name, bool input)
{
    static const std::map<std::string, const char*> inputs = {
        {"N", "Scrypt cost, a power of two. Higher is slower and uses more memory"},
        {"aad", "Extra data that is authenticated but not encrypted. Optional"},
        {"bit", "Which bit of the byte to flip, 0 (lowest) to 7"},
        {"block size", "Length of one block in bytes, 16 for AES"},
        {"byte", "Position of the byte, from 0. Negative counts from the end"},
        {"ciphertext", "The encrypted data"},
        {"condition", "True or false, decides which way the data goes"},
        {"info", "Label that separates keys made from the same secret. Optional"},
        {"iterations", "How many times to hash. Higher is slower to guess"},
        {"iv", "Starting value. Use a new one for every message; decrypt with the same one"},
        {"key", "Secret key. Its length must match the algorithm"},
        {"lanes", "How many parts Argon2 works on side by side"},
        {"layout", "One field per line, such as size: u16be"},
        {"memory KiB", "Memory Argon2 fills. Higher is harder to attack"},
        {"message", "What a Send node put on the network"},
        {"min length", "Shorter runs of characters are left out"},
        {"new bytes", "Bytes to write or insert at the offset"},
        {"next", "What this node gives in the next round"},
        {"nonce", "Number used once, 12 bytes. Never repeat it with the same key"},
        {"p", "Scrypt parallelism"},
        {"passes", "How many times Argon2 goes over the memory"},
        {"pattern", "What to look for"},
        {"peer public", "The other side's public key"},
        {"plaintext", "The data to encrypt"},
        {"private key", "Your own secret half of the key pair"},
        {"public key", "The half of the key pair that can be shared"},
        {"r", "Scrypt block size"},
        {"salt", "Random value that makes equal passwords give different keys"},
        {"secret", "Password or shared secret to make the key from"},
        {"separator", "Put between the pieces"},
        {"signature", "The signature to check"},
        {"start", "Value in the first round"},
        {"tag", "Proof from encryption that the data was not changed"},
        {"offset", "Position of the first byte to change, from 0. Negative counts from the end"},
    };
    static const std::map<std::string, const char*> outputs = {
        {"all guesses", "Every format that fits, best first"},
        {"ciphertext", "The encrypted data"},
        {"entropy", "0 to 8 bits per byte. Near 8 looks random or encrypted"},
        {"first", "Position of the first match, from 0"},
        {"looks random", "True if every test passed"},
        {"mac", "Proof that the data came from someone with the key"},
        {"message", "What travels on the network, where anyone can read it. Connect it to a Receive node"},
        {"plaintext", "The decrypted data"},
        {"positions", "Where each match starts, one per line"},
        {"private key", "Keep this half secret"},
        {"public key", "This half can be shared"},
        {"repeated blocks", "Blocks that appear again later. More than 0 hints at ECB"},
        {"round", "Which round is running, from 0"},
        {"secret", "Both sides get the same value. Pass it through KDF to make a key"},
        {"signature", "Send this with the data so others can check it"},
        {"tag", "Needed to decrypt. Shows if the data was changed"},
        {"tests", "Result of each test"},
        {"value", "The start value, then what next received in the round before"},
    };
    const auto& table = input ? inputs : outputs;
    const auto it = table.find(name);
    return it != table.end() ? it->second : nullptr;
}
