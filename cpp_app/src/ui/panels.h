#pragma once
/*
 * panels.h — All ImGui draw_* functions and theme.
 *
 * Panel inventory:
 *   apply_theme()               — volleyball orange dark theme
 *   draw_video_panel()          — video player with skeleton overlay
 *   draw_controls_panel()       — file picker, load, analyze, position selector
 *   draw_results_tabs()         — tabbed results pane (Performance / Injury /
 *                                  Jump / Training / History)
 *     draw_performance_tab()
 *     draw_injury_tab()
 *     draw_jump_tab()
 *     draw_training_tab()
 *     draw_history_tab()
 */

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <opencv2/opencv.hpp>

// GL_CLAMP_TO_EDGE is OpenGL 1.2+; Windows <GL/gl.h> only ships 1.1 constants.
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#include "../core/data_types.h"
#include "../core/analysis_engine.h"
#include "../core/training_db.h"
#include "../core/session_db.h"
#include "../core/pro_player_db.h"
#include "../core/posture_db.h"
#include "../core/game_sense_db.h"
#include "../core/reference_poses.h"
#include "../render/skeleton_3d.h"
#include "profile_panel.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

// ── OpenGL texture helpers ─────────────────────────────────────────────────────
static GLuint create_video_texture() {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

static void upload_frame(GLuint tex, const cv::Mat& bgr) {
    if (bgr.empty()) return;
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB,
                 rgb.cols, rgb.rows, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, rgb.data);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// ── Theme ──────────────────────────────────────────────────────────────────────
static void apply_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s     = ImGui::GetStyle();
    s.WindowRounding  = 6.0f;
    s.FrameRounding   = 4.0f;
    s.GrabRounding    = 4.0f;
    s.ScrollbarRounding = 4.0f;
    s.TabRounding     = 4.0f;
    s.ItemSpacing     = {8,  6};
    s.WindowPadding   = {12, 12};
    s.FramePadding    = {6,  4};

    const ImVec4 orange     = {0.95f, 0.39f, 0.10f, 1.00f};
    const ImVec4 orange_dim = {0.95f, 0.39f, 0.10f, 0.50f};
    const ImVec4 orange_hov = {1.00f, 0.52f, 0.22f, 1.00f};
    const ImVec4 bg_dark    = {0.09f, 0.09f, 0.12f, 1.00f};
    const ImVec4 bg_frame   = {0.15f, 0.15f, 0.19f, 1.00f};

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = bg_dark;
    c[ImGuiCol_ChildBg]          = {0.00f, 0.00f, 0.00f, 0.00f};
    c[ImGuiCol_FrameBg]          = bg_frame;
    c[ImGuiCol_FrameBgHovered]   = {0.22f, 0.22f, 0.28f, 1.00f};
    c[ImGuiCol_FrameBgActive]    = {0.28f, 0.28f, 0.35f, 1.00f};
    c[ImGuiCol_TitleBgActive]    = {0.15f, 0.15f, 0.19f, 1.00f};
    c[ImGuiCol_Button]           = orange_dim;
    c[ImGuiCol_ButtonHovered]    = orange_hov;
    c[ImGuiCol_ButtonActive]     = orange;
    c[ImGuiCol_Header]           = {0.95f, 0.39f, 0.10f, 0.30f};
    c[ImGuiCol_HeaderHovered]    = {0.95f, 0.39f, 0.10f, 0.60f};
    c[ImGuiCol_HeaderActive]     = orange;
    c[ImGuiCol_SliderGrab]       = orange;
    c[ImGuiCol_SliderGrabActive] = orange_hov;
    c[ImGuiCol_CheckMark]        = orange;
    c[ImGuiCol_SeparatorHovered] = orange;
    c[ImGuiCol_Tab]              = bg_frame;
    c[ImGuiCol_TabHovered]       = orange_hov;
    c[ImGuiCol_TabActive]        = orange;
    c[ImGuiCol_TabUnfocusedActive]= {0.70f, 0.28f, 0.07f, 1.00f};
    c[ImGuiCol_MenuBarBg]        = {0.12f, 0.12f, 0.16f, 1.00f};
    c[ImGuiCol_PopupBg]          = {0.13f, 0.13f, 0.17f, 0.98f};
    c[ImGuiCol_ScrollbarBg]      = {0.08f, 0.08f, 0.10f, 1.00f};
    c[ImGuiCol_ScrollbarGrab]    = {0.30f, 0.30f, 0.38f, 1.00f};
    c[ImGuiCol_ScrollbarGrabHovered] = {0.45f, 0.45f, 0.52f, 1.00f};
}

// ── Color helpers ──────────────────────────────────────────────────────────────
// Performance: high = good
static ImVec4 score_color(float v) {
    if (v >= 0.70f) return {0.27f, 0.76f, 0.30f, 1.0f};
    if (v >= 0.45f) return {1.00f, 0.76f, 0.03f, 1.0f};
    return              {0.95f, 0.26f, 0.21f, 1.0f};
}
// Corrections/risk: high = bad
static ImVec4 risk_color(float v) {
    if (v >= 0.55f) return {0.95f, 0.26f, 0.21f, 1.0f};
    if (v >= 0.35f) return {1.00f, 0.76f, 0.03f, 1.0f};
    return              {0.27f, 0.76f, 0.30f, 1.0f};
}

static ImVec4 risk_level_color(RiskLevel r) {
    switch (r) {
        case RiskLevel::LOW:      return {0.27f, 0.76f, 0.30f, 1.0f};
        case RiskLevel::MODERATE: return {1.00f, 0.76f, 0.03f, 1.0f};
        case RiskLevel::HIGH:     return {0.95f, 0.45f, 0.10f, 1.0f};
        case RiskLevel::CRITICAL: return {0.95f, 0.15f, 0.15f, 1.0f};
        default:                  return {0.70f, 0.70f, 0.70f, 1.0f};
    }
}

// ── Shared drawing helpers ─────────────────────────────────────────────────────
static void draw_bar(const char* label, float value, ImVec4 color,
                     float label_w = 170.0f) {
    ImGui::Text("%s", label);
    ImGui::SameLine(label_w);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.18f, 0.18f, 0.24f, 1.0f));
    ImGui::ProgressBar(value, ImVec2(-52.0f, 0.0f), "");
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    ImGui::Text("%3d%%", (int)(value * 100.0f));
}

static void draw_metric_row(const char* label, const char* value,
                            const char* note = nullptr,
                            ImVec4 val_color = {0.9f, 0.9f, 0.9f, 1.0f}) {
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(160.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, val_color);
    ImGui::Text("%s", value);
    ImGui::PopStyleColor();
    if (note) {
        ImGui::SameLine(0, 12);
        ImGui::TextDisabled("%s", note);
    }
}

static void section_header(const char* title) {
    ImGui::Spacing();
    ImGui::TextColored({0.95f, 0.39f, 0.10f, 1.0f}, "%s", title);
    ImGui::Separator();
    ImGui::Spacing();
}

// ── Win32 file picker ──────────────────────────────────────────────────────────
static std::string open_file_dialog() {
    char path[MAX_PATH] = {};
    OPENFILENAMEA ofn   = {};
    ofn.lStructSize     = sizeof(ofn);
    ofn.lpstrFilter     = "Video Files\0*.mp4;*.avi;*.mov;*.mkv\0All Files\0*.*\0";
    ofn.lpstrFile       = path;
    ofn.nMaxFile        = MAX_PATH;
    ofn.Flags           = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle      = "Open Volleyball Video";
    return GetOpenFileNameA(&ofn) ? std::string(path) : "";
}

// ══════════════════════════════════════════════════════════════════════════════
// PANEL: Video Player
// ══════════════════════════════════════════════════════════════════════════════
struct TrackedPerson {
    float nx, ny, nw, nh;   // normalized [0,1] bounding box on image
    int   id;               // 1-indexed
    ImU32 color;
    char  label[8];
};

struct VideoState {
    cv::VideoCapture cap;
    cv::Mat          current_frame;
    GLuint           texture        = 0;
    int              total_frames   = 0;
    int              frame_idx      = 0;
    double           fps            = 30.0;
    double           last_frame_t   = 0.0;
    bool             is_playing     = false;
    bool             loaded         = false;
    std::vector<TrackedPerson> persons;
    int              person_sel     = 0;   // 0 = auto, 1..N = specific person

    // ── LK tracking state ──────────────────────────────────────────────────
    cv::Mat  track_prev_gray;                          // previous grey frame
    std::vector<std::vector<cv::Point2f>> track_pts;   // feature points per person
    int      redetect_counter = 0;                     // frames until next HOG re-scan
    bool     tracking_valid   = false;                 // false after a seek

    // ── Draw-box state (Shift+drag to manually define player region) ────────
    bool   is_drawing     = false;
    ImVec2 draw_box_start = {0.f, 0.f};
    ImVec2 draw_box_cur   = {0.f, 0.f};

    // ── Ball tracking ─────────────────────────────────────────────────────
    cv::Point2f ball_px        = {-1.f, -1.f}; // pixel coords in current frame (-1=none)
    int         ball_radius_px = 0;
    std::deque<cv::Point2f> ball_trail_px;      // pixel trail for last ~20 frames
    int         ball_last_frame = -1;           // frame_idx when detection last ran
};

// Detect a volleyball in a BGR frame.
// Returns {cx, cy, radius} in pixel coords, or {-1,-1,0} if not found.
// Uses white-blob + yellow-panel colour masks followed by a circularity filter.
static cv::Point3f detect_volleyball(const cv::Mat& frame) {
    if (frame.empty()) return {-1.f, -1.f, 0.f};

    cv::Mat hsv;
    cv::cvtColor(frame, hsv, cv::COLOR_BGR2HSV);

    // White mask (low saturation, high brightness)
    cv::Mat white_mask;
    cv::inRange(hsv, cv::Scalar(0, 0, 185), cv::Scalar(180, 65, 255), white_mask);

    // Yellow/warm mask for coloured-panel volleyballs
    cv::Mat yellow_mask;
    cv::inRange(hsv, cv::Scalar(15, 70, 170), cv::Scalar(42, 255, 255), yellow_mask);

    cv::Mat ball_mask;
    cv::bitwise_or(white_mask, yellow_mask, ball_mask);

    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, {5, 5});
    cv::morphologyEx(ball_mask, ball_mask, cv::MORPH_CLOSE, kernel);
    cv::morphologyEx(ball_mask, ball_mask, cv::MORPH_OPEN,  kernel);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(ball_mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    float best_score = 0.f;
    cv::Point2f best_center = {-1.f, -1.f};
    float best_radius = 0.f;

    for (const auto& c : contours) {
        float area = (float)cv::contourArea(c);
        if (area < 80.f || area > 14000.f) continue;

        cv::Point2f center;
        float radius;
        cv::minEnclosingCircle(c, center, radius);
        if (radius < 8.f || radius > 90.f) continue;

        // Circularity: 1.0 = perfect circle
        float circ = area / (3.14159f * radius * radius);
        if (circ < 0.55f) continue;

        float score = circ * std::min(1.f, area / 2000.f);
        if (score > best_score) {
            best_score  = score;
            best_center = center;
            best_radius = radius;
        }
    }

    if (best_score > 0.1f)
        return {best_center.x, best_center.y, best_radius};
    return {-1.f, -1.f, 0.f};
}

static void draw_video_panel(VideoState& vs, const FullAnalysisResult& ar,
                             const std::vector<std::vector<Point3D>>& pose_seq = {}) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float  ctrl_h = 72.0f;
    float  vid_h  = avail.y - ctrl_h;

    if (vs.loaded && !vs.current_frame.empty()) {
        cv::Mat display = vs.current_frame.clone();

        // ── Ball tracking: run detection once per new video frame ─────────────
        if (vs.frame_idx != vs.ball_last_frame) {
            vs.ball_last_frame = vs.frame_idx;
            cv::Point3f bd = detect_volleyball(display);
            if (bd.z > 0.f) {
                vs.ball_px        = {bd.x, bd.y};
                vs.ball_radius_px = std::max(8, (int)bd.z);
                vs.ball_trail_px.push_back(vs.ball_px);
                if (vs.ball_trail_px.size() > 22)
                    vs.ball_trail_px.pop_front();
            } else {
                vs.ball_px        = {-1.f, -1.f};
                vs.ball_radius_px = 0;
            }
        }

        // ── Skeleton overlay drawn onto the video frame before upload ─────────
        int fi = vs.frame_idx;
        if (fi < (int)pose_seq.size() && (int)pose_seq[fi].size() >= 33) {
            const auto& lms = pose_seq[fi];

            // Validity check: stub fallback data clusters all lower-body joints at y≤0.3.
            // Real MediaPipe poses always have at least one lower-body landmark below 0.3.
            float max_lower_y = 0.f;
            for (int ji : {LM::L_HIP, LM::R_HIP, LM::L_KNEE, LM::R_KNEE, LM::L_ANKLE, LM::R_ANKLE})
                max_lower_y = std::max(max_lower_y, lms[ji].y);

            if (max_lower_y < 0.3f) {
                // Stub data — skip misleading skeleton, show notice instead
                cv::putText(display, "Pose tracking unavailable (MediaPipe not found)",
                            {10, 28}, cv::FONT_HERSHEY_SIMPLEX, 0.55,
                            cv::Scalar(40, 160, 255), 1, cv::LINE_AA);
            } else {

            int fw = display.cols, fh2 = display.rows;
            auto to_px = [&](int idx) -> cv::Point {
                return { (int)(lms[idx].x * fw), (int)(lms[idx].y * fh2) };
            };
            // Bones (green)
            for (const auto& b : BONES_3D) {
                int i = b[0], j = b[1];
                if (i < 33 && j < 33 && lms[i].x > 0.001f && lms[j].x > 0.001f)
                    cv::line(display, to_px(i), to_px(j),
                             cv::Scalar(60, 220, 80), 2, cv::LINE_AA);
            }
            // Joint dots
            for (int li = 0; li < 33; li++) {
                if (lms[li].x > 0.001f)
                    cv::circle(display, to_px(li), 3, cv::Scalar(255, 255, 255), -1, cv::LINE_AA);
            }
            // Spine alignment line (shoulder midpoint → hip midpoint)
            if (lms[LM::L_SHOULDER].x > 0.001f && lms[LM::R_SHOULDER].x > 0.001f &&
                lms[LM::L_HIP].x > 0.001f && lms[LM::R_HIP].x > 0.001f) {
                cv::Point sh_mid = {
                    (to_px(LM::L_SHOULDER).x + to_px(LM::R_SHOULDER).x) / 2,
                    (to_px(LM::L_SHOULDER).y + to_px(LM::R_SHOULDER).y) / 2
                };
                cv::Point hp_mid = {
                    (to_px(LM::L_HIP).x + to_px(LM::R_HIP).x) / 2,
                    (to_px(LM::L_HIP).y + to_px(LM::R_HIP).y) / 2
                };
                float sdx = (float)(sh_mid.x - hp_mid.x);
                float sdy = (float)(sh_mid.y - hp_mid.y);
                float spine_angle = std::abs(std::atan2(sdx, -sdy) * 180.0f / 3.14159f);
                cv::Scalar spine_col = spine_angle < 5.0f  ? cv::Scalar(60, 220, 80)
                                     : spine_angle < 15.0f ? cv::Scalar(0, 200, 255)
                                                            : cv::Scalar(0, 60, 220);
                cv::line(display, sh_mid, hp_mid, spine_col, 2, cv::LINE_AA);
            }
            // Joint angle labels at elbows and knees
            struct Trio { int a, b, c; };
            static constexpr Trio trios[] = {
                {LM::L_SHOULDER, LM::L_ELBOW, LM::L_WRIST},
                {LM::R_SHOULDER, LM::R_ELBOW, LM::R_WRIST},
                {LM::L_HIP,      LM::L_KNEE,  LM::L_ANKLE},
                {LM::R_HIP,      LM::R_KNEE,  LM::R_ANKLE},
            };
            for (const auto& t : trios) {
                if (lms[t.a].x <= 0.001f || lms[t.b].x <= 0.001f ||
                    lms[t.c].x <= 0.001f) continue;
                float ax = lms[t.a].x - lms[t.b].x, ay = lms[t.a].y - lms[t.b].y;
                float cx = lms[t.c].x - lms[t.b].x, cy = lms[t.c].y - lms[t.b].y;
                float magA = std::sqrt(ax*ax + ay*ay);
                float magC = std::sqrt(cx*cx + cy*cy);
                if (magA < 1e-5f || magC < 1e-5f) continue;
                float dot = ax*cx + ay*cy;
                int angle_deg = (int)std::round(std::acos(
                    std::max(-1.0f, std::min(1.0f, dot/(magA*magC)))) * 180.0f / 3.14159f);
                char buf[8]; snprintf(buf, sizeof(buf), "%d\xb0", angle_deg);
                cv::putText(display, buf, to_px(t.b),
                            cv::FONT_HERSHEY_SIMPLEX, 0.4, cv::Scalar(255,255,255),
                            1, cv::LINE_AA);
            }
            // Fault highlight: red circle on worst correction joint
            if (ar.valid) {
                static constexpr int FAULT_JOINT[NUM_CORRECTIONS] = {
                    LM::L_KNEE, LM::L_HIP, LM::R_ELBOW, LM::R_WRIST,
                    LM::R_ANKLE, LM::L_ANKLE, LM::L_KNEE
                };
                float worst_score = 0.0f; int worst_ci = -1;
                for (int ci = 0; ci < NUM_CORRECTIONS; ci++) {
                    if (ar.performance.corrections[ci] > worst_score) {
                        worst_score = ar.performance.corrections[ci];
                        worst_ci = ci;
                    }
                }
                if (worst_ci >= 0 && worst_score > 0.65f) {
                    int j = FAULT_JOINT[worst_ci];
                    if (j < 33 && lms[j].x > 0.001f)
                        cv::circle(display, to_px(j), 14,
                                   cv::Scalar(0, 60, 220), 2, cv::LINE_AA);
                }
            }
            } // end else (real pose data)
        }

        // ── Ball overlay drawn onto frame before upload ───────────────────────
        if (vs.ball_px.x >= 0.f) {
            // Fading trail
            for (int ti = 1; ti < (int)vs.ball_trail_px.size(); ti++) {
                float alpha = (float)ti / (float)vs.ball_trail_px.size();
                cv::Scalar tc(0, (int)(160 * alpha), (int)(255 * alpha));
                cv::line(display,
                    {(int)vs.ball_trail_px[ti-1].x, (int)vs.ball_trail_px[ti-1].y},
                    {(int)vs.ball_trail_px[ti].x,   (int)vs.ball_trail_px[ti].y},
                    tc, 2, cv::LINE_AA);
            }
            // Ball circle + label
            cv::circle(display, {(int)vs.ball_px.x, (int)vs.ball_px.y},
                       vs.ball_radius_px + 4, cv::Scalar(0, 210, 255), 2, cv::LINE_AA);
            cv::putText(display, "BALL",
                        {(int)vs.ball_px.x + vs.ball_radius_px + 5, (int)vs.ball_px.y - 6},
                        cv::FONT_HERSHEY_SIMPLEX, 0.4, cv::Scalar(0, 210, 255), 1, cv::LINE_AA);
        }

        upload_frame(vs.texture, display);

        float aspect = (float)display.cols / (float)display.rows;
        float dw     = std::min(avail.x, vid_h * aspect);
        float dh     = dw / aspect;
        float img_x  = ImGui::GetCursorPosX() + (avail.x - dw) * 0.5f;
        ImGui::SetCursorPosX(img_x);
        ImVec2 img_screen = ImGui::GetCursorScreenPos();
        ImGui::Image((ImTextureID)(intptr_t)vs.texture, {dw, dh});

        // ── Person overlays — click to select who to analyze ─────────────────
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 mp = ImGui::GetMousePos();
        bool mouse_clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);

        // ── Draw-box interaction (Shift+drag to manually define player region) ──
        ImGuiIO& vio = ImGui::GetIO();
        bool over_img = (mp.x >= img_screen.x && mp.x <= img_screen.x + dw &&
                         mp.y >= img_screen.y && mp.y <= img_screen.y + dh);

        // Crosshair cursor hint when Shift is held over the image
        if (over_img && vio.KeyShift)
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

        // Start draw on Shift+click
        if (over_img && vio.KeyShift && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            vs.is_drawing     = true;
            vs.draw_box_start = mp;
            vs.draw_box_cur   = mp;
        }

        if (vs.is_drawing) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                vs.draw_box_cur = mp;
                // Rubber-band rectangle
                ImVec2 tl = { std::min(vs.draw_box_start.x, vs.draw_box_cur.x),
                              std::min(vs.draw_box_start.y, vs.draw_box_cur.y) };
                ImVec2 br = { std::max(vs.draw_box_start.x, vs.draw_box_cur.x),
                              std::max(vs.draw_box_start.y, vs.draw_box_cur.y) };
                dl->AddRectFilled(tl, br, IM_COL32(100,220,255,22));
                dl->AddRect(tl, br, IM_COL32(100,220,255,240), 0.0f, 0, 2.5f);
                // Corner accent marks
                float ck = 10.0f;
                dl->AddLine(tl,                   {tl.x+ck,tl.y},  IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine(tl,                   {tl.x,tl.y+ck},  IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine({br.x-ck,tl.y},       {br.x,tl.y},     IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine({br.x,tl.y},           {br.x,tl.y+ck}, IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine({tl.x,br.y-ck},        {tl.x,br.y},    IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine({tl.x,br.y},           {tl.x+ck,br.y}, IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine({br.x-ck,br.y},        br,             IM_COL32(100,220,255,255), 2.5f);
                dl->AddLine(br,                   {br.x,br.y-ck},  IM_COL32(100,220,255,255), 2.5f);
                // "YOU" label
                dl->AddText({tl.x+5, tl.y+4}, IM_COL32(100,220,255,255), "YOU");
            } else {
                // Mouse released — commit the box
                vs.is_drawing = false;
                float x1n = std::clamp((std::min(vs.draw_box_start.x, vs.draw_box_cur.x) - img_screen.x) / dw, 0.0f, 1.0f);
                float y1n = std::clamp((std::min(vs.draw_box_start.y, vs.draw_box_cur.y) - img_screen.y) / dh, 0.0f, 1.0f);
                float x2n = std::clamp((std::max(vs.draw_box_start.x, vs.draw_box_cur.x) - img_screen.x) / dw, 0.0f, 1.0f);
                float y2n = std::clamp((std::max(vs.draw_box_start.y, vs.draw_box_cur.y) - img_screen.y) / dh, 0.0f, 1.0f);

                if (x2n - x1n > 0.03f && y2n - y1n > 0.03f) {
                    // Remove any previously drawn box (id=99) and add new one
                    vs.persons.erase(
                        std::remove_if(vs.persons.begin(), vs.persons.end(),
                                       [](const TrackedPerson& t){ return t.id == 99; }),
                        vs.persons.end());
                    TrackedPerson tp;
                    tp.nx = x1n; tp.ny = y1n;
                    tp.nw = x2n - x1n; tp.nh = y2n - y1n;
                    tp.id    = 99;
                    tp.color = IM_COL32(100, 220, 255, 255);
                    snprintf(tp.label, sizeof(tp.label), "YOU");
                    vs.persons.push_back(tp);
                    vs.person_sel = 99;
                    // Re-seed LK tracking from the new box
                    if (!vs.current_frame.empty()) {
                        cv::cvtColor(vs.current_frame, vs.track_prev_gray, cv::COLOR_BGR2GRAY);
                        std::vector<std::array<float,4>> bboxes;
                        for (auto& tp2 : vs.persons)
                            bboxes.push_back({tp2.nx, tp2.ny, tp2.nw, tp2.nh});
                        vs.track_pts      = init_track_points(vs.track_prev_gray, bboxes);
                        vs.tracking_valid = true;
                        vs.redetect_counter = 0;
                    }
                }
            }
        }

        for (const auto& p : vs.persons) {
            float bx  = img_screen.x + p.nx * dw;
            float by  = img_screen.y + p.ny * dh;
            float bpw = p.nw * dw;
            float bph = p.nh * dh;

            bool hovered  = (mp.x >= bx && mp.x <= bx+bpw &&
                             mp.y >= by && mp.y <= by+bph);
            bool selected = (vs.person_sel == p.id);

            // Only process click-to-select when NOT holding Shift (Shift = draw mode)
            if (mouse_clicked && hovered && !vio.KeyShift)
                vs.person_sel = selected ? 0 : p.id;

            // Alpha: full when selected/hovered, dimmed otherwise
            float alpha_f = selected ? 1.0f : (hovered ? 0.85f : 0.45f);
            ImU32 col = (p.color & 0x00FFFFFF) | ((ImU32)(255 * alpha_f) << 24);

            // Filled semi-transparent overlay so the highlight is clearly visible
            ImU32 fill_col = (p.color & 0x00FFFFFF) | ((ImU32)(selected ? 40 : 20) << 24);
            dl->AddRectFilled({bx, by}, {bx+bpw, by+bph}, fill_col, 4.0f);

            // Bbox outline
            dl->AddRect({bx, by}, {bx+bpw, by+bph}, col, 4.0f, 0,
                        selected ? 3.0f : 1.8f);

            // Corner accent marks (top-left, top-right, bottom-left, bottom-right)
            float cs = std::min(bpw, bph) * 0.12f;   // corner size
            float clw = selected ? 3.0f : 2.0f;
            dl->AddLine({bx,    by+cs}, {bx,    by   }, col, clw);
            dl->AddLine({bx,    by   }, {bx+cs, by   }, col, clw);
            dl->AddLine({bx+bpw-cs,by},{bx+bpw,by   }, col, clw);
            dl->AddLine({bx+bpw,by   },{bx+bpw,by+cs}, col, clw);
            dl->AddLine({bx,    by+bph-cs},{bx,   by+bph}, col, clw);
            dl->AddLine({bx,    by+bph},{bx+cs,  by+bph}, col, clw);
            dl->AddLine({bx+bpw-cs,by+bph},{bx+bpw,by+bph}, col, clw);
            dl->AddLine({bx+bpw,by+bph-cs},{bx+bpw,by+bph}, col, clw);

            // ID badge (top-left)
            ImVec2 lsz = ImGui::CalcTextSize(p.label);
            dl->AddRectFilled({bx+3, by+3}, {bx+lsz.x+9, by+lsz.y+5},
                              IM_COL32(0,0,0,200), 2.0f);
            dl->AddText({bx+6, by+5}, p.color, p.label);

            // "FOCUSED" tag bottom-centre on selected player
            if (selected) {
                const char* tag = "FOCUSED";
                ImVec2 tsz = ImGui::CalcTextSize(tag);
                float tx = bx + (bpw - tsz.x) * 0.5f;
                float ty = by + bph - tsz.y - 6.0f;
                dl->AddRectFilled({tx-4, ty-2}, {tx+tsz.x+4, ty+tsz.y+2},
                                  IM_COL32(0,0,0,210), 2.0f);
                dl->AddText({tx, ty}, p.color, tag);
            }
        }

        // Bottom hint
        {
            const char* hint = vs.persons.empty()
                ? "Shift+drag to draw your player box"
                : (vs.person_sel == 0
                    ? "Click player to select  |  Shift+drag to draw custom box"
                    : "Shift+drag to redraw player box");
            ImVec2 hs = ImGui::CalcTextSize(hint);
            float hx = img_screen.x + (dw - hs.x) * 0.5f;
            float hy = img_screen.y + dh - hs.y - 10.0f;
            dl->AddRectFilled({hx-5,hy-3},{hx+hs.x+5,hy+hs.y+3},
                              IM_COL32(0,0,0,170), 3.0f);
            dl->AddText({hx,hy}, IM_COL32(255,220,80,210), hint);
        }

        // Detection status overlay (top-centre)
        {
            char det_txt[96];
            int manual_count = 0;
            for (const auto& tp : vs.persons) if (tp.id == 99) manual_count++;
            int hog_count = (int)vs.persons.size() - manual_count;
            if (vs.persons.empty())
                snprintf(det_txt, sizeof(det_txt), "No players — Shift+drag to draw your player");
            else if (manual_count > 0 && hog_count == 0)
                snprintf(det_txt, sizeof(det_txt), "1 player (drawn)  |  tracking active");
            else
                snprintf(det_txt, sizeof(det_txt),
                         "%d player%s (HOG)  |  click to select  |  Shift+drag to draw",
                         hog_count, hog_count == 1 ? "" : "s");
            ImVec2 dts = ImGui::CalcTextSize(det_txt);
            float  dx  = img_screen.x + (dw - dts.x) * 0.5f;
            float  dy  = img_screen.y + 6.0f;
            dl->AddRectFilled({dx-5, dy-2}, {dx+dts.x+5, dy+dts.y+2},
                              IM_COL32(0,0,0,170), 3.0f);
            ImU32 info_col = vs.persons.empty()
                ? IM_COL32(255,120,60,230) : IM_COL32(80,220,120,230);
            dl->AddText({dx, dy}, info_col, det_txt);
        }

    } else {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p       = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(p, {p.x+avail.x, p.y+vid_h}, IM_COL32(16,16,22,255), 5.0f);
        dl->AddRect(p, {p.x+avail.x, p.y+vid_h}, IM_COL32(55,55,70,255), 5.0f);
        const char* hint  = "Browse for a video clip to begin";
        const char* hint2 = "Pose detection: connect YOLOv8-Pose or MediaPipe for real tracking";
        ImVec2 ts  = ImGui::CalcTextSize(hint);
        ImVec2 ts2 = ImGui::CalcTextSize(hint2);
        dl->AddText({p.x+(avail.x-ts.x)*0.5f,  p.y+(vid_h-ts.y)*0.5f - 10.0f},
                    IM_COL32(160,160,180,255), hint);
        dl->AddText({p.x+(avail.x-ts2.x)*0.5f, p.y+(vid_h-ts2.y)*0.5f + 10.0f},
                    IM_COL32(80,80,100,200), hint2);
        ImGui::Dummy({avail.x, vid_h});
    }

    // Scrubber
    ImGui::Spacing();
    if (vs.loaded && vs.total_frames > 0) {
        int fi = vs.frame_idx;
        ImGui::PushItemWidth(-1.0f);
        if (ImGui::SliderInt("##scrub", &fi, 0, vs.total_frames-1)) {
            vs.frame_idx      = fi;
            vs.is_playing     = false;
            vs.tracking_valid = false;   // reset LK after seek
            vs.track_pts.clear();
            vs.ball_trail_px.clear();    // reset ball trail after seek
            vs.cap.set(cv::CAP_PROP_POS_FRAMES, fi);
            vs.cap.read(vs.current_frame);
        }
        ImGui::PopItemWidth();
    }

    // Transport buttons
    ImGui::Spacing();
    const float BW = 36.0f;
    auto seek = [&](int f) {
        vs.frame_idx  = std::clamp(f, 0, vs.total_frames-1);
        vs.is_playing = false;
        vs.ball_trail_px.clear();
        vs.cap.set(cv::CAP_PROP_POS_FRAMES, vs.frame_idx);
        vs.cap.read(vs.current_frame);
    };
    if (ImGui::Button("|<", {BW,0}) && vs.loaded) seek(0);
    ImGui::SameLine(0,3);
    if (ImGui::Button("< ", {BW,0}) && vs.loaded) seek(vs.frame_idx-1);
    ImGui::SameLine(0,3);
    if (ImGui::Button(vs.is_playing ? "||" : " >", {BW,0}) && vs.loaded)
        vs.is_playing = !vs.is_playing;
    ImGui::SameLine(0,3);
    if (ImGui::Button(" >", {BW,0}) && vs.loaded) {
        vs.is_playing = false;
        vs.cap.read(vs.current_frame);
        vs.frame_idx = std::min(vs.frame_idx+1, vs.total_frames-1);
    }
    ImGui::SameLine(0,3);
    if (ImGui::Button(">|", {BW,0}) && vs.loaded) seek(vs.total_frames-1);

    if (vs.loaded) {
        int cs = (int)(vs.frame_idx / vs.fps);
        int ts = (int)(vs.total_frames / vs.fps);
        ImGui::SameLine(0,14);
        ImGui::TextDisabled("%02d:%02d / %02d:%02d  |  %d / %d frames",
            cs/60, cs%60, ts/60, ts%60, vs.frame_idx, vs.total_frames-1);
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// PANEL: Controls strip
// ══════════════════════════════════════════════════════════════════════════════
struct ControlsState {
    char     path_buf[512]  = "";
    Position position       = Position::SETTER;
    bool     is_analyzing   = false;
    std::string status_msg  = "Open a video to begin.";
    int      player_sel     = 0;   // 0 = auto (largest person), 1..N = specific
    int      detected_players = 0; // filled after video loads
};

// ── Settings modal — Claude API key ───────────────────────────────────────────
// Returns true when the key was saved (caller should reload api_key).
static bool draw_settings_modal(char* key_buf, int key_buf_size) {
    bool saved = false;
    ImGui::SetNextWindowSize({480, 160}, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Always, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("##Settings", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "Settings");
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled("Claude API Key (optional — enables AI coaching)");
        ImGui::SetNextItemWidth(340.0f);
        ImGui::InputText("##apikey", key_buf, key_buf_size,
                         ImGuiInputTextFlags_Password);
        ImGui::SameLine(0, 6);
        if (ImGui::Button("Save##apisave", {60, 0})) {
            save_api_key(std::string(key_buf));
            saved = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Leave blank to use offline template coaching.");
        ImGui::Spacing();
        if (ImGui::Button("Close", {80, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    return saved;
}

// Returns true when "Analyze" is clicked (caller triggers analysis)
static bool draw_controls_panel(ControlsState& cs, VideoState& vs) {
    bool trigger_analysis = false;
    const float BH = 26.0f;  // button height

    // ── Row 1: file + analyze ──────────────────────────────────────────────
    if (ImGui::Button("Browse...", {80, BH})) {
        std::string p = open_file_dialog();
        if (!p.empty()) {
            strncpy_s(cs.path_buf, sizeof(cs.path_buf), p.c_str(), _TRUNCATE);
            // Auto-load
            vs.cap.release();
            vs.cap.open(cs.path_buf);
            if (vs.cap.isOpened()) {
                vs.loaded       = true;
                vs.total_frames = (int)vs.cap.get(cv::CAP_PROP_FRAME_COUNT);
                vs.fps          = vs.cap.get(cv::CAP_PROP_FPS);
                if (vs.fps < 1.0) vs.fps = 30.0;
                vs.frame_idx    = 0;
                vs.is_playing   = false;
                vs.cap.read(vs.current_frame);

                // ── Real person detection via HOG ─────────────────────────
                cs.player_sel = 0;
                vs.person_sel = 0;
                vs.persons.clear();

                static const ImU32 PERSON_COLORS[] = {
                    IM_COL32(242,100,26,255),   // orange  P1
                    IM_COL32(60,140,240,255),   // blue    P2
                    IM_COL32(80,200,100,255),   // green   P3
                    IM_COL32(220,60,220,255),   // purple  P4
                    IM_COL32(60,210,210,255),   // cyan    P5
                    IM_COL32(220,220,60,255),   // yellow  P6
                };

                // Scan multiple frames so players visible in different moments are found
                auto detections = detect_persons_multi_frame(
                    vs.cap, vs.total_frames, 6);

                if (!detections.empty()) {
                    for (int pi = 0; pi < (int)detections.size() && pi < 6; pi++) {
                        TrackedPerson tp;
                        tp.nx    = detections[pi][0];
                        tp.ny    = detections[pi][1];
                        tp.nw    = detections[pi][2];
                        tp.nh    = detections[pi][3];
                        tp.id    = pi + 1;
                        tp.color = PERSON_COLORS[pi % 6];
                        snprintf(tp.label, sizeof(tp.label), "P%d", pi+1);
                        vs.persons.push_back(tp);
                    }
                    cs.detected_players = (int)vs.persons.size();
                    cs.status_msg = "Video loaded — click a player to focus, then Analyze.";
                } else {
                    // HOG found nothing — show whole frame as single selectable region
                    TrackedPerson tp;
                    tp.nx = 0.02f; tp.ny = 0.02f;
                    tp.nw = 0.96f; tp.nh = 0.96f;
                    tp.id = 1; tp.color = PERSON_COLORS[0];
                    snprintf(tp.label, sizeof(tp.label), "P1");
                    vs.persons.push_back(tp);
                    cs.detected_players = 1;
                    cs.status_msg = "No players auto-detected — scroll to a frame with players, then re-load.";
                }

                // Reset cap to frame 0 for normal playback
                vs.cap.set(cv::CAP_PROP_POS_FRAMES, 0);
                vs.cap.read(vs.current_frame);

                // ── Initialise LK tracking ─────────────────────────────────
                if (!vs.current_frame.empty()) {
                    cv::cvtColor(vs.current_frame, vs.track_prev_gray, cv::COLOR_BGR2GRAY);
                    std::vector<std::array<float,4>> bboxes;
                    for (auto& tp2 : vs.persons)
                        bboxes.push_back({tp2.nx, tp2.ny, tp2.nw, tp2.nh});
                    vs.track_pts = init_track_points(vs.track_prev_gray, bboxes);
                }
                vs.redetect_counter = 0;
                vs.tracking_valid   = true;
                vs.ball_trail_px.clear();
                vs.ball_last_frame  = -1;
            } else {
                cs.status_msg   = "ERROR: Could not open video.";
                vs.loaded       = false;
            }
        }
    }

    ImGui::SameLine(0, 6);
    float path_w = ImGui::GetContentRegionAvail().x - 230.0f;
    ImGui::SetNextItemWidth(std::max(80.0f, path_w));
    ImGui::InputText("##path", cs.path_buf, sizeof(cs.path_buf),
                     ImGuiInputTextFlags_ReadOnly);

    ImGui::SameLine(0, 8);
    {
        bool can = vs.loaded && !cs.is_analyzing;
        ImGui::PushStyleColor(ImGuiCol_Button,
            can ? ImVec4{0.12f,0.45f,0.12f,1.0f} : ImVec4{0.15f,0.15f,0.20f,1.0f});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            can ? ImVec4{0.18f,0.60f,0.18f,1.0f} : ImVec4{0.15f,0.15f,0.20f,1.0f});
        if (!can) ImGui::BeginDisabled();
        if (ImGui::Button(cs.is_analyzing ? "Analyzing..." : "Analyze Form",
                          {130, BH}))
            trigger_analysis = true;
        if (!can) ImGui::EndDisabled();
        ImGui::PopStyleColor(2);
    }

    ImGui::SameLine(0, 14);
    ImVec4 sc = cs.is_analyzing     ? ImVec4{1.0f,0.76f,0.03f,1.0f}
        : (cs.status_msg.find("ERROR") != std::string::npos
                                     ? ImVec4{0.95f,0.26f,0.21f,1.0f}
        : vs.loaded                  ? ImVec4{0.60f,0.90f,0.60f,1.0f}
                                     : ImVec4{0.55f,0.55f,0.62f,1.0f});
    ImGui::TextColored(sc, "%s", cs.status_msg.c_str());

    // Animated progress bar while analyzing (spans remaining row width)
    if (cs.is_analyzing) {
        ImGui::SameLine(0, 10);
        float pb_w = ImGui::GetContentRegionAvail().x - 4.0f;
        if (pb_w > 20.0f) {
            ImGui::SetNextItemWidth(pb_w);
            ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), {pb_w, 12.0f}, "");
        }
    }

    // ── Row 2: position + player selection ────────────────────────────────
    ImGui::Spacing();

    ImGui::TextDisabled("Position:");
    ImGui::SameLine(0, 5);
    ImGui::SetNextItemWidth(148.0f);
    const char* pos_items[] = {
        "Not Set","Outside Hitter","Middle Blocker",
        "Opposite","Setter","Libero","Defensive Specialist"
    };
    int pos_idx = (int)cs.position;
    if (ImGui::Combo("##pos", &pos_idx, pos_items, 7))
        cs.position = (Position)pos_idx;

    if (cs.detected_players > 0) {
        ImGui::SameLine(0, 16);
        ImGui::TextDisabled("Tracking:");
        ImGui::SameLine(0, 5);
        if (cs.player_sel == 0) {
            ImGui::TextColored({0.55f,0.55f,0.62f,1.0f}, "Auto (click player in video)");
        } else {
            char buf[32]; snprintf(buf, sizeof(buf), "P%d selected", cs.player_sel);
            ImGui::TextColored({0.30f,0.80f,0.30f,1.0f}, "%s", buf);
            ImGui::SameLine(0,8);
            if (ImGui::SmallButton("x")) cs.player_sel = 0;
        }
    }

    return trigger_analysis;
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Performance Scores
// ══════════════════════════════════════════════════════════════════════════════
static void draw_performance_tab(const FullAnalysisResult& ar, Position pos) {
    if (!ar.valid) { ImGui::TextDisabled("Run analysis to see results."); return; }
    const PerformanceResult& p = ar.performance;

    // Position benchmark context
    const PositionProfile& prof = POSITION_PROFILES[std::min((int)pos,6)];
    section_header("Performance Scores");
    draw_bar("Power Score",       p.power_score,  score_color(p.power_score));
    draw_bar("Height Efficiency", p.height_score, score_color(p.height_score));
    draw_bar("Overall Form",      p.form_score,   score_color(p.form_score));

    float avg = (p.power_score + p.height_score + p.form_score) / 3.0f;
    const char* grade = avg>=0.85f?"A+": avg>=0.75f?"A": avg>=0.65f?"B":
                        avg>=0.55f?"C": avg>=0.45f?"D": "F";
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::Text("Overall Grade:");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, score_color(avg));
    ImGui::Text("  %s  (%.0f%%)", grade, avg*100.0f);
    ImGui::PopStyleColor();

    // Position context
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, {0.65f,0.65f,0.70f,1.0f});
    ImGui::TextWrapped("Position benchmark (%s): approach jump %.0f cm, standing vertical %.0f cm",
        prof.name, prof.approach_jump_bench_cm, prof.standing_reach_bench_cm);
    ImGui::PopStyleColor();

    section_header("Form Corrections");
    for (int i = 0; i < NUM_CORRECTIONS; i++) {
        float v = p.corrections[i];
        ImGui::PushStyleColor(ImGuiCol_Text, risk_color(v));
        ImGui::Text(v >= 0.55f ? "(!)" : "( )");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        draw_bar(correction_name(pos, i), v, risk_color(v), 140.0f);
    }

    section_header("Recommendations");
    bool any = false;
    for (int i = 0; i < NUM_CORRECTIONS; i++) {
        if (p.corrections[i] >= 0.55f) {
            ImGui::Bullet();
            ImGui::TextWrapped("Work on: %s  (severity %.0f%%)",
                correction_name(pos, i), p.corrections[i]*100.0f);
            any = true;
        }
    }
    if (!any)
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "No major form issues detected!");
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Injury Risk
// ══════════════════════════════════════════════════════════════════════════════
static void draw_injury_tab(const FullAnalysisResult& ar) {
    if (!ar.valid) { ImGui::TextDisabled("Run analysis to see results."); return; }
    const InjuryRiskResult& ir = ar.injury;

    // ── Overall risk gauge ────────────────────────────────────────────────
    section_header("Overall Injury Risk");
    ImGui::PushStyleColor(ImGuiCol_Text, risk_color(ir.overall_risk));
    ImGui::Text("  Overall Risk Score: %.0f%%", ir.overall_risk * 100.0f);
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 12);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, risk_color(ir.overall_risk));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, {0.18f,0.18f,0.24f,1.0f});
    ImGui::ProgressBar(ir.overall_risk, {-1,0}, "");
    ImGui::PopStyleColor(2);
    if (ir.jumps_analyzed > 0)
        ImGui::TextDisabled("Based on %d jumps analysed.", ir.jumps_analyzed);
    else
        ImGui::TextDisabled("No jump events detected — risk estimated from form scores.");

    // ── Condition-specific risks ──────────────────────────────────────────
    section_header("Condition-Specific Risk");

    auto condition_row = [&](const char* name, float score, RiskLevel lvl,
                             const char* description, const char* ref) {
        ImGui::PushStyleColor(ImGuiCol_Text, risk_level_color(lvl));
        ImGui::Text("[%s]", risk_label(lvl));
        ImGui::PopStyleColor();
        ImGui::SameLine(80.0f);
        draw_bar(name, score, risk_color(score), 180.0f);
        ImGui::Indent(14.0f);
        ImGui::TextDisabled("%s", description);
        if (ref) {
            ImGui::PushStyleColor(ImGuiCol_Text, {0.50f,0.50f,0.58f,1.0f});
            ImGui::TextWrapped("Ref: %s", ref);
            ImGui::PopStyleColor();
        }
        ImGui::Unindent(14.0f);
        ImGui::Spacing();
    };

    condition_row("Patellar Tendinopathy (Jumper's Knee)",
        ir.jumpers_knee_risk, ir.jumpers_knee_level,
        "Accumulated patellar tendon load from jump volume × stiffness.",
        "Cook & Purdam (2009) tendon continuum model; Rio et al. (2015) isometric protocol.");

    condition_row("ACL / Knee Ligament Risk",
        ir.acl_risk, ir.acl_level,
        "Elevated by knee valgus at landing and stiff landings (limited flex).",
        "Hewett et al. (2005) Am J Sports Med — >10° valgus = significant ACL risk predictor.");

    condition_row("Shoulder Impingement",
        ir.shoulder_impingement_risk, ir.shoulder_level,
        "Driven by spike arm swing arc quality and arm speed.",
        "Kibler et al. (2013) — ER:IR ratio target >0.75 for overhead athletes.");

    condition_row("Ankle Sprain",
        ir.ankle_sprain_risk, ir.ankle_level,
        "Landing stiffness + valgus collapse increases inversion sprain risk.",
        "McKeon & Hertel (2008) — ankle proprioception training reduces sprain by 35%.");

    // ── Biomechanical metrics ─────────────────────────────────────────────
    section_header("Biomechanical Metrics");

    char buf[64];
    snprintf(buf, sizeof(buf), "%.1f°", ir.avg_knee_valgus_deg);
    draw_metric_row("Avg Knee Valgus:", buf,
        ir.avg_knee_valgus_deg > 10.0f ? "⚠ above 10° threshold" : "✓ within safe range",
        ir.avg_knee_valgus_deg > 10.0f ? ImVec4{1.0f,0.76f,0.03f,1.0f} : ImVec4{0.27f,0.76f,0.30f,1.0f});

    snprintf(buf, sizeof(buf), "%.1f°", ir.max_knee_valgus_deg);
    draw_metric_row("Peak Knee Valgus:", buf,
        ir.max_knee_valgus_deg > 15.0f ? "⚠ high — review landing video" : nullptr,
        ir.max_knee_valgus_deg > 15.0f ? ImVec4{0.95f,0.26f,0.21f,1.0f} : ImVec4{0.8f,0.8f,0.8f,1.0f});

    snprintf(buf, sizeof(buf), "%.0f%%", ir.avg_landing_stiffness * 100.0f);
    draw_metric_row("Landing Stiffness:", buf,
        ir.avg_landing_stiffness > 0.5f ? "⚠ increase knee flex at landing (target ≥60°)" : "✓ good",
        risk_color(ir.avg_landing_stiffness));

    snprintf(buf, sizeof(buf), "%.0f%%", ir.lr_jump_asymmetry * 100.0f);
    draw_metric_row("L/R Asymmetry:", buf,
        ir.lr_jump_asymmetry > 0.15f ? "⚠ >15% threshold (Boerci 2019)" : "✓ symmetric",
        ir.lr_jump_asymmetry > 0.15f ? ImVec4{1.0f,0.76f,0.03f,1.0f} : ImVec4{0.27f,0.76f,0.30f,1.0f});

    // ── Jumper's knee protocol callout ────────────────────────────────────
    if (ir.jumpers_knee_level >= RiskLevel::HIGH) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.18f,0.10f,0.06f,1.0f});
        ImGui::BeginChild("JKBox", {-1, 0}, true);
        ImGui::TextColored({0.95f,0.45f,0.10f,1.0f}, "Jumper's Knee Management Protocol");
        ImGui::Separator(); ImGui::Spacing();
        ImGui::TextColored({0.95f,0.26f,0.21f,1.0f}, "PHASE 1 — Pain Inhibition (Start Here)");
        ImGui::BulletText("Isometric wall sit at 45 deg  —  5 x 45 s  (immediate pain relief)");
        ImGui::BulletText("Spanish squat banded  —  4 x 45 s per leg");
        ImGui::BulletText("NO reactive plyometrics until pain <3/10 consistently");
        ImGui::Spacing();
        ImGui::TextColored({1.0f,0.76f,0.03f,1.0f}, "PHASE 2 — Load Capacity  (when pain <3/10)");
        ImGui::BulletText("Slow leg press 4 s eccentric  —  3 x 15 @ 70%% 1RM");
        ImGui::BulletText("Step-down eccentric  —  3 x 15/leg");
        ImGui::Spacing();
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "PHASE 3 — Energy Storage  (when pain-free)");
        ImGui::BulletText("Depth jump (20 cm box)  —  3 x 6");
        ImGui::BulletText("Countermovement jump  —  3 x 5, stop at pain >3/10");
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, {0.55f,0.55f,0.62f,1.0f});
        ImGui::TextWrapped("Science: Rio et al. (2015) Br J Sports Med; Alfredson et al. (1998); "
                           "Cook & Purdam (2009) tendon continuum model.");
        ImGui::PopStyleColor();
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Jump Analysis
// ══════════════════════════════════════════════════════════════════════════════
static void draw_jump_tab(const FullAnalysisResult& ar) {
    if (!ar.valid) { ImGui::TextDisabled("Run analysis to see results."); return; }
    const JumpMetrics& jm = ar.jump;

    if (jm.total_jumps == 0) {
        ImGui::TextDisabled("No jump events detected in this clip.");
        ImGui::TextDisabled("Ensure the video contains approach + spike or block jumps.");
        return;
    }

    section_header("Jump Summary");

    char buf[64];
    snprintf(buf, sizeof(buf), "%d jumps", jm.total_jumps);
    draw_metric_row("Jumps Detected:", buf);

    snprintf(buf, sizeof(buf), "%.1f cm", jm.avg_height_cm);
    draw_metric_row("Average Jump Height:", buf, nullptr,
        jm.avg_height_cm >= 60.0f ? ImVec4{0.27f,0.76f,0.30f,1.0f} :
        jm.avg_height_cm >= 45.0f ? ImVec4{1.0f,0.76f,0.03f,1.0f} :
                                    ImVec4{0.95f,0.26f,0.21f,1.0f});

    snprintf(buf, sizeof(buf), "%.1f cm", jm.max_height_cm);
    draw_metric_row("Peak Jump Height:", buf);

    snprintf(buf, sizeof(buf), "%.2f m/s", jm.avg_rsi);
    ImVec4 rsi_col = jm.avg_rsi >= 1.5f ? ImVec4{0.27f,0.76f,0.30f,1.0f} :
                     jm.avg_rsi >= 0.8f  ? ImVec4{1.0f,0.76f,0.03f,1.0f} :
                                           ImVec4{0.95f,0.26f,0.21f,1.0f};
    draw_metric_row("Reactive Strength Index:", buf,
        "(Young 1995: >1.5 = excellent, >0.8 = good)", rsi_col);

    // Fatigue indicator
    snprintf(buf, sizeof(buf), "%.2f", jm.jump_fatigue_index);
    ImVec4 fatigue_col = jm.jump_fatigue_index >= 0.92f ? ImVec4{0.27f,0.76f,0.30f,1.0f} :
                         jm.jump_fatigue_index >= 0.82f ? ImVec4{1.0f,0.76f,0.03f,1.0f} :
                                                          ImVec4{0.95f,0.26f,0.21f,1.0f};
    draw_metric_row("Jump Fatigue Index:", buf,
        jm.jump_fatigue_index < 0.90f ? "⚠ last jumps lower than first — fatigue detected"
                                      : "✓ maintained height through session",
        fatigue_col);

    snprintf(buf, sizeof(buf), "%.1f°", jm.avg_knee_flex_land);
    draw_metric_row("Avg Knee Flex at Landing:", buf,
        jm.avg_knee_flex_land < 45.0f ? "⚠ flex more — target ≥60° (reduces tendon load)"
                                      : "✓ adequate",
        jm.avg_knee_flex_land < 45.0f ? ImVec4{0.95f,0.26f,0.21f,1.0f}
                                      : ImVec4{0.27f,0.76f,0.30f,1.0f});

    snprintf(buf, sizeof(buf), "%.1f°", jm.avg_valgus_land);
    draw_metric_row("Avg Valgus at Landing:", buf,
        jm.avg_valgus_land > 10.0f ? "⚠ >10° threshold (Hewett 2005)" : "✓ safe",
        jm.avg_valgus_land > 10.0f ? ImVec4{1.0f,0.76f,0.03f,1.0f}
                                   : ImVec4{0.27f,0.76f,0.30f,1.0f});

    snprintf(buf, sizeof(buf), "%.0f%%", jm.avg_arm_swing * 100.0f);
    draw_metric_row("Arm Swing Contribution:", buf,
        jm.avg_arm_swing < 0.50f ? "⚠ improve arm swing timing for height gain" : "✓ good");

    // Jump height trend chart
    if (jm.height_series.size() >= 2) {
        section_header("Jump Height Trend");
        std::vector<float> hs = jm.height_series;
        float chart_min = *std::min_element(hs.begin(), hs.end()) - 5.0f;
        float chart_max = *std::max_element(hs.begin(), hs.end()) + 5.0f;
        char overlay[32];
        snprintf(overlay, sizeof(overlay), "avg %.1f cm", jm.avg_height_cm);
        ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.95f,0.39f,0.10f,1.0f});
        ImGui::PlotLines("##jh", hs.data(), (int)hs.size(), 0, overlay,
                         chart_min, chart_max, {-1, 80});
        ImGui::PopStyleColor();
        ImGui::TextDisabled("Jump #1 → #%d  |  Y-axis: cm", (int)hs.size());

        // Per-jump breakdown table
        section_header("Per-Jump Landing Quality");
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, {0.0f,0.0f,0.0f,0.0f});
        if (ImGui::BeginTable("##jt", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
            {0, 120})) {
            ImGui::TableSetupColumn("#");
            ImGui::TableSetupColumn("Height (cm)");
            ImGui::TableSetupColumn("Knee Flex (°)");
            ImGui::TableSetupColumn("Valgus (°)");
            ImGui::TableSetupColumn("Landing");
            ImGui::TableHeadersRow();
            for (int i = 0; i < (int)jm.events.size(); i++) {
                const auto& e = jm.events[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0); ImGui::Text("%d", i+1);
                ImGui::TableSetColumnIndex(1);
                ImGui::PushStyleColor(ImGuiCol_Text, score_color(e.height_cm/60.0f));
                ImGui::Text("%.1f", e.height_cm);
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(2);
                ImGui::PushStyleColor(ImGuiCol_Text,
                    e.knee_flex_at_land >= 45.0f
                    ? ImVec4{0.27f,0.76f,0.30f,1.0f}
                    : ImVec4{0.95f,0.26f,0.21f,1.0f});
                ImGui::Text("%.0f", e.knee_flex_at_land);
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(3);
                ImGui::PushStyleColor(ImGuiCol_Text, risk_color(e.valgus_at_land/20.0f));
                ImGui::Text("%.1f", e.valgus_at_land);
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(4);
                bool soft = e.knee_flex_at_land >= 45.0f && e.valgus_at_land <= 10.0f;
                ImGui::PushStyleColor(ImGuiCol_Text,
                    soft ? ImVec4{0.27f,0.76f,0.30f,1.0f}
                         : ImVec4{0.95f,0.26f,0.21f,1.0f});
                ImGui::Text(soft ? "Soft" : "Stiff/Valgus");
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleColor();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Training Plan  (4-week DUP progression + Technique Block)
// ══════════════════════════════════════════════════════════════════════════════
static void draw_training_tab(const FullAnalysisResult& ar) {
    if (!ar.valid) { ImGui::TextDisabled("Run analysis to generate a training plan."); return; }
    const WeeklyPlan& plan = ar.training_plan;
    auto faults = detect_posture_faults(ar.performance, ar.injury, ar.jump);

    section_header(plan.title.c_str());
    ImGui::TextDisabled("Model: %s", plan.periodization_model.c_str());
    ImGui::Spacing();

    // ── Athlete notes / cautions ──────────────────────────────────────────
    if (!plan.athlete_notes.empty()) {
        ImVec4 box_col = plan.athlete_notes.find("PROTOCOL ACTIVE") != std::string::npos
            ? ImVec4{0.18f,0.10f,0.06f,1.0f}
            : ImVec4{0.10f,0.15f,0.10f,1.0f};
        ImGui::PushStyleColor(ImGuiCol_ChildBg, box_col);
        ImGui::BeginChild("##notes", {-1, 0}, true);
        ImGui::TextColored({0.95f,0.45f,0.10f,1.0f}, "Athlete Notes / Cautions:");
        ImGui::Spacing();
        ImGui::TextWrapped("%s", plan.athlete_notes.c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }

    // ── 4-week progression structure ──────────────────────────────────────
    struct WeekCfg {
        const char* tab;
        const char* focus;
        const char* load_guidance;
        ImVec4      accent;
    };
    static const WeekCfg WEEKS[4] = {
        { "Week 1  Base",
          "Base — Learn Movements",
          "Use prescribed sets/reps at moderate effort (RPE 6-7). "
          "Prioritise technique over load. This week establishes your baseline.",
          {0.50f,0.70f,0.95f,1.0f} },
        { "Week 2  Load",
          "Load — Progressive Overload",
          "+10% on all compound loads vs Week 1. Add 1 set to primary exercises. "
          "Maintain technique quality — if form breaks, reduce load not reps.",
          {0.27f,0.76f,0.30f,1.0f} },
        { "Week 3  Deload",
          "Deload — Adaptation Window",
          "Drop to 60% of Week 2 load. Keep the same movements but halve the volume. "
          "This week is where gains are consolidated — do NOT skip it.",
          {1.0f,0.76f,0.03f,1.0f} },
        { "Week 4  Peak",
          "Peak — High Intensity, Low Volume",
          "Reduce volume 40%, increase top-set intensity to 90% 1RM. "
          "Focus on power expression — this is your performance test week.",
          {0.95f,0.39f,0.10f,1.0f} },
    };

    if (ImGui::BeginTabBar("##weeks")) {
        for (int wi = 0; wi < 4; wi++) {
            if (ImGui::BeginTabItem(WEEKS[wi].tab)) {
                ImGui::Spacing();

                // Week focus bar
                ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.12f,0.16f,1.0f});
                ImGui::BeginChild("##weekfocus", {-1, 0}, true);
                ImGui::PushStyleColor(ImGuiCol_Text, WEEKS[wi].accent);
                ImGui::Text("%s", WEEKS[wi].focus);
                ImGui::PopStyleColor();
                ImGui::TextWrapped("%s", WEEKS[wi].load_guidance);
                ImGui::EndChild();
                ImGui::PopStyleColor();
                ImGui::Spacing();

                // ── Inner: day tabs + Technique Block ─────────────────────
                if (ImGui::BeginTabBar("##days")) {
                    for (const auto& day : plan.days) {
                        if (ImGui::BeginTabItem(day.label)) {
                            ImGui::Spacing();
                            ImGui::TextColored(WEEKS[wi].accent, "%s", day.focus);
                            ImGui::Separator();
                            ImGui::Spacing();

                            for (int ei = 0; ei < (int)day.exercises.size(); ei++) {
                                const auto& ex = day.exercises[ei];
                                ImGui::PushID(ei);
                                ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.12f,0.12f,0.17f,1.0f});
                                ImGui::BeginChild("##excard", {-1, 0}, true);
                                ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", ex.name);
                                ImGui::SameLine();
                                ImGui::TextDisabled("  %s", ex.load);
                                if (wi == 1)
                                    ImGui::SameLine(), ImGui::TextColored(
                                        {0.27f,0.76f,0.30f,0.9f}, "  [+10%%]");
                                else if (wi == 2)
                                    ImGui::SameLine(), ImGui::TextColored(
                                        {1.0f,0.76f,0.03f,0.9f}, "  [60%% vol]");
                                else if (wi == 3)
                                    ImGui::SameLine(), ImGui::TextColored(
                                        {0.95f,0.39f,0.10f,0.9f}, "  [90%% 1RM]");
                                ImGui::Spacing();
                                ImGui::PushStyleColor(ImGuiCol_Text, {0.70f,0.75f,0.80f,1.0f});
                                ImGui::TextWrapped("Targets: %s", ex.targets);
                                ImGui::PopStyleColor();
                                if (ex.science_ref && ex.science_ref[0] != '\0') {
                                    ImGui::PushStyleColor(ImGuiCol_Text, {0.50f,0.50f,0.58f,1.0f});
                                    ImGui::TextWrapped("Evidence: %s", ex.science_ref);
                                    ImGui::PopStyleColor();
                                }
                                ImGui::EndChild();
                                ImGui::PopStyleColor();
                                ImGui::PopID();
                                ImGui::Spacing();
                            }
                            ImGui::EndTabItem();
                        }
                    }

                    // ── Technique Block — drills from posture analysis ────
                    if (!faults.empty() && ImGui::BeginTabItem("Technique Block")) {
                        ImGui::Spacing();
                        ImGui::TextColored({0.95f,0.39f,0.10f,1.0f},
                            "Technique-Specific Drill Block");
                        ImGui::TextDisabled(
                            "Complete BEFORE main training session. "
                            "15-20 min. Stop if pain >3/10.");
                        ImGui::Separator(); ImGui::Spacing();

                        // Show Phase 1 drill from top 3 faults (progression by week)
                        int phase_idx = std::min(wi, 2); // week 1-3 = P1/P2/P3, week 4 = P3
                        int shown = 0;
                        for (const auto& fault : faults) {
                            if (shown >= 3) break;
                            if (phase_idx >= (int)fault.drills.size()) continue;
                            const PostureDrill& d = fault.drills[phase_idx];
                            ImVec4 phase_col =
                                phase_idx == 0 ? ImVec4{0.95f,0.26f,0.21f,1.0f} :
                                phase_idx == 1 ? ImVec4{1.0f,0.76f,0.03f,1.0f} :
                                                  ImVec4{0.27f,0.76f,0.30f,1.0f};

                            ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.12f,0.12f,0.17f,1.0f});
                            ImGui::BeginChild(
                                (std::string("##tb") + std::to_string(shown)).c_str(),
                                {-1, 0}, true);

                            ImGui::PushStyleColor(ImGuiCol_Text, phase_col);
                            ImGui::Text("%s", d.phase);
                            ImGui::PopStyleColor();
                            ImGui::SameLine(0, 8);
                            ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", d.name);
                            ImGui::SameLine(0, 8);
                            ImGui::TextDisabled("  %s", d.reps);
                            ImGui::Spacing();
                            ImGui::TextDisabled("Fixes: %s", fault.label);
                            ImGui::Spacing();
                            ImGui::PushStyleColor(ImGuiCol_Text, {0.70f,0.85f,0.70f,1.0f});
                            ImGui::TextWrapped("Cue: \"%s\"", d.cue);
                            ImGui::PopStyleColor();
                            ImGui::PushStyleColor(ImGuiCol_Text, {0.55f,0.55f,0.62f,1.0f});
                            ImGui::TextWrapped("Spot: %s", d.how_to_spot);
                            ImGui::PopStyleColor();

                            ImGui::EndChild();
                            ImGui::PopStyleColor();
                            ImGui::Spacing();
                            shown++;
                        }
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Session History
// ══════════════════════════════════════════════════════════════════════════════
static void draw_history_tab(const std::vector<SessionRecord>& history) {
    if (history.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No sessions recorded yet.");
        ImGui::TextDisabled("Complete an analysis to start your history.");
        return;
    }

    section_header("Progress Trends");

    // Extract series for trend charts
    std::vector<float> power_s, form_s, risk_s, jump_s;
    for (const auto& r : history) {
        power_s.push_back(r.power_score);
        form_s.push_back(r.form_score);
        risk_s.push_back(r.overall_risk);
        jump_s.push_back(r.avg_jump_height);
    }

    float chart_h = 65.0f;
    float chart_w = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;

    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.27f,0.76f,0.30f,1.0f});
    ImGui::PlotLines("##pw", power_s.data(), (int)power_s.size(), 0,
                     "Power", 0.0f, 1.0f, {chart_w, chart_h});
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.95f,0.39f,0.10f,1.0f});
    ImGui::PlotLines("##fm", form_s.data(), (int)form_s.size(), 0,
                     "Form", 0.0f, 1.0f, {chart_w, chart_h});
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.95f,0.26f,0.21f,1.0f});
    ImGui::PlotLines("##rk", risk_s.data(), (int)risk_s.size(), 0,
                     "Injury Risk", 0.0f, 1.0f, {chart_w, chart_h});
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.30f,0.60f,0.95f,1.0f});
    float jmax = jump_s.empty() ? 80.0f :
        *std::max_element(jump_s.begin(), jump_s.end()) + 10.0f;
    ImGui::PlotLines("##jmp", jump_s.data(), (int)jump_s.size(), 0,
                     "Avg Jump (cm)", 0.0f, jmax, {chart_w, chart_h});
    ImGui::PopStyleColor();

    section_header("Session Log");
    if (ImGui::BeginTable("##hist", 7,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        {0, 0})) {
        ImGui::TableSetupColumn("Date");
        ImGui::TableSetupColumn("Position");
        ImGui::TableSetupColumn("Power");
        ImGui::TableSetupColumn("Form");
        ImGui::TableSetupColumn("Risk");
        ImGui::TableSetupColumn("Avg Jump");
        ImGui::TableSetupColumn("Jumps");
        ImGui::TableHeadersRow();

        // Show newest first
        for (int i = (int)history.size()-1; i >= 0; i--) {
            const auto& r = history[i];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("%s", r.timestamp.substr(0,10).c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("%s", position_name(r.position));
            ImGui::TableSetColumnIndex(2);
            ImGui::PushStyleColor(ImGuiCol_Text, score_color(r.power_score));
            ImGui::Text("%.0f%%", r.power_score*100.0f);
            ImGui::PopStyleColor();
            ImGui::TableSetColumnIndex(3);
            ImGui::PushStyleColor(ImGuiCol_Text, score_color(r.form_score));
            ImGui::Text("%.0f%%", r.form_score*100.0f);
            ImGui::PopStyleColor();
            ImGui::TableSetColumnIndex(4);
            ImGui::PushStyleColor(ImGuiCol_Text, risk_color(r.overall_risk));
            ImGui::Text("%.0f%%", r.overall_risk*100.0f);
            ImGui::PopStyleColor();
            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%.1f cm", r.avg_jump_height);
            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%d", r.jumps_detected);
        }
        ImGui::EndTable();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// Helper: draw angle annotation bubble on 3D canvas
// ══════════════════════════════════════════════════════════════════════════════
static void draw_angle_annotation(
    ImDrawList* dl,
    const std::vector<Point3D>& pose, int joint_idx,
    const Camera3D& cam, const Skeleton3DView& view,
    const char* label, float value,
    float threshold_warn, float threshold_bad)
{
    if (joint_idx >= (int)pose.size()) return;
    const Point3D& pt = pose[joint_idx];
    ImVec2 orig = { view.center.x + cam.pan_x, view.center.y + cam.pan_y };
    ImVec2 sp   = project(pt.x, pt.y, pt.z, cam.yaw, cam.pitch, orig, cam.zoom);

    char buf[48];
    snprintf(buf, sizeof(buf), "%s %.0f°", label, value);

    ImU32 col = value > threshold_bad  ? IM_COL32(220,60,60,255) :
                value > threshold_warn ? IM_COL32(240,190,30,255) :
                                         IM_COL32(80,200,100,255);

    ImVec2 ts  = ImGui::CalcTextSize(buf);
    float  pad = 3.0f;
    float  ox  = 12.0f, oy = -ts.y - 10.0f;
    ImVec2 bp  = {sp.x + ox, sp.y + oy};

    dl->AddRectFilled({bp.x-pad, bp.y-pad}, {bp.x+ts.x+pad, bp.y+ts.y+pad},
                      IM_COL32(10,10,18,210), 3.0f);
    dl->AddRect({bp.x-pad, bp.y-pad}, {bp.x+ts.x+pad, bp.y+ts.y+pad},
                col, 3.0f, 0, 1.0f);
    dl->AddText(bp, col, buf);
    dl->AddLine(sp, {bp.x, bp.y + ts.y * 0.5f}, col, 1.0f);
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Technique — posture faults + Phase 1/2/3 corrective drills
// ══════════════════════════════════════════════════════════════════════════════
static void draw_technique_tab(const FullAnalysisResult& ar) {
    if (!ar.valid) {
        ImGui::TextDisabled("Run analysis to detect technique faults.");
        ImGui::Spacing();
        ImGui::TextDisabled("Load a video, select your position, and click Analyze Form.");
        return;
    }

    auto faults = detect_posture_faults(ar.performance, ar.injury, ar.jump);

    if (faults.empty()) {
        ImGui::Spacing();
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f},
            "No significant technique faults detected.");
        ImGui::TextDisabled("Form scores are within acceptable range.");
        return;
    }

    section_header("Detected Technique Faults");
    ImGui::TextDisabled(
        "Sorted by severity.  Work Phase 1 drills until criteria are met before Phase 2.");
    ImGui::Spacing();

    for (int fi = 0; fi < (int)faults.size(); fi++) {
        const DetectedFault& fault = faults[fi];
        ImVec4 sev_col = risk_color(fault.severity);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.13f,0.11f,0.09f,1.0f});
        ImGui::BeginChild(
            (std::string("##fault") + std::to_string(fi)).c_str(),
            {-1, 0}, true);

        // ── Fault title + severity bar ─────────────────────────────────
        ImGui::PushStyleColor(ImGuiCol_Text, sev_col);
        ImGui::Text("[%d]  %s", fi+1, fault.label);
        ImGui::PopStyleColor();
        ImGui::SameLine(0, 14);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, sev_col);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, {0.15f,0.15f,0.20f,1.0f});
        ImGui::ProgressBar(fault.severity, {110, 12}, "");
        ImGui::PopStyleColor(2);
        ImGui::SameLine(0, 6);
        ImGui::TextDisabled("%.0f%% severity", fault.severity * 100.0f);

        // ── Brief + mechanism ──────────────────────────────────────────
        ImGui::Spacing();
        ImGui::TextWrapped("%s", fault.brief);
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.09f,0.10f,0.14f,1.0f});
        ImGui::BeginChild(
            (std::string("##mech") + std::to_string(fi)).c_str(), {-1, 0}, true);
        ImGui::TextDisabled("Root cause:");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", fault.mechanism);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();
        ImGui::TextColored({0.95f,0.39f,0.10f,0.9f}, "Corrective Drills — Phase Progression");
        ImGui::Separator();
        ImGui::Spacing();

        // ── Drill cards ────────────────────────────────────────────────
        for (int di = 0; di < (int)fault.drills.size(); di++) {
            const PostureDrill& d = fault.drills[di];

            ImVec4 phase_col =
                (d.phase[6] == '1') ? ImVec4{0.95f,0.26f,0.21f,1.0f} :
                (d.phase[6] == '2') ? ImVec4{1.0f,0.76f,0.03f,1.0f} :
                                       ImVec4{0.27f,0.76f,0.30f,1.0f};

            ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.11f,0.12f,0.16f,1.0f});
            ImGui::BeginChild(
                (std::string("##drill") + std::to_string(fi*10+di)).c_str(),
                {-1, 0}, true);

            // Drill header
            ImGui::PushStyleColor(ImGuiCol_Text, phase_col);
            ImGui::Text("%s — %s", d.phase, d.phase_label);
            ImGui::PopStyleColor();
            ImGui::SameLine(0, 14);
            ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", d.name);
            ImGui::SameLine(0, 8);
            ImGui::TextDisabled("  %s", d.reps);
            ImGui::Spacing();

            // Three-column info strip
            float col_w = (ImGui::GetContentRegionAvail().x - 12.0f) / 3.0f;

            ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.07f,0.11f,0.07f,1.0f});
            ImGui::BeginChild(
                (std::string("##cu") + std::to_string(fi*100+di)).c_str(),
                {col_w, 0}, true);
            ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "Coaching cue:");
            ImGui::TextWrapped("\"%s\"", d.cue);
            ImGui::EndChild();
            ImGui::PopStyleColor();

            ImGui::SameLine(0, 4);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.07f,0.09f,0.14f,1.0f});
            ImGui::BeginChild(
                (std::string("##sp") + std::to_string(fi*100+di)).c_str(),
                {col_w, 0}, true);
            ImGui::TextColored({0.50f,0.70f,0.95f,1.0f}, "Spot the fault:");
            ImGui::TextWrapped("%s", d.how_to_spot);
            ImGui::EndChild();
            ImGui::PopStyleColor();

            ImGui::SameLine(0, 4);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.11f,0.09f,0.06f,1.0f});
            ImGui::BeginChild(
                (std::string("##pr") + std::to_string(fi*100+di)).c_str(),
                {-1, 0}, true);
            ImGui::TextColored({1.0f,0.76f,0.03f,1.0f}, "Progress when:");
            ImGui::TextWrapped("%s", d.progression);
            ImGui::EndChild();
            ImGui::PopStyleColor();

            ImGui::EndChild(); // drill card
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }

        ImGui::EndChild(); // fault card
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Movement / Jump Set Analysis  (position-aware)
// ══════════════════════════════════════════════════════════════════════════════
static void draw_movement_tab(const FullAnalysisResult& ar, Position pos) {
    if (!ar.valid) {
        ImGui::TextDisabled("Run analysis to see movement data.");
        return;
    }
    const JumpMetrics& jm = ar.jump;

    if (pos == Position::SETTER) {
        // ── Setter: Jump Set Analysis ─────────────────────────────────────
        section_header("Jump Set Mechanics");
        ImGui::TextDisabled(
            "Setters jump to see over the block, change tempo, and expand offensive options. "
            "Single-leg jump sets let you reach off-line passes without sacrificing elevation.");
        ImGui::Spacing();

        // Key setter metrics
        int jump_set_count = jm.total_jumps;
        float avg_elev = jm.avg_height_cm;

        // Estimate release timing: use arm swing score as proxy
        // High arm_swing_score = arms still moving fast = ball released early (rising phase)
        float early_release_pct = jm.avg_arm_swing;

        // Single-leg proxy: asymmetry in valgus (one side loading more)
        bool single_leg_detected = jm.avg_valgus_land > 4.0f && jm.avg_valgus_land < 12.0f;

        // Show metrics in a 2x2 grid
        float col_w = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.12f,0.18f,1.0f});
        ImGui::BeginChild("##jsm1", {col_w, 82}, true);
        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "Jump Sets Detected");
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, score_color(std::min(1.0f, jump_set_count / 8.0f)));
        ImGui::Text("  %d", jump_set_count);
        ImGui::PopStyleColor();
        ImGui::TextDisabled("  8+ per set = jump setting consistently");
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::SameLine(0, 8);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.12f,0.18f,1.0f});
        ImGui::BeginChild("##jsm2", {-1, 82}, true);
        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "Avg Set Elevation");
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, score_color(avg_elev / 45.0f));
        ImGui::Text("  %.1f cm", avg_elev);
        ImGui::PopStyleColor();
        ImGui::TextDisabled("  Target: 35–50 cm to see over middle block");
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.12f,0.18f,1.0f});
        ImGui::BeginChild("##jsm3", {col_w, 82}, true);
        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "Release Phase");
        ImGui::Spacing();
        const char* phase_label = early_release_pct > 0.55f ? "Rising (good — deceptive)"
                                : early_release_pct > 0.30f ? "Near peak (neutral)"
                                                            : "Descending (predictable)";
        ImVec4 phase_col = early_release_pct > 0.55f ? ImVec4{0.27f,0.76f,0.30f,1.0f}
                         : early_release_pct > 0.30f ? ImVec4{1.0f,0.76f,0.03f,1.0f}
                                                     : ImVec4{0.95f,0.26f,0.21f,1.0f};
        ImGui::PushStyleColor(ImGuiCol_Text, phase_col);
        ImGui::TextWrapped("  %s", phase_label);
        ImGui::PopStyleColor();
        ImGui::TextDisabled("  Releasing on rise = block can't time your hands");
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::SameLine(0, 8);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.12f,0.18f,1.0f});
        ImGui::BeginChild("##jsm4", {-1, 82}, true);
        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "Jump Type");
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text,
            single_leg_detected ? ImVec4{1.0f,0.76f,0.03f,1.0f}
                                : ImVec4{0.27f,0.76f,0.30f,1.0f});
        ImGui::Text("  %s", single_leg_detected ? "Single-leg detected" : "Two-leg (symmetric)");
        ImGui::PopStyleColor();
        ImGui::TextDisabled(single_leg_detected
            ? "  Reaching an off-line pass — normal"
            : "  Symmetric takeoff — good set position");
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();

        // Release timing coaching notes
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.09f,0.10f,0.14f,1.0f});
        ImGui::BeginChild("##jsnotes", {-1, 0}, true);
        section_header("Setter Jump Set Notes");
        ImGui::PushStyleColor(ImGuiCol_Text, {0.85f,0.85f,0.90f,1.0f});
        ImGui::TextWrapped(
            "Bruno Rezende (Brazil): releases on the rising phase ~80%% of the time. "
            "This makes the back set and quick set look IDENTICAL until ball contact — "
            "the block must commit late.\n\n"
            "Micah Christenson (USA): uses a higher peak elevation (~52 cm) to see the full "
            "block formation and deliver precision sets to the antenna zone.\n\n"
            "Key principle: your jump SET timing should be independent of your "
            "approach TEMPO — varying your release point within the jump adds deception "
            "the block cannot read from your feet.");
        ImGui::PopStyleColor();
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // Jump height trend (reuse)
        if (jm.height_series.size() >= 2) {
            section_header("Jump Height Trend (Jump Sets)");
            std::vector<float> hs = jm.height_series;
            float cmin = *std::min_element(hs.begin(),hs.end()) - 5.0f;
            float cmax = *std::max_element(hs.begin(),hs.end()) + 5.0f;
            char ov[48]; snprintf(ov,sizeof(ov),"avg %.1f cm",jm.avg_height_cm);
            ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4{0.30f,0.60f,0.95f,1.0f});
            ImGui::PlotLines("##jsh", hs.data(),(int)hs.size(),0,ov,cmin,cmax,{-1,70});
            ImGui::PopStyleColor();
            ImGui::TextDisabled("Consistency = less variance = block can't time you by your peak");
        }

    } else {
        // ── All other positions: existing jump analysis ───────────────────
        // Show generic jump metrics with position-appropriate language
        if (pos == Position::LIBERO || pos == Position::DEFENSIVE_SPECIALIST) {
            section_header("Defensive Movement");
            ImGui::TextDisabled("Jump events primarily reflect serve receive footwork and dive recovery.");
            ImGui::Spacing();
        } else {
            section_header("Jump Analysis");
        }

        // Reuse existing jump tab content
        draw_jump_tab(ar);
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: 3D View — skeleton + pro comparison
// ══════════════════════════════════════════════════════════════════════════════
// State struct kept by caller (AppState) so camera persists across frames.
struct View3DState {
    Camera3D        cam;
    int             pro_sel         = 0;   // index into filtered pro list
    bool            show_pro        = true;
    bool            show_grid       = true;
    bool            animating       = false;
    float           anim_t          = 0.0f; // 0-1 playback position
    double          anim_last_time  = 0.0;
    float           anim_speed      = 1.0f;
    Skeleton3DView  view;
};

static void draw_3d_tab(
    View3DState& st,
    const FullAnalysisResult& ar,
    const std::vector<std::vector<Point3D>>& pose_seq,
    Position pos,
    ReferenceState& ref_state,
    std::vector<ReferenceMotion>& builtins)
{
    ImGuiIO& io = ImGui::GetIO();

    // Auto-select setter reference motion on first load
    if (pos == Position::SETTER && ref_state.source == RefSource::NONE && !builtins.empty()) {
        // Find the SET_QUICK or SET_JUMP motion
        for (int bi = 0; bi < (int)builtins.size(); bi++) {
            if (builtins[bi].play_type == PlayType::SET_QUICK ||
                builtins[bi].play_type == PlayType::SET_JUMP) {
                ref_state.source     = RefSource::BUILTIN;
                ref_state.builtin_sel = bi;
                break;
            }
        }
    }

    // Select current frame's pose
    std::vector<Point3D> player_pose;
    if (!pose_seq.empty()) {
        if (st.animating) {
            // Advance animation time
            double now = glfwGetTime();
            float dt = (float)(now - st.anim_last_time) * st.anim_speed;
            st.anim_last_time = now;
            st.anim_t = fmodf(st.anim_t + dt / ((float)pose_seq.size() / 30.0f), 1.0f);
            player_pose = interpolate_pose(pose_seq, st.anim_t);
        } else {
            int fi = std::clamp((int)(st.anim_t * (pose_seq.size()-1)),
                                0, (int)pose_seq.size()-1);
            player_pose = pose_seq[fi];
        }
    }

    // Controls row
    section_header("3D Skeleton Viewer");
    ImGui::TextDisabled("Drag: orbit  |  Right-drag: pan  |  Scroll: zoom");
    ImGui::SameLine(0, 20);
    ImGui::Checkbox("Grid", &st.show_grid);
    ImGui::SameLine();
    ImGui::Checkbox("Pro overlay", &st.show_pro);
    ImGui::SameLine();
    if (ImGui::Button(st.animating ? "|| Pause" : "> Play")) {
        st.animating = !st.animating;
        st.anim_last_time = glfwGetTime();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120);
    ImGui::SliderFloat("Speed", &st.anim_speed, 0.1f, 4.0f, "%.1fx");

    // Playback scrubber + frame counter
    if (!pose_seq.empty()) {
        int total_f = (int)pose_seq.size();
        int cur_f   = std::clamp((int)(st.anim_t * (total_f - 1)), 0, total_f - 1);
        float scrub_w = ImGui::GetContentRegionAvail().x - 120.0f;
        ImGui::SetNextItemWidth(std::max(60.0f, scrub_w));
        ImGui::SliderFloat("##3dtime", &st.anim_t, 0.0f, 1.0f, "");
        ImGui::SameLine(0, 8);
        ImGui::TextDisabled("Frame %d / %d", cur_f + 1, total_f);
    }

    // Pro selector
    if (st.show_pro) {
        auto pros = get_pros_for_position(pos);
        if (!pros.empty()) {
            ImGui::SetNextItemWidth(200);
            if (ImGui::BeginCombo("##prosel",
                    pros[std::min(st.pro_sel,(int)pros.size()-1)]->name)) {
                for (int i = 0; i < (int)pros.size(); i++) {
                    if (ImGui::Selectable(pros[i]->name, st.pro_sel == i))
                        st.pro_sel = i;
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", pros[i]->best_for);
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine(0,8);
            const ProPlayerRef* pr = pros[std::min(st.pro_sel,(int)pros.size()-1)];
            ImGui::TextDisabled("%s — %s", pr->nationality, pr->key_strength);
        }
    }

    // ── Reference source row ──────────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextDisabled("Reference:");
    ImGui::SameLine(90); ImGui::SetNextItemWidth(120);
    const char* src_items[] = {"None", "Built-in", "My Clip"};
    int src_int = (int)ref_state.source;
    if (ImGui::Combo("##refsrc", &src_int, src_items, 3))
        ref_state.source = (RefSource)src_int;

    if (ref_state.source == RefSource::BUILTIN) {
        ImGui::SameLine(0, 10); ImGui::SetNextItemWidth(200);
        const char* combo_label = (ref_state.builtin_sel < (int)builtins.size())
            ? builtins[ref_state.builtin_sel].name : "None";
        if (ImGui::BeginCombo("##refmot", combo_label)) {
            for (int i = 0; i < (int)builtins.size(); i++)
                if (ImGui::Selectable(builtins[i].name, ref_state.builtin_sel == i))
                    ref_state.builtin_sel = i;
            ImGui::EndCombo();
        }
        if (ref_state.builtin_sel < (int)builtins.size()) {
            const auto& bm = builtins[ref_state.builtin_sel];
            ImGui::SameLine(0, 8);
            ImGui::TextDisabled("%s", bm.player_style);
        }
    } else if (ref_state.source == RefSource::USER_CLIP) {
        ImGui::SameLine(0, 10); ImGui::SetNextItemWidth(200);
        ImGui::InputText("##refpath", ref_state.path_buf, sizeof(ref_state.path_buf));
        ImGui::SameLine(0, 4);
        if (ImGui::Button("Load##refload", {60, 22})) {
            ref_state.user_vid.loaded = false;
            ref_state.user_vid.path   = ref_state.path_buf;
        }
        if (ref_state.user_vid.loaded)
            ImGui::SameLine(0, 8),
            ImGui::TextColored({0.27f, 0.76f, 0.30f, 1.0f},
                "[%d frames]", ref_state.user_vid.total_frames);
    }

    ImGui::Spacing();

    // Canvas
    ImVec2 canvas_sz = { ImGui::GetContentRegionAvail().x,
                         std::max(200.0f, ImGui::GetContentRegionAvail().y - 8.0f) };
    ImVec2 canvas_pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Dark background
    dl->AddRectFilled(canvas_pos, {canvas_pos.x+canvas_sz.x, canvas_pos.y+canvas_sz.y},
                      IM_COL32(14,14,20,255), 6.0f);

    // Legend
    dl->AddCircleFilled({canvas_pos.x+14, canvas_pos.y+14}, 5, IM_COL32(242,100,26,255));
    dl->AddText({canvas_pos.x+22, canvas_pos.y+7}, IM_COL32(200,200,200,220), "You");
    if (st.show_pro) {
        dl->AddCircleFilled({canvas_pos.x+66, canvas_pos.y+14}, 5, IM_COL32(60,140,240,255));
        const char* ref_label = (ref_state.source != RefSource::NONE)
            ? "Ref" : "Pro ref";
        dl->AddText({canvas_pos.x+74, canvas_pos.y+7}, IM_COL32(200,200,200,220), ref_label);
    }

    // InvisibleButton to capture input
    ImGui::InvisibleButton("##3dcanvas", canvas_sz);
    st.view.begin_canvas(canvas_pos, canvas_sz);
    st.view.handle_input(st.cam);

    // Court (always draw for spatial context)
    st.view.draw_court(dl, st.cam, pos);

    // Render player mesh
    if (!player_pose.empty()) {
        st.view.render_pose(dl, player_pose, st.cam,
            IM_COL32(242,100,26,255),   // orange joints
            IM_COL32(220,80,20,200),    // orange bones
            1.0f, 6.0f, 3.0f);
        // For setters: draw set trajectory arc from wrist
        if (pos == Position::SETTER) {
            PlayType pt = PlayType::SET_QUICK;
            if (ref_state.source == RefSource::BUILTIN &&
                ref_state.builtin_sel < (int)builtins.size())
                pt = builtins[ref_state.builtin_sel].play_type;
            st.view.draw_set_arc(dl, st.cam, player_pose, pt);
        }
    }

    // Render reference ghost (builtin or user clip if loaded; else synthetic delta)
    if (st.show_pro && !player_pose.empty()) {
        const auto* ref_poses = get_ref_poses(ref_state, builtins);
        if (ref_poses && !ref_poses->empty()) {
            // Use actual reference pose interpolated to current playback time
            std::vector<Point3D> ref_pose = interpolate_pose(*ref_poses, st.anim_t);
            st.view.render_pose(dl, ref_pose, st.cam,
                IM_COL32(60, 140, 240, 200),   // blue joints
                IM_COL32(40, 110, 220, 160),   // blue bones
                0.55f, 5.0f, 2.0f);
        } else {
            // Fallback: synthetic pro-delta (hips lower, arms higher)
            auto pros = get_pros_for_position(pos);
            if (!pros.empty()) {
                std::vector<Point3D> pro_pose = player_pose;
                for (int j : {LM::L_HIP, LM::R_HIP}) {
                    if (j < (int)pro_pose.size()) pro_pose[j].y += 0.04f;
                }
                for (int j : {LM::L_KNEE, LM::R_KNEE}) {
                    if (j < (int)pro_pose.size()) pro_pose[j].y += 0.02f;
                }
                for (int j : {LM::L_ELBOW, LM::R_ELBOW, LM::L_WRIST, LM::R_WRIST}) {
                    if (j < (int)pro_pose.size()) pro_pose[j].y -= 0.03f;
                }
                st.view.render_pose(dl, pro_pose, st.cam,
                    IM_COL32(60, 140, 240, 200),   // blue joints
                    IM_COL32(40, 110, 220, 160),   // blue bones
                    0.55f, 5.0f, 2.0f);
            }
        }
    }

    if (player_pose.empty()) {
        ImVec2 c = {canvas_pos.x + canvas_sz.x*0.5f, canvas_pos.y + canvas_sz.y*0.5f};
        const char* msg = "Run analysis to populate 3D view";
        ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText({c.x-ts.x*0.5f, c.y-ts.y*0.5f}, IM_COL32(80,80,100,200), msg);
    }

    st.view.end_canvas(dl);
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Scenario Replay — full 3D animated replay with ghost overlay
// ══════════════════════════════════════════════════════════════════════════════
struct ScenarioState {
    int            play_type_sel   = 0;
    int            pro_sel         = 0;
    int            option_sel      = 0;
    int            flagged_frame   = 0;
    bool           analysis_run    = false;
    ScenarioAnalysis result;
    Camera3D        cam;
    Skeleton3DView  view;
    // Animation
    float           anim_t         = 0.0f;   // 0..1 over full sequence
    bool            anim_playing   = false;
    double          anim_last_time = 0.0;
    float           anim_speed     = 1.0f;
};

static void draw_scenario_tab(
    ScenarioState& ss,
    const FullAnalysisResult& ar,
    const std::vector<std::vector<Point3D>>& pose_seq,
    Position pos,
    ReferenceState& ref_state,
    std::vector<ReferenceMotion>& builtins)
{
    // ── Setup bar ─────────────────────────────────────────────────────────
    const char* play_names[] = {
        "Quick Set","Back Set","Jump Set","Emergency Set",
        "Attack Approach","Block Read","Dig / Dive","Serve Receive"
    };
    ImGui::Text("Play:");
    ImGui::SameLine(50); ImGui::SetNextItemWidth(140);
    ImGui::Combo("##playt", &ss.play_type_sel, play_names, 8);

    auto pros = get_pros_for_position(pos);
    if (pros.empty()) pros = get_pros_for_position(Position::UNSET);
    ImGui::SameLine(0,14); ImGui::Text("Pro:");
    ImGui::SameLine(); ImGui::SetNextItemWidth(150);
    if (ImGui::BeginCombo("##scpro",
            pros[std::min(ss.pro_sel,(int)pros.size()-1)]->name)) {
        for (int i = 0; i < (int)pros.size(); i++)
            if (ImGui::Selectable(pros[i]->name, ss.pro_sel == i)) ss.pro_sel = i;
        ImGui::EndCombo();
    }

    ImGui::SameLine(0,14); ImGui::Text("Frame:");
    ImGui::SameLine(); ImGui::SetNextItemWidth(70);
    ImGui::InputInt("##scframe", &ss.flagged_frame, 1);
    if (!pose_seq.empty())
        ss.flagged_frame = std::clamp(ss.flagged_frame, 0, (int)pose_seq.size()-1);

    ImGui::SameLine(0,10);
    if (ImGui::Button("Analyse Play", {120,24})) {
        const ProPlayerRef* pr = pros[std::min(ss.pro_sel,(int)pros.size()-1)];
        ss.result = generate_scenario(
            (PlayType)ss.play_type_sel, ss.flagged_frame, pr,
            ar.valid ? ar.performance : PerformanceResult{});
        ss.analysis_run = true;
        ss.option_sel   = 0;
        ss.cam.yaw      = 28.0f;
        ss.cam.pitch    = 14.0f;
        ss.anim_t       = 0.0f;
        ss.anim_playing = false;
    }

    if (!ss.analysis_run) {
        ImGui::Spacing();
        ImGui::TextDisabled("Select play type + pro ref, flag the frame, then click Analyse Play.");
        return;
    }

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

    // ── Main split: LEFT = 3D replay, RIGHT = options panel ──────────────
    float avail_w = ImGui::GetContentRegionAvail().x;
    float avail_h = ImGui::GetContentRegionAvail().y;
    float left_w  = avail_w * 0.60f;
    float right_w = avail_w - left_w - 8.0f;

    // ═══════════════════════════════════════════════════════════
    // LEFT: full 3D animated replay
    // ═══════════════════════════════════════════════════════════
    float ctrl_h  = 46.0f;
    float tl_h    = 18.0f;
    float canvas_h = avail_h - ctrl_h - tl_h - 8.0f;

    // Advance animation
    if (ss.anim_playing && !pose_seq.empty()) {
        double now = glfwGetTime();
        float  dt  = (float)(now - ss.anim_last_time) * ss.anim_speed;
        ss.anim_last_time = now;
        float dur = (float)pose_seq.size() / 30.0f;  // assume 30 fps
        ss.anim_t += dt / dur;
        if (ss.anim_t >= 1.0f) { ss.anim_t = 0.0f; }  // loop
    }

    // Current pose
    std::vector<Point3D> cur_pose;
    int cur_frame = 0;
    if (!pose_seq.empty()) {
        cur_frame = std::clamp((int)(ss.anim_t * (pose_seq.size()-1)),
                               0, (int)pose_seq.size()-1);
        cur_pose = interpolate_pose(pose_seq, ss.anim_t);
    }

    // Ghost alpha: fade in starting 5 frames before flagged, full at flagged
    float ghost_alpha = 0.0f;
    if (!pose_seq.empty()) {
        float flag_t = (float)ss.flagged_frame / (float)(pose_seq.size()-1);
        float dt_to_flag = ss.anim_t - flag_t;
        float fade_window = 5.0f / (float)(pose_seq.size()-1);
        ghost_alpha = std::clamp(dt_to_flag / fade_window, 0.0f, 0.70f);
    }

    // 3D canvas
    ImVec2 canvas_pos = ImGui::GetCursorScreenPos();
    ImVec2 canvas_sz  = { left_w, canvas_h };
    ImDrawList* dl    = ImGui::GetWindowDrawList();
    dl->AddRectFilled(canvas_pos,
        {canvas_pos.x+canvas_sz.x, canvas_pos.y+canvas_sz.y},
        IM_COL32(12,12,18,255), 6.0f);

    // Legend
    auto legend_dot = [&](float lx, float ly, ImU32 c, const char* txt) {
        dl->AddCircleFilled({canvas_pos.x+lx, canvas_pos.y+ly+7}, 5, c);
        dl->AddText({canvas_pos.x+lx+10, canvas_pos.y+ly}, IM_COL32(200,200,200,220), txt);
    };
    legend_dot(8,  6, IM_COL32(180,60,60,255),  "You (actual)");
    legend_dot(105,6, IM_COL32(60,200,100,255), "Suggested");
    // Frame counter
    if (!pose_seq.empty()) {
        char fbuf[32];
        snprintf(fbuf, sizeof(fbuf), "Frame %d / %d", cur_frame, (int)pose_seq.size()-1);
        ImVec2 fts = ImGui::CalcTextSize(fbuf);
        dl->AddText({canvas_pos.x + canvas_sz.x - fts.x - 8,
                     canvas_pos.y + 6}, IM_COL32(120,120,140,200), fbuf);
    }

    ImGui::InvisibleButton("##sccanvas", canvas_sz);
    ss.view.begin_canvas(canvas_pos, canvas_sz);
    ss.view.handle_input(ss.cam);
    ss.view.draw_court(dl, ss.cam, pos);

    if (!cur_pose.empty()) {
        // Actual player pose
        ss.view.render_pose(dl, cur_pose, ss.cam,
            IM_COL32(200,70,50,230), IM_COL32(170,45,30,190), 1.0f, 6.0f, 3.0f);

        // Angle annotations — only show at/after flagged frame
        if (ar.valid && cur_frame >= ss.flagged_frame) {
            if (ar.injury.avg_knee_valgus_deg > 5.0f && LM::L_KNEE < (int)cur_pose.size())
                draw_angle_annotation(dl, cur_pose, LM::L_KNEE,
                    ss.cam, ss.view, "Valgus", ar.injury.avg_knee_valgus_deg, 8.0f, 12.0f);
            if (ar.jump.total_jumps > 0 && ar.jump.avg_knee_flex_land < 65.0f
                    && LM::R_KNEE < (int)cur_pose.size())
                draw_angle_annotation(dl, cur_pose, LM::R_KNEE,
                    ss.cam, ss.view, "Flex", ar.jump.avg_knee_flex_land, 50.0f, 40.0f);
            if (ar.performance.corrections[2] > 0.40f && LM::R_ELBOW < (int)cur_pose.size())
                draw_angle_annotation(dl, cur_pose, LM::R_ELBOW,
                    ss.cam, ss.view, "Arc", (1.0f-ar.performance.corrections[2])*180.0f,
                    130.0f, 110.0f);
        }

        // Ghost overlay — fades in from flagged frame onward
        if (ghost_alpha > 0.01f) {
            const auto* ref_poses = get_ref_poses(ref_state, builtins);
            if (ref_poses && !ref_poses->empty()) {
                // Use actual reference pose at current animation time
                std::vector<Point3D> ref_pose = interpolate_pose(*ref_poses, ss.anim_t);
                ImU32 ghost_col = IM_COL32(
                    60, 200, 100,
                    (int)(ghost_alpha * 220.0f));
                ss.view.render_pose(dl, ref_pose, ss.cam,
                    ghost_col, IM_COL32(40, 170, 80, (int)(ghost_alpha * 180.0f)),
                    ghost_alpha, 5.0f, 2.5f);
            } else if (ss.option_sel < (int)ss.result.options.size()) {
                const ScenarioOption& opt = ss.result.options[ss.option_sel];
                ss.view.render_scenario_ghost(dl, cur_pose, opt, ss.cam,
                    IM_COL32(60, 200, 100, 220), ghost_alpha);
            }
        }
    } else {
        ImVec2 c = {canvas_pos.x+canvas_sz.x*0.5f, canvas_pos.y+canvas_sz.y*0.5f};
        const char* msg = "Run analysis to populate 3D replay";
        ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText({c.x-ts.x*0.5f, c.y-ts.y*0.5f}, IM_COL32(80,80,100,200), msg);
    }
    ss.view.end_canvas(dl);

    // ── Timeline bar ──────────────────────────────────────────────────────
    if (!pose_seq.empty()) {
        ImVec2 tl_pos = ImGui::GetCursorScreenPos();
        float  tl_w   = left_w;
        dl->AddRectFilled(tl_pos, {tl_pos.x+tl_w, tl_pos.y+tl_h},
                          IM_COL32(22,22,30,255), 3.0f);
        // Played portion
        dl->AddRectFilled(tl_pos, {tl_pos.x+tl_w*ss.anim_t, tl_pos.y+tl_h},
                          IM_COL32(70,70,100,200), 3.0f);
        // Flagged frame marker (orange triangle)
        float fx = tl_pos.x + tl_w * ((float)ss.flagged_frame/(float)(pose_seq.size()-1));
        dl->AddTriangleFilled(
            {fx, tl_pos.y}, {fx-5, tl_pos.y+tl_h}, {fx+5, tl_pos.y+tl_h},
            IM_COL32(242,100,26,230));
        dl->AddText({fx+4, tl_pos.y+1}, IM_COL32(242,160,60,220), "F");
        // Scrubber as InvisibleButton so user can click to seek
        ImGui::InvisibleButton("##tl", {tl_w, tl_h});
        if (ImGui::IsItemHovered() && ImGui::IsMouseDown(0)) {
            float rel = (ImGui::GetMousePos().x - tl_pos.x) / tl_w;
            ss.anim_t       = std::clamp(rel, 0.0f, 1.0f);
            ss.anim_playing = false;
        }
    } else {
        ImGui::Dummy({left_w, tl_h});
    }

    // ── Playback controls ─────────────────────────────────────────────────
    const float CB = 32.0f;
    if (ImGui::Button("|<", {CB,24}) && !pose_seq.empty())
        { ss.anim_t = 0.0f; ss.anim_playing = false; }
    ImGui::SameLine(0,3);
    if (ImGui::Button(ss.anim_playing ? "||" : " >", {CB,24})) {
        ss.anim_playing = !ss.anim_playing;
        if (ss.anim_playing) ss.anim_last_time = glfwGetTime();
    }
    ImGui::SameLine(0,3);
    // Jump to flagged frame
    if (ImGui::Button("Go to Flag", {90,24}) && !pose_seq.empty()) {
        ss.anim_t = (float)ss.flagged_frame / (float)(pose_seq.size()-1);
        ss.anim_playing = false;
    }
    ImGui::SameLine(0,14);
    ImGui::TextDisabled("Speed:");
    ImGui::SameLine(0,6); ImGui::SetNextItemWidth(100);
    ImGui::SliderFloat("##scspd", &ss.anim_speed, 0.1f, 3.0f, "%.1fx");
    ImGui::SameLine(0,14);
    ImGui::TextDisabled("Drag canvas to orbit  |  Scroll=zoom  |  R-drag=pan");

    // ═══════════════════════════════════════════════════════════
    // RIGHT: what went wrong + options + drill
    // ═══════════════════════════════════════════════════════════
    // Position the right panel beside the controls
    // We need to jump back up — use SetCursorScreenPos
    ImGui::SetCursorScreenPos({
        canvas_pos.x + left_w + 8.0f,
        canvas_pos.y
    });

    float rh = avail_h - 4.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.10f,0.14f,1.0f});
    ImGui::BeginChild("##scright", {right_w, rh}, true);

    // What went wrong
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.17f,0.09f,0.06f,1.0f});
    ImGui::BeginChild("##wrong", {-1, 0}, true);
    ImGui::TextColored({0.95f,0.45f,0.10f,1.0f}, "What went wrong:");
    ImGui::TextWrapped("%s", ss.result.what_went_wrong.c_str());
    ImGui::TextDisabled("Ref: %s", ss.result.reference_player_name.c_str());
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    // Option buttons
    ImGui::TextColored({0.95f,0.39f,0.10f,0.9f}, "Alternative approaches:");
    ImGui::Spacing();
    for (int i = 0; i < (int)ss.result.options.size(); i++) {
        bool sel = (ss.option_sel == i);
        if (sel) ImGui::PushStyleColor(ImGuiCol_Button, {0.95f,0.39f,0.10f,0.80f});
        if (ImGui::Button(ss.result.options[i].title, {-1, 26}))
            ss.option_sel = i;
        if (sel) ImGui::PopStyleColor();
    }

    if (ss.option_sel < (int)ss.result.options.size()) {
        const ScenarioOption& opt = ss.result.options[ss.option_sel];
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", opt.title);
        ImGui::TextDisabled("Based on: %s", opt.pro_ref);
        ImGui::Spacing();
        ImGui::TextWrapped("%s", opt.what_changed);
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.08f,0.14f,0.08f,1.0f});
        ImGui::BeginChild("##cue", {-1, 0}, true);
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "Coaching cue:");
        ImGui::TextWrapped("\"%s\"", opt.coaching_cue);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // Corrective drill
        if (ar.valid) {
            auto faults = detect_posture_faults(ar.performance, ar.injury, ar.jump);
            PlayType target_pt = (PlayType)ss.play_type_sel;
            const DetectedFault* best = nullptr;
            for (const auto& f : faults) {
                if (fault_to_play_type(f.type) == target_pt) { best = &f; break; }
            }
            if (!best && !faults.empty()) best = &faults[0];
            if (best && !best->drills.empty()) {
                ImGui::Spacing(); ImGui::Separator();
                ImGui::TextColored({0.95f,0.39f,0.10f,0.9f}, "Practice drill:");
                const PostureDrill& d = best->drills[0];
                ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.11f,0.12f,0.16f,1.0f});
                ImGui::BeginChild("##scdrill", {-1, 0}, true);
                ImGui::TextColored({0.95f,0.26f,0.21f,1.0f}, "P1");
                ImGui::SameLine(0,6);
                ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", d.name);
                ImGui::Spacing();
                ImGui::TextDisabled("%s", d.reps);
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, {0.70f,0.85f,0.70f,1.0f});
                ImGui::TextWrapped("\"%s\"", d.cue);
                ImGui::PopStyleColor();
                ImGui::EndChild();
                ImGui::PopStyleColor();
            }
        }
    }

    ImGui::EndChild(); // ##scright
    ImGui::PopStyleColor();
}

// ══════════════════════════════════════════════════════════════════════════════
// Helper: draw top-down court diagram with attack arrows
// ══════════════════════════════════════════════════════════════════════════════
static void draw_court_diagram(
    ImDrawList* dl,
    ImVec2 origin, float w, float h,
    const GameSituation& sit,
    int selected_option)  // -1 = none
{
    // Court background
    dl->AddRectFilled(origin, {origin.x+w, origin.y+h}, IM_COL32(20,20,28,255), 4.0f);

    // Helper: normalised full-court (x,y) → screen pos
    // y=0 = your baseline (bottom), y=1 = opp baseline (top)
    auto cs = [&](float cx, float cy) -> ImVec2 {
        return { origin.x + cx*w,
                 origin.y + (1.0f - cy)*h };  // flip y: 0 at bottom
    };

    // Court outline
    ImU32 line_col = IM_COL32(90,90,110,220);
    dl->AddRect(origin, {origin.x+w, origin.y+h}, line_col, 4.0f, 0, 1.5f);

    // Your half (bottom) — slightly lighter
    dl->AddRectFilled(cs(0,0), cs(1,0.5f), IM_COL32(25,35,28,255));
    // Opponent half (top)
    dl->AddRectFilled(cs(0,0.5f), cs(1,1), IM_COL32(30,22,28,255));

    // Net line
    dl->AddLine(cs(0,0.5f), cs(1,0.5f), IM_COL32(210,210,240,200), 2.5f);
    // Zone dividers (your half — dashed effect via short lines)
    for (float x : {0.333f, 0.667f}) {
        ImVec2 a = cs(x, 0.0f), b = cs(x, 0.5f);
        for (float t = 0; t < 1.0f; t += 0.1f) {
            if ((int)(t*10) % 2 == 0)
                dl->AddLine(
                    {a.x, a.y + (b.y-a.y)*t},
                    {a.x, a.y + (b.y-a.y)*(t+0.08f)},
                    IM_COL32(55,60,70,160), 1.0f);
        }
    }
    // Opponent half zone dividers
    for (float x : {0.333f, 0.667f}) {
        ImVec2 a = cs(x, 0.5f), b = cs(x, 1.0f);
        for (float t = 0; t < 1.0f; t += 0.1f) {
            if ((int)(t*10) % 2 == 0)
                dl->AddLine(
                    {a.x, a.y + (b.y-a.y)*t},
                    {a.x, a.y + (b.y-a.y)*(t+0.08f)},
                    IM_COL32(55,60,70,100), 1.0f);
        }
    }

    // Zone labels (your half: 1-6)
    const char* zone_labels[] = {"","1","2","3","4","5","6"};
    // Standard volleyball zone layout (your half):
    // 4=left-front, 3=mid-front, 2=right-front, 5=left-back, 6=mid-back, 1=right-back
    struct ZonePos { float x, y; int idx; };
    static const ZonePos zones[] = {
        {0.83f,0.15f,1}, {0.83f,0.37f,2}, {0.50f,0.37f,3},
        {0.17f,0.37f,4}, {0.17f,0.15f,5}, {0.50f,0.15f,6}
    };
    for (const auto& z : zones) {
        ImVec2 zp = cs(z.x, z.y);
        dl->AddText({zp.x-4, zp.y-6}, IM_COL32(80,90,100,160), zone_labels[z.idx]);
    }
    // Opponent side: mirror labels
    static const ZonePos zones_opp[] = {
        {0.17f,0.85f,1}, {0.17f,0.63f,2}, {0.50f,0.63f,3},
        {0.83f,0.63f,4}, {0.83f,0.85f,5}, {0.50f,0.85f,6}
    };
    for (const auto& z : zones_opp) {
        ImVec2 zp = cs(z.x, z.y);
        dl->AddText({zp.x-4, zp.y-6}, IM_COL32(80,80,90,120), zone_labels[z.idx]);
    }

    // "You" half label
    ImVec2 yl = cs(0.02f, 0.04f);
    dl->AddText(yl, IM_COL32(60,100,60,180), "Your half");
    ImVec2 ol = cs(0.02f, 0.94f);
    dl->AddText(ol, IM_COL32(100,60,60,180), "Opp half");

    // Block markers
    for (const auto& bk : sit.blocks) {
        ImVec2 bc = cs(bk.x, bk.y);
        float bw = bk.width * w * 0.5f;
        dl->AddRectFilled({bc.x-bw, bc.y-5}, {bc.x+bw, bc.y+5},
                          IM_COL32(60,60,180,200), 3.0f);
        ImVec2 lts = ImGui::CalcTextSize(bk.label);
        dl->AddText({bc.x-lts.x*0.5f, bc.y-14}, IM_COL32(120,120,220,200), bk.label);
    }

    // Attack option arrows
    for (int i = 0; i < (int)sit.options.size(); i++) {
        const CourtArrow& a = sit.options[i].arrow;
        bool  is_sel = (i == selected_option);
        ImU32 col    = is_sel ? a.color : ((a.color & 0x00FFFFFF) | 0x60000000);
        float thick  = is_sel ? 2.5f : 1.2f;

        ImVec2 s = cs(a.src_x, a.src_y);
        ImVec2 d = cs(a.dst_x, a.dst_y);

        dl->AddLine(s, d, col, thick);
        // Arrowhead
        float dx = d.x-s.x, dy = d.y-s.y;
        float len = sqrtf(dx*dx+dy*dy);
        if (len > 0) {
            float nx = dx/len, ny = dy/len;
            float aw = is_sel ? 8.0f : 5.0f;
            dl->AddTriangleFilled(d,
                {d.x - nx*aw - ny*aw*0.5f, d.y - ny*aw + nx*aw*0.5f},
                {d.x - nx*aw + ny*aw*0.5f, d.y - ny*aw - nx*aw*0.5f},
                col);
        }
        // Label near arrow head (only for selected)
        if (is_sel && a.label) {
            ImVec2 lp = {d.x+4, d.y-10};
            dl->AddText(lp, col, a.label);
        }
        // Source dot
        dl->AddCircleFilled(s, is_sel ? 5.0f : 3.0f, col);
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAB: Game Sense — tactical decision trees + court diagrams
// ══════════════════════════════════════════════════════════════════════════════
struct GameSenseState {
    int situation_sel = 0;
    int option_sel    = 0;
};

static void draw_game_sense_tab(GameSenseState& gs, Position pos) {
    // Show position context
    if (pos == Position::SETTER) {
        ImGui::TextColored({0.50f,0.70f,0.95f,1.0f},
            "Setter view — setter decision situations shown first");
        ImGui::Spacing();
    }

    section_header("Game Sense — Tactical Decision Training");
    ImGui::TextDisabled(
        "Select a situation you encounter in games. "
        "Study what to READ, then pick the best tactical option.");
    ImGui::Spacing();

    // Situation selector — ordered by position relevance
    auto order = get_situation_order(pos);
    int clamped_sel = std::min(gs.situation_sel, NUM_SITUATIONS-1);
    if (ImGui::BeginCombo("##sitsel",
            GAME_SITUATIONS[order[clamped_sel]].label,
            ImGuiComboFlags_None)) {
        for (int i = 0; i < NUM_SITUATIONS; i++) {
            bool sel = (gs.situation_sel == i);
            if (ImGui::Selectable(GAME_SITUATIONS[order[i]].label, sel))
                { gs.situation_sel = i; gs.option_sel = 0; }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::Separator(); ImGui::Spacing();

    const GameSituation& sit =
        GAME_SITUATIONS[order[std::min(gs.situation_sel, NUM_SITUATIONS-1)]];

    // ── Main split: LEFT = info, RIGHT = court diagram ────────────────────
    float avail_w = ImGui::GetContentRegionAvail().x;
    float avail_h = ImGui::GetContentRegionAvail().y;
    float left_w  = avail_w * 0.52f;
    float right_w = avail_w - left_w - 8.0f;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.10f,0.10f,0.14f,1.0f});
    ImGui::BeginChild("##gsinfo", {left_w, avail_h}, true);

    // Situation description
    ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "%s", sit.label);
    ImGui::Spacing();
    ImGui::TextWrapped("%s", sit.description);
    ImGui::Spacing();

    // Read cue (highlight box)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.08f,0.12f,0.08f,1.0f});
    ImGui::BeginChild("##readcue", {-1,0}, true);
    ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "What to READ:");
    ImGui::TextWrapped("%s", sit.read_cue);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    // Common mistake
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.15f,0.08f,0.08f,1.0f});
    ImGui::BeginChild("##mistake", {-1,0}, true);
    ImGui::TextColored({0.95f,0.26f,0.21f,1.0f}, "Common mistake:");
    ImGui::TextWrapped("%s", sit.common_mistake);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

    // Tactical option buttons
    ImGui::TextColored({0.95f,0.39f,0.10f,0.9f}, "Tactical options:");
    ImGui::Spacing();
    for (int i = 0; i < (int)sit.options.size(); i++) {
        bool sel = (gs.option_sel == i);
        if (sel) ImGui::PushStyleColor(ImGuiCol_Button, {0.95f,0.39f,0.10f,0.80f});
        if (ImGui::Button(sit.options[i].name, {-1, 26}))
            gs.option_sel = i;
        if (sel) ImGui::PopStyleColor();
    }

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

    // Selected option detail
    if (gs.option_sel < (int)sit.options.size()) {
        const CourtOption& opt = sit.options[gs.option_sel];

        ImGui::TextColored({0.95f,0.80f,0.50f,1.0f}, "%s", opt.name);
        ImGui::SameLine(0,12);
        ImGui::PushStyleColor(ImGuiCol_Text, score_color(opt.success_pct/100.0f));
        ImGui::Text("~%.0f%% kill rate", opt.success_pct);
        ImGui::PopStyleColor();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.09f,0.10f,0.14f,1.0f});
        ImGui::BeginChild("##optdetail", {-1, 0}, true);

        ImGui::TextColored({0.50f,0.70f,0.95f,1.0f}, "When to use:");
        ImGui::TextWrapped("%s", opt.when_to_use);
        ImGui::Spacing();
        ImGui::TextColored({0.27f,0.76f,0.30f,1.0f}, "Execution cue:");
        ImGui::TextWrapped("\"%s\"", opt.execution_cue);
        ImGui::Spacing();
        ImGui::TextColored({1.0f,0.76f,0.03f,1.0f}, "Why it works:");
        ImGui::TextWrapped("%s", opt.why_it_works);

        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    ImGui::EndChild(); // gsinfo
    ImGui::PopStyleColor();

    ImGui::SameLine();

    // ── RIGHT: Court diagram ───────────────────────────────────────────────
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.08f,0.08f,0.12f,1.0f});
    ImGui::BeginChild("##gscourt", {right_w, avail_h}, true);

    ImGui::TextDisabled("Court Diagram");
    ImGui::TextDisabled("Arrow = selected option   Circle = attacker position");
    ImGui::Spacing();

    ImVec2 court_pos = ImGui::GetCursorScreenPos();
    float  court_w   = ImGui::GetContentRegionAvail().x;
    float  court_h   = ImGui::GetContentRegionAvail().y - 4.0f;
    ImDrawList* dl   = ImGui::GetWindowDrawList();

    draw_court_diagram(dl, court_pos, court_w, court_h, sit, gs.option_sel);

    ImGui::Dummy({court_w, court_h});

    ImGui::EndChild(); // gscourt
    ImGui::PopStyleColor();
}

// ══════════════════════════════════════════════════════════════════════════════
// COMPOSITE: Tabbed results pane
// ══════════════════════════════════════════════════════════════════════════════
static void draw_results_pane(const FullAnalysisResult& ar, Position pos,
                              const std::vector<SessionRecord>& history,
                              const UserProfile& profile,
                              View3DState& v3d,
                              ScenarioState& sc_state,
                              GameSenseState& gs_state,
                              const std::vector<std::vector<Point3D>>& pose_seq,
                              const std::string& coaching_text,
                              ReferenceState& ref_state,
                              std::vector<ReferenceMotion>& builtins) {
    // Header strip
    ImDrawList* hdr_dl = ImGui::GetWindowDrawList();
    ImVec2 hdr_p = ImGui::GetCursorScreenPos();
    float  hdr_w = ImGui::GetContentRegionAvail().x;
    hdr_dl->AddRectFilled(hdr_p, {hdr_p.x + hdr_w, hdr_p.y + 22.0f},
                          IM_COL32(50, 18, 6, 200), 4.0f);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f);
    ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "  Analysis Results");
    ImGui::SameLine(0, 10);
    if (pos != Position::UNSET)
        ImGui::TextDisabled("— %s", position_name(pos));
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::BeginTabBar("##results_tabs")) {
        if (ImGui::BeginTabItem("Profile")) {
            ImGui::Spacing();
            draw_profile_card(profile, pos);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Technique")) {
            draw_technique_tab(ar);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Scenario")) {
            draw_scenario_tab(sc_state, ar, pose_seq, pos, ref_state, builtins);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Game Sense")) {
            draw_game_sense_tab(gs_state, pos);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Training Plan")) {
            draw_training_tab(ar);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Performance")) {
            draw_performance_tab(ar, pos);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Injury Risk")) {
            draw_injury_tab(ar);
            ImGui::EndTabItem();
        }
        {
            const char* move_label = (pos == Position::SETTER)   ? "Jump Sets"
                                   : (pos == Position::LIBERO)   ? "Movement"
                                                                  : "Jump Analysis";
            if (ImGui::BeginTabItem(move_label)) {
                draw_movement_tab(ar, pos);
                ImGui::EndTabItem();
            }
        }
        if (ImGui::BeginTabItem("3D View")) {
            draw_3d_tab(v3d, ar, pose_seq, pos, ref_state, builtins);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Coaching")) {
            ImGui::Spacing();
            section_header("Coaching Feedback");
            if (coaching_text.empty() || !ar.valid) {
                ImGui::TextDisabled("Run analysis to receive coaching feedback.");
            } else {
                ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
                ImGui::TextWrapped("%s", coaching_text.c_str());
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::TextDisabled("Based on %d frames of pose data  |  Position: %s",
                    (int)pose_seq.size(), position_name(pos));
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("History")) {
            draw_history_tab(history);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}
