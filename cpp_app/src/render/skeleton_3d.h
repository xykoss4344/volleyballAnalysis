#pragma once
/*
 * skeleton_3d.h  —  3D skeleton renderer using ImGui's ImDrawList.
 *
 * No extra OpenGL beyond what ImGui already uses.
 * Renders 3D landmarks projected onto a 2D canvas via a simple perspective
 * transform, with orbit/zoom camera controls.
 *
 * Usage:
 *   Camera3D cam;
 *   Skeleton3DView view;
 *   view.begin_canvas(pos, size);           // sets up canvas rect
 *   view.handle_input(cam);                 // mouse drag = orbit, scroll = zoom
 *   view.render_pose(dl, lm, cam, color);   // draws one mesh
 *   view.render_pose(dl, ref_lm, cam, ref_color, 0.5f);  // ghost overlay
 *   view.end_canvas(dl);                    // draws border + floor grid
 */

#include "imgui.h"
#include "../core/data_types.h"
#include <cmath>
#include <vector>
#include <algorithm>

// ── Camera ─────────────────────────────────────────────────────────────────────
struct Camera3D {
    float yaw     =  25.0f;    // degrees, horizontal orbit
    float pitch   =  22.0f;    // degrees, vertical tilt
    float zoom    =  95.0f;    // screen pixels per unit
    float pan_x   =   0.0f;
    float pan_y   =   0.0f;
};

// ── 3D projection ──────────────────────────────────────────────────────────────
// Converts a MediaPipe normalised landmark (0-1 range, y down) to screen coords.
// The viewport center is `origin`. `scale` is pixels-per-unit (cam.zoom).
static ImVec2 project(
    float px, float py, float pz,
    float yaw_deg, float pitch_deg,
    ImVec2 origin, float scale)
{
    // Remap to centred coords: x [-0.5, 0.5], y [0.5, -0.5] (flip Y for 3D up)
    float x = px - 0.5f;
    float y = -(py - 0.5f);   // invert: screen-down → 3D-down
    float z = pz;

    // Rotate around Y axis (yaw)
    float yr = yaw_deg * 3.14159265f / 180.0f;
    float x1 =  x * cosf(yr) + z * sinf(yr);
    float y1 =  y;
    float z1 = -x * sinf(yr) + z * cosf(yr);

    // Rotate around X axis (pitch)
    float pr = pitch_deg * 3.14159265f / 180.0f;
    float x2 = x1;
    float y2 = y1 * cosf(pr) - z1 * sinf(pr);
    float z2 = y1 * sinf(pr) + z1 * cosf(pr);

    // Perspective divide (focal length = 4 units)
    const float focal = 4.0f;
    float w  = focal / (focal + z2);
    float sx = x2 * w * scale;
    float sy = y2 * w * scale;

    return { origin.x + sx, origin.y - sy };
}

// Depth value for sort (larger z = further, draw first)
static float depth_of(float px, float py, float pz,
                       float yaw_deg, float pitch_deg) {
    float x = px - 0.5f, y = -(py - 0.5f), z = pz;
    float yr = yaw_deg   * 3.14159265f / 180.0f;
    float pr = pitch_deg * 3.14159265f / 180.0f;
    float x1 =  x*cosf(yr) + z*sinf(yr);
    float y1 =  y;
    float z1 = -x*sinf(yr) + z*cosf(yr);
    float z2 = y1*sinf(pr) + z1*cosf(pr);
    return z2;
}

// ── Skeleton bone definitions ──────────────────────────────────────────────────
static const int BONES_3D[][2] = {
    // Spine / torso
    {11,12}, {11,23}, {12,24}, {23,24},
    // Arms
    {11,13}, {13,15}, {12,14}, {14,16},
    // Legs
    {23,25}, {25,27}, {27,29},
    {24,26}, {26,28}, {28,30},
    // Head stalk
    {0,11}, {0,12}
};
static constexpr int NUM_BONES_3D = (int)(sizeof(BONES_3D)/sizeof(BONES_3D[0]));

// ── View helper ────────────────────────────────────────────────────────────────
struct Skeleton3DView {
    ImVec2 canvas_pos  = {0,0};
    ImVec2 canvas_size = {400,400};
    ImVec2 center      = {200,200};

    void begin_canvas(ImVec2 pos, ImVec2 size) {
        canvas_pos  = pos;
        canvas_size = size;
        center      = { pos.x + size.x*0.5f, pos.y + size.y*0.42f };
    }

    // Handle mouse drag (orbit) and scroll (zoom) inside the canvas rect.
    // Call after ImGui::InvisibleButton or ImGui::Dummy of the same size.
    void handle_input(Camera3D& cam) {
        ImGuiIO& io = ImGui::GetIO();
        bool hovered = ImGui::IsItemHovered();
        bool active  = ImGui::IsItemActive();

        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
            cam.yaw   += io.MouseDelta.x * 0.55f;
            cam.pitch += io.MouseDelta.y * 0.40f;
            cam.pitch  = std::clamp(cam.pitch, -89.0f, 89.0f);
        }
        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Right, 1.0f)) {
            cam.pan_x += io.MouseDelta.x;
            cam.pan_y += io.MouseDelta.y;
        }
        if (hovered) {
            cam.zoom += io.MouseWheel * 18.0f;
            cam.zoom  = std::clamp(cam.zoom, 60.0f, 600.0f);
        }
    }

    // Draw a volleyball court floor at proper scale relative to the player skeleton.
    // Player skeleton: height ≈ 0.9 units (y 0.05→0.95), shoulder width ≈ 0.4 units
    // Real player: 1.9 m → scale = 0.9/1.9 = 0.47 units/m
    // Court: 9m wide × 18m long → 4.2 units wide × 8.4 units long
    // Your half: 9m long → 4.2 units; net at z≈-1.4 (3m in front of setter)
    void draw_court(ImDrawList* dl, const Camera3D& cam,
                    Position pos = Position::UNSET) {
        ImVec2 orig = { center.x + cam.pan_x, center.y + cam.pan_y };
        auto P = [&](float px, float py, float pz) -> ImVec2 {
            return project(px, py, pz, cam.yaw, cam.pitch, orig, cam.zoom);
        };

        // Court boundaries (normalised coords, floor at y=1.0)
        // x: -1.6 to 2.6  (width 4.2 units, centred at x=0.5)
        // z: -5.8 to +2.8 (full court: your half 0→2.8, opp half 0→-5.8)
        //    net at z=-1.4, your attack line at z=-0.1, your back line at z=+2.8
        //    opp attack line at z=-2.7, opp back line at z=-5.8
        const float XL = -1.60f, XR = 2.60f;  // sidelines
        const float Z_BACK  =  2.80f;  // your back line
        const float Z_NET   = -1.40f;  // net centre line
        const float Z_ATK   = -0.05f;  // your attack line (3 m from net)
        const float Z_OPP_ATK = -2.75f;
        const float Z_OPP   = -5.80f;  // opponent back line
        const float FLR     =  1.00f;  // floor y

        // ── Floor fill ────────────────────────────────────────────────────────
        // Your half (hardwood tan)
        { ImVec2 v[4]={P(XL,FLR,Z_NET),P(XR,FLR,Z_NET),P(XR,FLR,Z_BACK),P(XL,FLR,Z_BACK)};
          dl->AddConvexPolyFilled(v,4,IM_COL32(55,38,22,130)); }
        // Opponent half (darker)
        { ImVec2 v[4]={P(XL,FLR,Z_OPP),P(XR,FLR,Z_OPP),P(XR,FLR,Z_NET),P(XL,FLR,Z_NET)};
          dl->AddConvexPolyFilled(v,4,IM_COL32(30,20,45,110)); }

        // ── Court lines ───────────────────────────────────────────────────────
        ImU32 Lw = IM_COL32(210,210,195,220);  // white lines
        ImU32 Ld = IM_COL32(130,130,115,140);  // dimmer lines (opp side, attack)

        // Sidelines (full court)
        dl->AddLine(P(XL,FLR,Z_OPP), P(XL,FLR,Z_BACK), Lw, 1.5f);
        dl->AddLine(P(XR,FLR,Z_OPP), P(XR,FLR,Z_BACK), Lw, 1.5f);
        // End lines
        dl->AddLine(P(XL,FLR,Z_BACK), P(XR,FLR,Z_BACK), Lw, 1.5f);   // your end
        dl->AddLine(P(XL,FLR,Z_OPP),  P(XR,FLR,Z_OPP),  Ld, 1.2f);  // opp end
        // Attack lines
        dl->AddLine(P(XL,FLR,Z_ATK),     P(XR,FLR,Z_ATK),     Ld, 1.3f);
        dl->AddLine(P(XL,FLR,Z_OPP_ATK), P(XR,FLR,Z_OPP_ATK), Ld, 1.0f);
        // Net centre line on floor
        dl->AddLine(P(XL,FLR,Z_NET), P(XR,FLR,Z_NET), IM_COL32(180,180,240,180), 1.5f);

        // ── Zone labels on floor ──────────────────────────────────────────────
        struct ZL { float x, z; const char* lbl; };
        static constexpr ZL zones[] = {
            {1.90f, 1.60f,"Z1"}, {1.90f, 0.40f,"Z2"}, {0.50f, 0.40f,"Z3"},
            {-0.90f,0.40f,"Z4"}, {-0.90f,1.60f,"Z5"}, {0.50f, 1.60f,"Z6"}
        };
        for (const auto& z : zones)
            dl->AddText(P(z.x,0.97f,z.z), IM_COL32(160,150,120,140), z.lbl);

        // ── Net ───────────────────────────────────────────────────────────────
        // Net height: 2.43 m → 2.43×0.47 = 1.14 units above floor
        // Floor y=1.0, top y = 1.0 - 1.14 = -0.14
        const float NT = -0.14f;  // net top y
        const float NB =  1.00f;  // net bottom y (floor)
        ImU32 netC  = IM_COL32(220,220,255,180);
        ImU32 postC = IM_COL32(210,210,200,230);

        // Mesh lines
        for (float ny : {NT, (NT+NB)*0.5f, NB})
            dl->AddLine(P(XL-0.05f,ny,Z_NET), P(XR+0.05f,ny,Z_NET), netC, 1.2f);
        for (float nx = XL; nx <= XR+0.01f; nx += 0.55f)
            dl->AddLine(P(nx,NT,Z_NET), P(nx,NB,Z_NET), netC, 0.8f);
        // Posts
        dl->AddLine(P(XL-0.05f,NT,Z_NET), P(XL-0.05f,NB,Z_NET), postC, 3.0f);
        dl->AddLine(P(XR+0.05f,NT,Z_NET), P(XR+0.05f,NB,Z_NET), postC, 3.0f);
        // Antennas
        dl->AddLine(P(XL,NT,Z_NET),P(XL,NT-0.15f,Z_NET),IM_COL32(220,60,60,200),2.0f);
        dl->AddLine(P(XR,NT,Z_NET),P(XR,NT-0.15f,Z_NET),IM_COL32(220,60,60,200),2.0f);

        // ── NET label ─────────────────────────────────────────────────────────
        ImVec2 nlp = P(0.50f, NT-0.06f, Z_NET-0.02f);
        dl->AddText(nlp, IM_COL32(180,180,255,200), " NET");

        // ── Setter position marker ─────────────────────────────────────────────
        if (pos == Position::SETTER) {
            // Setter starts near zone 2/3 (x≈1.7, z≈-1.2 = just behind attack line near net)
            ImVec2 sm = P(1.70f, 0.98f, -1.20f);
            dl->AddCircleFilled(sm, 6.0f, IM_COL32(242,100,26,200));
            dl->AddText({sm.x+7, sm.y-7}, IM_COL32(242,150,50,220), "S");
        }
    }

    // Draw set trajectory arc from wrist to target zone (for setter overlay)
    void draw_set_arc(ImDrawList* dl, const Camera3D& cam,
                      const std::vector<Point3D>& lm, PlayType play_type) {
        if (lm.size() <= (size_t)LM::R_WRIST) return;
        ImVec2 orig = { center.x + cam.pan_x, center.y + cam.pan_y };
        auto P = [&](float px, float py, float pz) -> ImVec2 {
            return project(px, py, pz, cam.yaw, cam.pitch, orig, cam.zoom);
        };

        const Point3D& rw = lm[LM::R_WRIST];

        // Target depends on play type
        float tgt_x = -0.90f, tgt_z = -1.38f;  // default: OH zone 4 (left pin)
        if (play_type == PlayType::SET_QUICK)  { tgt_x = 0.50f; tgt_z = -1.40f; }  // middle
        else if (play_type == PlayType::SET_BACK) { tgt_x = 1.90f; tgt_z = -1.38f; }  // opp/right

        // Draw a parabolic arc: 5 segments, peak at midpoint
        const int SEGS = 8;
        ImVec2 prev = P(rw.x, rw.y, rw.z);
        for (int i = 1; i <= SEGS; i++) {
            float t  = (float)i / SEGS;
            float ax = rw.x + t * (tgt_x - rw.x);
            float az = rw.z + t * (tgt_z - rw.z);
            // Parabolic y: peak at t=0.5, starts at wrist, ends above net
            float ay = rw.y - 0.9f * sinf(t * 3.14159f);
            ImVec2 cur = P(ax, ay, az);
            ImU32 arc_col = IM_COL32(100, 200, 255,
                (ImU32)(200 * (1.0f - t * 0.5f)));
            dl->AddLine(prev, cur, arc_col, 1.5f);
            prev = cur;
        }
        // Arrowhead at target
        ImVec2 tip = P(tgt_x, -0.05f, tgt_z);
        dl->AddCircleFilled(tip, 4.0f, IM_COL32(100, 200, 255, 180));
    }

    // Render one skeleton (landmarks) to ImDrawList.
    // alpha: 1.0 = solid (player), 0.45 = ghost (pro / scenario overlay)
    void render_pose(
        ImDrawList* dl,
        const std::vector<Point3D>& lm,
        const Camera3D& cam,
        ImU32 joint_col,
        ImU32 bone_col,
        float alpha = 1.0f,
        float joint_r = 5.0f,
        float bone_w  = 2.5f)
    {
        if (lm.empty()) return;
        int N = std::min((int)lm.size(), NUM_JOINTS);

        // Apply alpha to colours
        auto fade = [&](ImU32 c) -> ImU32 {
            int a = (int)(((c >> 24) & 0xFF) * alpha);
            return (c & 0x00FFFFFF) | ((ImU32)a << 24);
        };
        ImU32 jc = fade(joint_col);
        ImU32 bc = fade(bone_col);

        ImVec2 orig = { center.x + cam.pan_x, center.y + cam.pan_y };

        // Sort bones back-to-front by midpoint depth
        struct BoneEntry { int i, j; float depth; };
        std::vector<BoneEntry> sorted_bones;
        for (auto& b : BONES_3D) {
            int i = b[0], j = b[1];
            if (i >= N || j >= N) continue;
            float d = 0.5f * (
                depth_of(lm[i].x, lm[i].y, lm[i].z, cam.yaw, cam.pitch) +
                depth_of(lm[j].x, lm[j].y, lm[j].z, cam.yaw, cam.pitch));
            sorted_bones.push_back({i, j, d});
        }
        std::sort(sorted_bones.begin(), sorted_bones.end(),
                  [](const BoneEntry& a, const BoneEntry& b){ return a.depth > b.depth; });

        for (auto& be : sorted_bones) {
            ImVec2 p1 = project(lm[be.i].x, lm[be.i].y, lm[be.i].z,
                                cam.yaw, cam.pitch, orig, cam.zoom);
            ImVec2 p2 = project(lm[be.j].x, lm[be.j].y, lm[be.j].z,
                                cam.yaw, cam.pitch, orig, cam.zoom);
            dl->AddLine(p1, p2, bc, bone_w);
        }

        // Draw joints (sorted back-to-front too)
        struct JointEntry { int idx; float depth; };
        std::vector<JointEntry> sorted_joints;
        for (int i = 0; i < N; i++)
            sorted_joints.push_back({i,
                depth_of(lm[i].x, lm[i].y, lm[i].z, cam.yaw, cam.pitch)});
        std::sort(sorted_joints.begin(), sorted_joints.end(),
                  [](const JointEntry& a, const JointEntry& b){ return a.depth > b.depth; });

        for (auto& je : sorted_joints) {
            ImVec2 p = project(lm[je.idx].x, lm[je.idx].y, lm[je.idx].z,
                               cam.yaw, cam.pitch, orig, cam.zoom);
            dl->AddCircleFilled(p, joint_r * alpha, jc);
        }
    }

    // Render a scenario "ghost" pose — applies deltas from ScenarioOption to base pose
    void render_scenario_ghost(
        ImDrawList* dl,
        const std::vector<Point3D>& base_lm,
        const ScenarioOption& opt,
        const Camera3D& cam,
        ImU32 color,
        float alpha = 0.55f)
    {
        if (base_lm.empty()) return;
        // Apply delta adjustments to key joints
        std::vector<Point3D> modified = base_lm;
        // Hips (23, 24) — squat depth
        if (LM::L_HIP < (int)modified.size()) modified[LM::L_HIP].y += opt.hip_delta_y;
        if (LM::R_HIP < (int)modified.size()) modified[LM::R_HIP].y += opt.hip_delta_y;
        // Knees follow hips
        if (LM::L_KNEE < (int)modified.size()) modified[LM::L_KNEE].y += opt.hip_delta_y * 0.5f;
        if (LM::R_KNEE < (int)modified.size()) modified[LM::R_KNEE].y += opt.hip_delta_y * 0.5f;
        // Elbows — raise
        if (LM::L_ELBOW < (int)modified.size()) modified[LM::L_ELBOW].y += opt.elbow_delta_y;
        if (LM::R_ELBOW < (int)modified.size()) modified[LM::R_ELBOW].y += opt.elbow_delta_y;
        // Wrists — push forward (z)
        if (LM::L_WRIST < (int)modified.size()) {
            modified[LM::L_WRIST].y += opt.elbow_delta_y;
            modified[LM::L_WRIST].z -= opt.wrist_forward;
        }
        if (LM::R_WRIST < (int)modified.size()) {
            modified[LM::R_WRIST].y += opt.elbow_delta_y;
            modified[LM::R_WRIST].z -= opt.wrist_forward;
        }
        // Feet width
        if (LM::L_ANKLE < (int)modified.size())
            modified[LM::L_ANKLE].x -= 0.04f * (opt.foot_width_factor - 1.0f);
        if (LM::R_ANKLE < (int)modified.size())
            modified[LM::R_ANKLE].x += 0.04f * (opt.foot_width_factor - 1.0f);

        render_pose(dl, modified, cam, color, color, alpha, 4.0f, 1.8f);
    }

    void end_canvas(ImDrawList* dl) {
        dl->AddRect(canvas_pos,
                    {canvas_pos.x+canvas_size.x, canvas_pos.y+canvas_size.y},
                    IM_COL32(70, 70, 90, 180), 4.0f);
    }
};

// ── Animate a frame sequence (returns the pose at fractional time t in [0,1]) ──
static std::vector<Point3D> interpolate_pose(
    const std::vector<std::vector<Point3D>>& seq,
    float t)
{
    if (seq.empty()) return {};
    int n = (int)seq.size();
    float fi  = t * (n - 1);
    int   lo  = std::clamp((int)fi, 0, n-2);
    float frac = fi - lo;
    const auto& A = seq[lo];
    const auto& B = seq[lo+1];
    std::vector<Point3D> out(A.size());
    for (int i = 0; i < (int)A.size(); i++)
        out[i] = { A[i].x + frac*(B[i].x-A[i].x),
                   A[i].y + frac*(B[i].y-A[i].y),
                   A[i].z + frac*(B[i].z-A[i].z) };
    return out;
}
