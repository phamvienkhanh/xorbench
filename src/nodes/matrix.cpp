#include "core/inspect.h"
#include "core/state.h"
#include "nodes/cipher_tables.h"

namespace {

const std::vector<std::pair<std::string, std::string>>& tables()
{
    static const std::vector<std::pair<std::string, std::string>> all = {
        {"AES MixColumns", "02 03 01 01\n01 02 03 01\n01 01 02 03\n03 01 01 02"},
        {"AES InvMixColumns", "0E 0B 0D 09\n09 0E 0B 0D\n0D 09 0E 0B\n0B 0D 09 0E"},
    };
    return all;
}

}  // namespace

MatrixNode::MatrixNode()
    : TableNode("Matrix", BodyKind::Preview,
                {{"s", ValueType::State, InputKind::Data}, {"matrix", ValueType::Text, InputKind::Text, toBytes(tables()[0].second)},
                 {"polynomial", ValueType::Text, InputKind::Line}},
                {{"state", ValueType::State}}, {{"Inverse"}})
{
}

std::string MatrixNode::label() const
{
    return toggles()[0].on ? "Inverse Matrix" : "Matrix";
}

const std::vector<std::string>& MatrixNode::presets() const
{
    static const std::vector<std::string> names = [] {
        std::vector<std::string> list;
        for (const auto& [name, text] : tables())
            list.push_back(name);
        return list;
    }();
    return names;
}

void MatrixNode::usePreset(int i)
{
    setLocal(Table, toBytes(tables()[static_cast<std::size_t>(i)].second));
}

std::string MatrixNode::used(int bits, GfMatrix& matrix) const
{
    unsigned poly = defaultPoly(bits);
    const std::string text = toString(inputValue(Polynomial));
    if (text.find_first_not_of(" ") != std::string::npos) {
        std::size_t done = 0;
        try {
            poly = static_cast<unsigned>(std::stoul(text, &done, 16));
        } catch (const std::exception&) {
            done = 0;
        }
        if (done == 0 || text.find_first_not_of(" ", done) != std::string::npos)
            return "\"" + text.substr(0, 20) + "\" is not a hex polynomial, such as 11B";
    }
    std::string error = readMatrix(toString(inputValue(Table)), bits, poly, matrix);
    if (error.empty() && toggles()[0].on)
        error = invertMatrix(GfMatrix(matrix), matrix);
    return error;
}

std::vector<TableNode::Fact> MatrixNode::facts() const
{
    // Chưa có state thì tính như phần tử 8 bit, giống AES.
    const std::optional<StateShape> shape = shapeOf(inputValue(State));
    GfMatrix matrix;
    if (!used(shape ? shape->bits : 8, matrix).empty())
        return {};
    const MatrixFacts facts = studyMatrix(matrix);
    const std::string size = std::to_string(matrix.size);
    const auto number = [&](int value) { return value == 0 ? std::string("too large") : std::to_string(value); };
    return {
        {"Size", size + "x" + size + ", " + std::to_string(matrix.bits) + (matrix.bits == 1 ? " bit" : " bits"), "Elements of the field GF(2^n)"},
        {"Invertible", facts.invertible ? "yes" : "no", "Decryption can undo it"},
        {"Differential branch number", number(facts.differentialBranch),
         "The fewest nonzero elements in an input difference and its output difference together. At most " + std::to_string(matrix.size + 1)
             + "; counted up to " + std::to_string(maxBranchSize) + " rows"},
        {"Linear branch number", number(facts.linearBranch), "The same for masks, which go through the transposed matrix"},
        {"MDS", facts.differentialBranch == 0 ? "too large" : facts.mds ? "yes" : "no",
         "Maximum distance separable: the branch number is the highest possible, as in AES MixColumns"},
    };
}

std::string MatrixNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const std::optional<StateShape> shape = shapeOf(inputValue(State));
    if (!shape) {
        setOutputState(0, OutputState::Waiting);
        setStatus("Connect a State");
        return {};
    }
    GfMatrix matrix;
    if (std::string error = used(shape->bits, matrix); !error.empty())
        return error;
    const int length = shape->matrix ? shape->rows : shape->size();
    if (matrix.size != length)
        return "A " + std::to_string(matrix.size) + "x" + std::to_string(matrix.size) + " matrix needs " + (shape->matrix ? "a state with " : "an array of ")
               + std::to_string(matrix.size) + (shape->matrix ? " rows" : " elements") + ", this one is " + shape->text();
    // Nhân từng cột của ma trận state, hoặc cả mảng một chiều.
    Bytes data = stateData(inputValue(State));
    const int columns = shape->matrix ? shape->cols : 1;
    const auto element = [&](int r, int c) { return !shape->matrix ? r : shape->byColumns ? c * shape->rows + r : r * shape->cols + c; };
    for (int c = 0; c < columns; ++c) {
        std::vector<unsigned> column;
        for (int r = 0; r < length; ++r)
            column.push_back(static_cast<unsigned>(stateElement(*shape, data, element(r, c))));
        const std::vector<unsigned> mixed = multiply(matrix, column);
        for (int r = 0; r < length; ++r)
            setStateElement(*shape, data, element(r, c), mixed[static_cast<std::size_t>(r)]);
    }
    out[0] = makeState(*shape, data);
    return {};
}
