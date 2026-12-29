#include "core/group_test.h"
#include "editor/editor.h"
#include "editor/panel_fields.h"
#include "project/group.h"
#include "project/group_test.h"

// Panel của các node chạy thử nhóm khác.

// Chọn nhóm cho number `i`.
void Editor::drawGroupCombo(NodeId id, GroupTestNode& node, int i, const char* label)
{
    const std::vector<ProjectNode> nodes = projectNodes();
    const std::optional<std::int64_t> chosen = node.numbers()[i].value;
    const bool alive = chosen && graph_.find(static_cast<NodeId>(*chosen)) != nullptr;
    ImGui::Spacing();
    ImGui::TextUnformatted(label);
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##group", alive ? titleOf(static_cast<NodeId>(*chosen)).c_str() : chosen ? "Deleted group" : "Choose a group")) {
        const std::vector<NodeId> groups = testableGroups(graph_, nodes, id);
        if (groups.empty())
            ImGui::TextDisabled("Select nodes and press Ctrl+G to make a group");
        for (const NodeId group : groups) {
            ImGui::PushID(group);
            if (ImGui::Selectable(titleOf(group).c_str(), chosen == group) && chosen != group) {
                node.setNumber(i, group);
                for (const int port : node.portNumbers(i))  // port của nhóm cũ
                    node.setNumber(port, std::nullopt);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
}

// Chọn một port của nhóm cho number `i`.
void Editor::drawTestedPort(GroupTestNode& node, int i, int groupNumber, bool input, const char* label)
{
    const std::optional<std::int64_t> chosen = node.numbers()[groupNumber].value;
    if (!chosen || graph_.find(static_cast<NodeId>(*chosen)) == nullptr)
        return;
    const std::vector<ProjectNode> nodes = projectNodes();
    const auto group = static_cast<NodeId>(*chosen);
    const Node& end = *graph_.find(endOf(graph_, nodes, group, input ? GroupRole::Inputs : GroupRole::Outputs));
    const int current = testedPort(graph_, nodes, group, input, node.numbers()[i]);
    const auto name = [&](int port) { return input ? end.inputs()[port].shownName() : end.outputs()[port].shownName(); };
    ImGui::TextDisabled("%s", label);
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##port", current >= 0 ? name(current).c_str() : "None")) {
        for (int port = 0; port < maxGroupPorts; ++port) {
            if (input ? !end.inputs()[port].visible : !end.outputs()[port].visible)
                continue;
            ImGui::PushID(port);
            if (ImGui::Selectable(name(port).c_str(), port == current))
                node.setNumber(i, port);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
}

void Editor::drawGroupTest(NodeId id, GroupTestNode& node)
{
    if (dynamic_cast<DiffusionTestNode*>(&node) != nullptr) {
        using T = DiffusionTestNode;
        drawGroupCombo(id, node, T::Group, "Group to test");
        drawTestedPort(node, T::Input, T::Group, true, "flip the bits of");
        drawTestedPort(node, T::Output, T::Group, false, "watch");
        ImGui::Spacing();
        drawNumbers(node, -1);
        ImGui::BeginDisabled(node.result() == nullptr || node.result()->diffusion == nullptr);
        if (ImGui::Button("Open bit map...", ImVec2(-FLT_MIN, 0)))
            openViewer({ViewerKind::Diffusion, id});
        ImGui::EndDisabled();
        return;
    }
    if (dynamic_cast<DifferentialTestNode*>(&node) != nullptr) {
        using T = DifferentialTestNode;
        drawGroupCombo(id, node, T::Group, "Group to test");
        drawTestedPort(node, T::Input, T::Group, true, "put the difference into");
        drawTestedPort(node, T::Output, T::Group, false, "watch");
        ImGui::Spacing();
        ImGui::BeginDisabled(node.toggles()[T::everyInput].on);
        drawNumbers(node, -1);
        ImGui::EndDisabled();
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("Each pair is a random input and the same input XOR \"difference\". Other inputs, such as the key, get a new random "
                           "value for each pair. \"report\" lists the most common output differences after each round.");
        ImGui::PopStyleColor();
        return;
    }
    if (dynamic_cast<LinearTestNode*>(&node) != nullptr) {
        using T = LinearTestNode;
        drawGroupCombo(id, node, T::Group, "Group to test");
        drawTestedPort(node, T::Input, T::Group, true, "mask the bits of");
        drawTestedPort(node, T::Output, T::Group, false, "watch");
        ImGui::Spacing();
        drawNumbers(node, -1);
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("Counts how often the bits picked by \"input mask\" and by \"output mask\" have the same parity. With one key, other "
                           "inputs keep the value now connected, because the sign of the bias depends on the key. With more keys, each one is random and the result is the RMS bias over the keys (ELP).");
        ImGui::PopStyleColor();
        return;
    }
    if (dynamic_cast<LastRoundAttackNode*>(&node) != nullptr) {
        using T = LastRoundAttackNode;
        drawGroupCombo(id, node, T::EncryptGroup, "Encrypt with");
        drawTestedPort(node, T::Plaintext, T::EncryptGroup, true, "plaintext goes into");
        drawTestedPort(node, T::Ciphertext, T::EncryptGroup, false, "ciphertext comes from");
        drawGroupCombo(id, node, T::UndoGroup, "Undo the last round with");
        drawTestedPort(node, T::UndoInput, T::UndoGroup, true, "ciphertext goes into");
        drawTestedPort(node, T::UndoKey, T::UndoGroup, true, "guessed key goes into");
        drawTestedPort(node, T::UndoOutput, T::UndoGroup, false, "state before the last round comes from");
        ImGui::Spacing();
        drawNumbers(node, -1);
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("Encrypts random plaintexts with the key now connected, then tries every value of \"key bits\" to undo the last round. "
                           "Differential: counts pairs whose difference, on the bits of \"check mask\", is \"expected\". Linear: measures the bias of "
                           "the two masks. The right guess should score highest. Key bits not guessed are 0, so the checked bits must not depend on them.");
        ImGui::PopStyleColor();
        return;
    }
    if (dynamic_cast<IntegralTestNode*>(&node) != nullptr) {
        using T = IntegralTestNode;
        drawGroupCombo(id, node, T::Group, "Group to test");
        drawTestedPort(node, T::Input, T::Group, true, "make elements of this input active");
        drawTestedPort(node, T::Output, T::Group, false, "watch");
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("\"active\" lists the elements, counted from 0, that take every value. The rest of the input is one random value and other "
                           "inputs keep the value now connected; further runs use other random values and keys, and a letter must hold in every run. "
                           "\"report\" shows each output element after each round.");
        ImGui::PopStyleColor();
        return;
    }
    if (dynamic_cast<ActiveSboxesNode*>(&node) != nullptr) {
        drawGroupCombo(id, node, ActiveSboxesNode::Group, "Group of one round, repeated N times");
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        if (node.choices()[ActiveSboxesNode::Count].selected == ActiveSboxesNode::WholeElements)
            ImGui::TextWrapped("Reads the round from Previous Round back to its \"next\" input: S-box and Matrix, and any other node that only moves "
                               "elements or adds a value such as a key, found by trying it on a few states. "
                               "It counts whole elements, as in the wide trail strategy: the S-box must be invertible and as wide as an element. "
                               "The count is a lower bound for every trail, it does not run the group.");
        else
            ImGui::TextWrapped("Reads one S-box layer per round; every other node must be linear over bits plus a constant, such as a bit "
                               "permutation, Matrix or XOR with a key, found by trying each bit. Then it searches bit by bit for the fewest active "
                               "S-boxes (branch and bound, after Matsui). Exact for the count, but it can take long for many rounds or 8 bit S-boxes: "
                               "the progress bar shows each round, and you can cancel.");
        ImGui::PopStyleColor();
        return;
    }
    using D = DecryptionTestNode;
    drawGroupCombo(id, node, D::EncryptGroup, "Encrypt with");
    drawTestedPort(node, D::Plaintext, D::EncryptGroup, true, "plaintext goes into");
    drawTestedPort(node, D::Encrypted, D::EncryptGroup, false, "result comes from");
    drawGroupCombo(id, node, D::DecryptGroup, "Decrypt with");
    drawTestedPort(node, D::Ciphertext, D::DecryptGroup, true, "result goes into");
    drawTestedPort(node, D::Decrypted, D::DecryptGroup, false, "plaintext comes from");
    ImGui::Spacing();
    drawNumbers(node, -1);
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    ImGui::TextWrapped("Other inputs, such as the key, get the same random value in both groups. They are matched by name.");
    ImGui::PopStyleColor();
}
