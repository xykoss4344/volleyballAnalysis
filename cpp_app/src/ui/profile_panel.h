#pragma once
/*
 * profile_panel.h  —  User profile setup modal and compact summary widget.
 */

#include "imgui.h"
#include "../core/data_types.h"
#include "../core/pro_player_db.h"

// ── Profile modal ──────────────────────────────────────────────────────────────
// Returns true when user clicks "Save Profile".
// Call ImGui::OpenPopup("##Profile") to trigger it.
static bool draw_profile_modal(UserProfile& prof, Position& pos) {
    bool saved = false;
    ImGui::SetNextWindowSize({560, 580}, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Always, {0.5f, 0.5f});

    if (!ImGui::BeginPopupModal("##Profile", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) return false;

    ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "Athlete Profile Setup");
    ImGui::TextDisabled("Your measurements personalise training plans and "
                        "3D comparison benchmarks.");
    ImGui::Separator(); ImGui::Spacing();

    // ── Identity ───────────────────────────────────────────────────────────
    ImGui::Text("Name");
    ImGui::SameLine(140); ImGui::SetNextItemWidth(200);
    ImGui::InputText("##name", prof.name, sizeof(prof.name));

    ImGui::Text("Age");
    ImGui::SameLine(140); ImGui::SetNextItemWidth(80);
    ImGui::InputInt("##age", &prof.age, 1);
    prof.age = std::clamp(prof.age, 10, 60);

    ImGui::Text("Position");
    ImGui::SameLine(140); ImGui::SetNextItemWidth(240);
    const char* pos_items[] = {
        "Not Set","Outside Hitter","Middle Blocker",
        "Opposite","Setter","Libero","Defensive Specialist"
    };
    int pos_idx = (int)pos;
    if (ImGui::Combo("##profpos", &pos_idx, pos_items, 7))
        pos = (Position)pos_idx;
    if (pos != Position::UNSET) {
        ImGui::SameLine(0, 8);
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "  Analysis will adapt to %s", pos_items[pos_idx]);
    }

    ImGui::Spacing(); ImGui::Separator();
    ImGui::TextColored({0.95f,0.39f,0.10f,0.8f}, "Physical Measurements");
    ImGui::Spacing();

    auto input_float_row = [&](const char* label, float& val,
                                float min_v, float max_v, const char* unit,
                                const char* tooltip = nullptr) -> bool {
        ImGui::Text("%s", label);
        if (tooltip && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(200); ImGui::SetNextItemWidth(90);
        std::string id = std::string("##") + label;
        bool changed = ImGui::InputFloat(id.c_str(), &val, 0.5f, 0.0f, "%.1f");
        val = std::clamp(val, min_v, max_v);
        ImGui::SameLine(); ImGui::TextDisabled("%s", unit);
        return changed;
    };

    input_float_row("Height",          prof.height_cm,         140,260,"cm");
    input_float_row("Weight",          prof.weight_kg,          40,180,"kg");

    if (input_float_row("Arm Span",   prof.arm_span_cm,        130,260,"cm",
        "Fingertip to fingertip, arms fully extended horizontally.")) {
        prof.standing_reach_cm = std::clamp(prof.arm_span_cm * 1.223f, 160.0f, 320.0f);
    }
    ImGui::SameLine(); ImGui::TextDisabled("↔");

    if (input_float_row("Standing Reach", prof.standing_reach_cm, 160,320,"cm",
        "Reach fingertips as high as possible standing flat-footed.")) {
        prof.arm_span_cm = std::clamp(prof.standing_reach_cm / 1.223f, 130.0f, 260.0f);
    }
    ImGui::SameLine(); ImGui::TextDisabled("↔");

    input_float_row("Standing Vertical",  prof.standing_vert_cm,  0,100,"cm",
        "Jump height from flat-footed standstill (no step).");
    input_float_row("Approach Vertical",  prof.approach_vert_cm,  0,130,"cm",
        "Jump height from full volleyball approach run.");
    input_float_row("Years Experience",
        *reinterpret_cast<float*>(&prof.years_experience),      0, 30, "yrs");

    ImGui::Spacing(); ImGui::Separator();
    ImGui::TextColored({0.95f,0.39f,0.10f,0.8f}, "Injury History");
    ImGui::Spacing();

    ImGui::Checkbox("Current / recent injury", &prof.has_injury);
    if (prof.has_injury) {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextMultiline("##inj", prof.injury_notes,
            sizeof(prof.injury_notes), {0, 60});
    }

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

    // ── Benchmark comparison preview ───────────────────────────────────────
    // Use OUTSIDE_HITTER as default benchmark when position not known here
    const PositionProfile& bench = POSITION_PROFILES[1];
    float vert_gap = bench.approach_jump_bench_cm - prof.approach_vert_cm;
    float reach_gap = bench.standing_reach_bench_cm - prof.standing_reach_cm;

    ImGui::TextDisabled("vs. Outside Hitter benchmark (approx):");
    ImGui::SameLine();
    if (vert_gap > 0) {
        ImGui::TextColored({1.0f,0.76f,0.03f,1.0f},
            "Vert: -%.0f cm", vert_gap);
    } else {
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "Vert: at/above bench");
    }
    ImGui::SameLine();
    if (reach_gap > 5) {
        ImGui::TextColored({1.0f,0.76f,0.03f,1.0f}, "  Reach: -%.0f cm", reach_gap);
    } else {
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "  Reach: OK");
    }

    ImGui::Spacing();
    if (ImGui::Button("Save Profile", {140, 28})) {
        prof.profile_set = true;
        saved = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", {80, 28}))
        ImGui::CloseCurrentPopup();

    ImGui::EndPopup();
    return saved;
}

// ── Compact profile card (shown in results pane) ──────────────────────────────
static void draw_profile_card(const UserProfile& prof, Position pos) {
    if (!prof.profile_set) {
        ImGui::TextColored({1.0f,0.76f,0.03f,1.0f},
            "(!) Profile not set — click File > Profile to personalise your plan.");
        return;
    }
    const PositionProfile& bench = POSITION_PROFILES[std::min((int)pos,6)];
    AthleticismGap gap = compute_athleticism_gap(prof, pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.12f,0.12f,0.17f,1.0f});
    ImGui::BeginChild("##profcard", {-1, 0}, true);

    ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", prof.name);
    ImGui::SameLine(0,12);
    ImGui::TextDisabled("| %s | Age %d | %d yrs exp",
        position_name(pos), prof.age, prof.years_experience);

    ImGui::Spacing();

    // Measurements vs benchmark table
    auto stat_row = [&](const char* stat, float val, float bench_val, const char* unit) {
        float diff = val - bench_val;
        ImGui::Text("%-22s", stat);
        ImGui::SameLine(180);
        ImGui::Text("%.1f %s", val, unit);
        ImGui::SameLine(260);
        ImGui::TextDisabled("bench: %.0f", bench_val);
        ImGui::SameLine(340);
        ImGui::PushStyleColor(ImGuiCol_Text,
            diff >= 0 ? ImVec4{0.27f,0.76f,0.30f,1.0f} : ImVec4{1.0f,0.76f,0.03f,1.0f});
        ImGui::Text("%+.1f", diff);
        ImGui::PopStyleColor();
    };

    stat_row("Height",           prof.height_cm,           bench.approach_jump_bench_cm, "cm");
    stat_row("Standing Reach",   prof.standing_reach_cm,   bench.standing_reach_bench_cm,"cm");
    stat_row("Approach Vertical",prof.approach_vert_cm,    bench.approach_jump_bench_cm, "cm");

    float span_ratio = (prof.height_cm > 0) ? prof.arm_span_cm / prof.height_cm : 0;
    ImGui::Text("%-22s", "Arm Span Ratio");
    ImGui::SameLine(180);
    ImGui::PushStyleColor(ImGuiCol_Text,
        span_ratio >= 1.02f ? ImVec4{0.27f,0.76f,0.30f,1.0f} :
        span_ratio >= 0.98f ? ImVec4{0.90f,0.90f,0.90f,1.0f} :
                              ImVec4{1.0f,0.76f,0.03f,1.0f});
    ImGui::Text("%.2f  (%.0f / %.0f cm)", span_ratio, prof.arm_span_cm, prof.height_cm);
    ImGui::PopStyleColor();

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::TextDisabled("Primary focus:"); ImGui::SameLine(120);
    ImGui::TextWrapped("%s", gap.primary_focus.c_str());
    ImGui::TextDisabled("Secondary:"); ImGui::SameLine(120);
    ImGui::TextWrapped("%s", gap.secondary_focus.c_str());

    if (prof.has_injury && prof.injury_notes[0] != '\0') {
        ImGui::Spacing();
        ImGui::TextColored({0.95f,0.26f,0.21f,1.0f}, "Injury note:");
        ImGui::SameLine(); ImGui::TextWrapped("%s", prof.injury_notes);
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}
