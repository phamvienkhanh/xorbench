#include "core/find_data.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "core/inspect.h"

std::vector<DataMatch> findData(const Graph& graph, const std::string& wanted)
{
    std::vector<DataMatch> found;
    const Bytes text = toBytes(wanted);
    const std::optional<Bytes> bytes = parseHex(wanted);
    const auto look = [&](NodeId id, bool input, int port, const Bytes& data) {
        if (std::vector<std::size_t> at = findAll(data, text, maxDataMatches); !at.empty())
            found.push_back({id, input, port, true, std::move(at), text.size()});
        if (!bytes)
            return;
        if (std::vector<std::size_t> at = findAll(data, *bytes, maxDataMatches); !at.empty())
            found.push_back({id, input, port, false, std::move(at), bytes->size()});
    };
    for (const auto& [id, node] : graph.nodes()) {
        if (node->groupRole() != GroupRole::None)  // chỉ chuyển dữ liệu của node khác
            continue;
        const int outputs = static_cast<int>(node->outputs().size());
        for (int i = 0; i < static_cast<int>(node->inputs().size()); ++i) {
            if (!node->inputs()[i].visible || graph.linkTo(id, i) != nullptr)
                continue;
            // Node Text, Hex đưa thẳng giá trị này ra output: chỉ kể một lần.
            const Bytes& local = node->inputs()[i].local;
            bool repeated = false;
            for (int o = 0; o < outputs; ++o)
                repeated = repeated || node->outputValue(o) == local;
            if (!repeated)
                look(id, true, i, local);
        }
        for (int o = 0; o < outputs; ++o)
            if (node->outputs()[o].visible)
                look(id, false, o, node->outputValue(o));
    }
    return found;
}
