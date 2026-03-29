#pragma once
/*
 * reference_poses.h — Pre-baked reference motion sequences + user-clip state.
 *
 * All functions are static (header-only TU).
 * Compact 15-joint frame → expanded to full 33-joint MediaPipe format.
 */

#include "data_types.h"
#include <array>
#include <string>
#include <vector>

// Avoid pulling in windows.h / GLFW / ImGui here.
// Provide GLuint only when the OpenGL headers have not already done so.
// <GL/gl.h> sets __gl_h_ (MSVC/MinGW) or GL_VERSION_1_0 as its include guard.
#if !defined(__gl_h_) && !defined(GL_VERSION_1_0)
typedef unsigned int GLuint;
#endif

// OpenCV forward — include full header because RefVideoState stores cv::Mat etc.
#include <opencv2/opencv.hpp>

// ── Compact frame type ─────────────────────────────────────────────────────────
// 15 joints × 3 floats (x, y, z) = 45 floats per keyframe.
// Compact joint order:
//   0=nose, 1=L_shoulder, 2=R_shoulder, 3=L_elbow,  4=R_elbow,
//   5=L_wrist, 6=R_wrist, 7=L_hip,  8=R_hip,
//   9=L_knee, 10=R_knee, 11=L_ankle, 12=R_ankle,
//   13=L_heel, 14=R_heel
using CompactFrame = std::array<float, 45>;

// ── expand_compact ─────────────────────────────────────────────────────────────
// Maps the 15 compact joints to the appropriate MediaPipe indices and fills the
// remaining 18 landmarks with plausible derived positions.
static std::vector<Point3D> expand_compact(const CompactFrame& c)
{
    std::vector<Point3D> pts(33, {0.5f, 0.5f, 0.0f});

    // Compact index → MediaPipe landmark index
    static const int IDX[15] = {0, 11, 12, 13, 14, 15, 16, 23, 24, 25, 26, 27, 28, 29, 30};
    for (int i = 0; i < 15; i++)
        pts[IDX[i]] = { c[i*3], c[i*3+1], c[i*3+2] };

    // Face landmarks 1-10: cluster around nose
    for (int i = 1; i <= 10; i++)
        pts[i] = { pts[0].x + (i % 3 - 1) * 0.02f,
                   pts[0].y + (i / 3)      * 0.025f - 0.01f,
                   pts[0].z };

    // Hand extras 17-22: near wrists
    for (int i = 17; i <= 19; i++) pts[i] = pts[15]; // near L_wrist
    for (int i = 20; i <= 22; i++) pts[i] = pts[16]; // near R_wrist

    // Foot index 31-32: near heels
    pts[31] = pts[29];
    pts[32] = pts[30];

    return pts;
}

// ── build_sequence ─────────────────────────────────────────────────────────────
// Interpolates between compact keyframes and returns a full frame sequence.
static std::vector<std::vector<Point3D>> build_sequence(
    const std::vector<CompactFrame>& keyframes,
    int frames_per_key = 8)
{
    std::vector<std::vector<Point3D>> seq;
    if (keyframes.empty()) return seq;

    for (int ki = 0; ki + 1 < (int)keyframes.size(); ki++) {
        auto A = expand_compact(keyframes[ki]);
        auto B = expand_compact(keyframes[ki + 1]);
        for (int fi = 0; fi < frames_per_key; fi++) {
            float t = (float)fi / (float)frames_per_key;
            std::vector<Point3D> frame(33);
            for (int j = 0; j < 33; j++)
                frame[j] = { A[j].x + t * (B[j].x - A[j].x),
                              A[j].y + t * (B[j].y - A[j].y),
                              A[j].z + t * (B[j].z - A[j].z) };
            seq.push_back(frame);
        }
    }
    seq.push_back(expand_compact(keyframes.back()));
    return seq;
}

// ── ReferenceMotion ────────────────────────────────────────────────────────────
struct ReferenceMotion {
    const char* name;
    const char* player_style;   // e.g. "Wilfredo León style"
    const char* description;
    PlayType    play_type;
    std::vector<std::vector<Point3D>> frames;
};

// ── get_builtin_motions ────────────────────────────────────────────────────────
// Returns the four pre-baked reference motion sequences.
// Defined as a function (not a static variable) to avoid static-init-order issues.
//
// Coordinate convention:
//   x: 0=left edge → 1=right edge (camera view)
//   y: 0=top        → 1=bottom     (screen)
//   z: negative = forward (toward camera)
//
// Standing-neutral reference:
//   nose (0):        0.50, 0.15, -0.05
//   L_shoulder (11): 0.43, 0.28,  0.00   R_shoulder (12): 0.57, 0.28, 0.00
//   L_elbow (13):    0.40, 0.40,  0.03   R_elbow (14):    0.60, 0.40, 0.03
//   L_wrist (15):    0.38, 0.52,  0.05   R_wrist (16):    0.62, 0.52, 0.05
//   L_hip (23):      0.45, 0.55,  0.00   R_hip (24):      0.55, 0.55, 0.00
//   L_knee (25):     0.44, 0.68,  0.02   R_knee (26):     0.56, 0.68, 0.02
//   L_ankle (27):    0.43, 0.83,  0.04   R_ankle (28):    0.57, 0.83, 0.04
//   L_heel (29):     0.43, 0.85,  0.05   R_heel (30):     0.57, 0.85, 0.05
//
// CompactFrame layout (each row = one joint, 3 floats = x,y,z):
//   [nose][L_sho][R_sho][L_elb][R_elb][L_wri][R_wri]
//   [L_hip][R_hip][L_kne][R_kne][L_ank][R_ank][L_hee][R_hee]
static std::vector<ReferenceMotion> get_builtin_motions()
{
    std::vector<ReferenceMotion> motions;

    // ──────────────────────────────────────────────────────────────────────────
    // 1. ATTACK APPROACH SPIKE  (right-handed outside hitter, 8 keyframes)
    // ──────────────────────────────────────────────────────────────────────────
    {
        // Neutral standing (start / end)
        static const CompactFrame NEUTRAL = {
            // nose
            0.50f, 0.15f, -0.05f,
            // L_shoulder, R_shoulder
            0.43f, 0.28f,  0.00f,   0.57f, 0.28f,  0.00f,
            // L_elbow, R_elbow
            0.40f, 0.40f,  0.03f,   0.60f, 0.40f,  0.03f,
            // L_wrist, R_wrist
            0.38f, 0.52f,  0.05f,   0.62f, 0.52f,  0.05f,
            // L_hip, R_hip
            0.45f, 0.55f,  0.00f,   0.55f, 0.55f,  0.00f,
            // L_knee, R_knee
            0.44f, 0.68f,  0.02f,   0.56f, 0.68f,  0.02f,
            // L_ankle, R_ankle
            0.43f, 0.83f,  0.04f,   0.57f, 0.83f,  0.04f,
            // L_heel, R_heel
            0.43f, 0.85f,  0.05f,   0.57f, 0.85f,  0.05f
        };

        // Frame 0: running approach, arms at sides slightly back
        static const CompactFrame F0 = {
            0.50f, 0.16f, -0.04f,
            0.43f, 0.29f,  0.00f,   0.57f, 0.29f,  0.00f,
            0.38f, 0.42f,  0.06f,   0.62f, 0.38f, -0.02f,
            0.34f, 0.54f,  0.10f,   0.65f, 0.48f, -0.05f,
            0.45f, 0.57f,  0.00f,   0.55f, 0.57f,  0.00f,
            0.42f, 0.69f,  0.02f,   0.56f, 0.65f,  0.01f,
            0.40f, 0.82f,  0.04f,   0.57f, 0.80f,  0.03f,
            0.40f, 0.84f,  0.05f,   0.57f, 0.82f,  0.04f
        };

        // Frame 1: penultimate step — hips low, very wide stance, arms far back
        static const CompactFrame F1 = {
            0.50f, 0.18f, -0.03f,
            0.42f, 0.31f,  0.01f,   0.58f, 0.31f,  0.01f,
            0.30f, 0.44f,  0.09f,   0.70f, 0.44f,  0.09f,
            0.26f, 0.54f,  0.14f,   0.74f, 0.54f,  0.14f,
            0.44f, 0.60f,  0.00f,   0.56f, 0.60f,  0.00f,
            0.38f, 0.70f,  0.03f,   0.60f, 0.70f,  0.03f,
            0.30f, 0.86f,  0.04f,   0.70f, 0.86f,  0.04f,
            0.30f, 0.88f,  0.05f,   0.70f, 0.88f,  0.05f
        };

        // Frame 2: last step, arms beginning upswing
        static const CompactFrame F2 = {
            0.50f, 0.17f, -0.04f,
            0.43f, 0.30f,  0.00f,   0.57f, 0.30f,  0.00f,
            0.35f, 0.36f,  0.04f,   0.64f, 0.36f,  0.04f,
            0.31f, 0.26f,  0.03f,   0.68f, 0.26f,  0.03f,
            0.45f, 0.58f,  0.00f,   0.55f, 0.58f,  0.00f,
            0.42f, 0.72f,  0.02f,   0.56f, 0.68f,  0.02f,
            0.34f, 0.85f,  0.04f,   0.62f, 0.84f,  0.04f,
            0.34f, 0.87f,  0.05f,   0.62f, 0.86f,  0.05f
        };

        // Frame 3: takeoff — arms fully overhead, knees extending
        static const CompactFrame F3 = {
            0.50f, 0.13f, -0.06f,
            0.44f, 0.24f, -0.02f,   0.56f, 0.24f, -0.02f,
            0.40f, 0.16f, -0.04f,   0.60f, 0.16f, -0.04f,
            0.39f, 0.08f, -0.06f,   0.61f, 0.08f, -0.06f,
            0.45f, 0.52f, -0.01f,   0.55f, 0.52f, -0.01f,
            0.44f, 0.65f,  0.01f,   0.56f, 0.62f,  0.01f,
            0.43f, 0.78f,  0.03f,   0.57f, 0.76f,  0.03f,
            0.43f, 0.80f,  0.04f,   0.57f, 0.78f,  0.04f
        };

        // Frame 4: ascending — right arm continuing up, left arm counterbalancing
        static const CompactFrame F4 = {
            0.50f, 0.11f, -0.07f,
            0.44f, 0.22f, -0.03f,   0.57f, 0.22f, -0.03f,
            0.42f, 0.14f, -0.05f,   0.63f, 0.13f, -0.06f,
            0.41f, 0.06f, -0.07f,   0.70f, 0.02f, -0.08f,
            0.45f, 0.50f, -0.01f,   0.55f, 0.50f, -0.01f,
            0.44f, 0.62f,  0.01f,   0.56f, 0.60f,  0.01f,
            0.43f, 0.75f,  0.03f,   0.57f, 0.73f,  0.03f,
            0.43f, 0.77f,  0.04f,   0.57f, 0.75f,  0.04f
        };

        // Frame 5: PEAK + contact — R_wrist fully extended high, left arm pulls back
        static const CompactFrame F5 = {
            0.50f, 0.10f, -0.07f,
            0.44f, 0.22f, -0.03f,   0.57f, 0.21f, -0.04f,
            0.43f, 0.16f, -0.05f,   0.66f, 0.12f, -0.07f,
            0.42f, 0.09f, -0.06f,   0.72f,-0.05f, -0.10f,
            0.45f, 0.49f, -0.01f,   0.55f, 0.49f, -0.01f,
            0.44f, 0.61f,  0.01f,   0.56f, 0.59f,  0.01f,
            0.43f, 0.75f,  0.03f,   0.57f, 0.73f,  0.03f,
            0.43f, 0.77f,  0.04f,   0.57f, 0.75f,  0.04f
        };

        // Frame 6: follow-through — R arm swinging down, body rotating
        static const CompactFrame F6 = {
            0.50f, 0.13f, -0.05f,
            0.44f, 0.26f, -0.01f,   0.56f, 0.26f, -0.01f,
            0.42f, 0.32f,  0.02f,   0.62f, 0.28f, -0.01f,
            0.40f, 0.44f,  0.05f,   0.66f, 0.38f,  0.02f,
            0.45f, 0.55f,  0.00f,   0.55f, 0.55f,  0.00f,
            0.43f, 0.66f,  0.02f,   0.57f, 0.66f,  0.02f,
            0.43f, 0.80f,  0.04f,   0.57f, 0.80f,  0.04f,
            0.43f, 0.82f,  0.05f,   0.57f, 0.82f,  0.05f
        };

        // Frame 7: landing — deep knee bend, controlled squat
        static const CompactFrame F7 = {
            0.50f, 0.20f, -0.03f,
            0.43f, 0.33f,  0.01f,   0.57f, 0.33f,  0.01f,
            0.40f, 0.44f,  0.04f,   0.60f, 0.44f,  0.04f,
            0.38f, 0.55f,  0.06f,   0.62f, 0.55f,  0.06f,
            0.44f, 0.62f,  0.01f,   0.56f, 0.62f,  0.01f,
            0.41f, 0.73f,  0.03f,   0.57f, 0.73f,  0.03f,
            0.40f, 0.85f,  0.05f,   0.58f, 0.85f,  0.05f,
            0.40f, 0.87f,  0.06f,   0.58f, 0.87f,  0.06f
        };

        std::vector<CompactFrame> kf = { F0, F1, F2, F3, F4, F5, F6, F7, NEUTRAL };
        ReferenceMotion m;
        m.name         = "Attack Approach Spike";
        m.player_style = "Wilfredo León style";
        m.description  = "Right-handed OH 4-step approach, penultimate-step arm load, "
                          "explosive takeoff, full-extension spike, and controlled landing.";
        m.play_type    = PlayType::ATTACK_APPROACH;
        m.frames       = build_sequence(kf, 8);
        motions.push_back(std::move(m));
    }

    // ──────────────────────────────────────────────────────────────────────────
    // 2. BLOCK JUMP  (middle blocker, 6 keyframes)
    // ──────────────────────────────────────────────────────────────────────────
    {
        // Frame 0: ready at net, hands at net height, low stance
        static const CompactFrame B0 = {
            0.50f, 0.16f, -0.10f,
            0.43f, 0.28f,  0.00f,   0.57f, 0.28f,  0.00f,
            0.40f, 0.28f, -0.08f,   0.60f, 0.28f, -0.08f,
            0.38f, 0.30f, -0.12f,   0.62f, 0.30f, -0.12f,
            0.45f, 0.58f,  0.00f,   0.55f, 0.58f,  0.00f,
            0.42f, 0.70f,  0.02f,   0.58f, 0.70f,  0.02f,
            0.41f, 0.84f,  0.04f,   0.59f, 0.84f,  0.04f,
            0.41f, 0.86f,  0.05f,   0.59f, 0.86f,  0.05f
        };

        // Frame 1: pre-jump squat — hips lower, knees bent
        static const CompactFrame B1 = {
            0.50f, 0.19f, -0.08f,
            0.43f, 0.31f,  0.01f,   0.57f, 0.31f,  0.01f,
            0.40f, 0.36f,  0.03f,   0.60f, 0.36f,  0.03f,
            0.38f, 0.48f,  0.06f,   0.62f, 0.48f,  0.06f,
            0.45f, 0.62f,  0.01f,   0.55f, 0.62f,  0.01f,
            0.41f, 0.74f,  0.03f,   0.59f, 0.74f,  0.03f,
            0.41f, 0.85f,  0.04f,   0.59f, 0.85f,  0.04f,
            0.41f, 0.87f,  0.05f,   0.59f, 0.87f,  0.05f
        };

        // Frame 2: takeoff explosion — arms starting to rise
        static const CompactFrame B2 = {
            0.50f, 0.14f, -0.08f,
            0.43f, 0.26f, -0.01f,   0.57f, 0.26f, -0.01f,
            0.40f, 0.20f, -0.05f,   0.60f, 0.20f, -0.05f,
            0.38f, 0.14f, -0.08f,   0.62f, 0.14f, -0.08f,
            0.45f, 0.54f,  0.00f,   0.55f, 0.54f,  0.00f,
            0.44f, 0.66f,  0.01f,   0.56f, 0.64f,  0.01f,
            0.43f, 0.80f,  0.03f,   0.57f, 0.78f,  0.03f,
            0.43f, 0.82f,  0.04f,   0.57f, 0.80f,  0.04f
        };

        // Frame 3: arms penetrating over net — wrists pushed forward
        static const CompactFrame B3 = {
            0.50f, 0.11f, -0.12f,
            0.43f, 0.22f, -0.06f,   0.57f, 0.22f, -0.06f,
            0.40f, 0.14f, -0.14f,   0.60f, 0.14f, -0.14f,
            0.38f, 0.10f, -0.20f,   0.62f, 0.10f, -0.20f,
            0.45f, 0.50f, -0.01f,   0.55f, 0.50f, -0.01f,
            0.44f, 0.62f,  0.01f,   0.56f, 0.60f,  0.01f,
            0.43f, 0.76f,  0.03f,   0.57f, 0.74f,  0.03f,
            0.43f, 0.78f,  0.04f,   0.57f, 0.76f,  0.04f
        };

        // Frame 4: peak — both wrists fully extended, angled down over net
        static const CompactFrame B4 = {
            0.50f, 0.10f, -0.14f,
            0.43f, 0.20f, -0.08f,   0.57f, 0.20f, -0.08f,
            0.40f, 0.12f, -0.18f,   0.60f, 0.12f, -0.18f,
            0.38f, 0.02f, -0.25f,   0.62f, 0.02f, -0.25f,
            0.45f, 0.48f, -0.01f,   0.55f, 0.48f, -0.01f,
            0.44f, 0.60f,  0.01f,   0.56f, 0.58f,  0.01f,
            0.43f, 0.74f,  0.03f,   0.57f, 0.72f,  0.03f,
            0.43f, 0.76f,  0.04f,   0.57f, 0.74f,  0.04f
        };

        // Frame 5: landing — soft knees, return to ready
        static const CompactFrame B5 = {
            0.50f, 0.18f, -0.06f,
            0.43f, 0.30f,  0.00f,   0.57f, 0.30f,  0.00f,
            0.40f, 0.36f,  0.02f,   0.60f, 0.36f,  0.02f,
            0.38f, 0.48f,  0.05f,   0.62f, 0.48f,  0.05f,
            0.45f, 0.60f,  0.00f,   0.55f, 0.60f,  0.00f,
            0.42f, 0.72f,  0.02f,   0.58f, 0.72f,  0.02f,
            0.41f, 0.84f,  0.04f,   0.59f, 0.84f,  0.04f,
            0.41f, 0.86f,  0.05f,   0.59f, 0.86f,  0.05f
        };

        std::vector<CompactFrame> kf = { B0, B1, B2, B3, B4, B5 };
        ReferenceMotion m;
        m.name         = "Block Jump";
        m.player_style = "Bartosz Kurek style";
        m.description  = "MB block: ready stance at net, read-and-react squat, "
                          "explosive jump, arm penetration over the net, peak extension, "
                          "and soft-knee landing.";
        m.play_type    = PlayType::BLOCK_READ;
        m.frames       = build_sequence(kf, 8);
        motions.push_back(std::move(m));
    }

    // ──────────────────────────────────────────────────────────────────────────
    // 3. GROUND SET  (setter, 6 keyframes)
    // ──────────────────────────────────────────────────────────────────────────
    {
        // Frame 0: moving under ball, feet shoulder-width
        static const CompactFrame S0 = {
            0.50f, 0.16f, -0.05f,
            0.43f, 0.29f,  0.00f,   0.57f, 0.29f,  0.00f,
            0.40f, 0.40f,  0.03f,   0.60f, 0.40f,  0.03f,
            0.38f, 0.52f,  0.05f,   0.62f, 0.52f,  0.05f,
            0.45f, 0.56f,  0.00f,   0.55f, 0.56f,  0.00f,
            0.43f, 0.68f,  0.02f,   0.57f, 0.68f,  0.02f,
            0.42f, 0.82f,  0.04f,   0.58f, 0.82f,  0.04f,
            0.42f, 0.84f,  0.05f,   0.58f, 0.84f,  0.05f
        };

        // Frame 1: arriving — elbows rising to cheekbone level, knees bending
        static const CompactFrame S1 = {
            0.50f, 0.15f, -0.05f,
            0.43f, 0.27f,  0.00f,   0.57f, 0.27f,  0.00f,
            0.40f, 0.22f, -0.02f,   0.60f, 0.22f, -0.02f,
            0.38f, 0.18f, -0.03f,   0.62f, 0.18f, -0.03f,
            0.45f, 0.58f,  0.00f,   0.55f, 0.58f,  0.00f,
            0.42f, 0.70f,  0.02f,   0.58f, 0.70f,  0.02f,
            0.42f, 0.83f,  0.04f,   0.58f, 0.83f,  0.04f,
            0.42f, 0.85f,  0.05f,   0.58f, 0.85f,  0.05f
        };

        // Frame 2: SET POSITION — elbows at cheekbone, wrists above forehead forming "window"
        static const CompactFrame S2 = {
            0.50f, 0.15f, -0.05f,
            0.43f, 0.26f, -0.01f,   0.57f, 0.26f, -0.01f,
            0.40f, 0.20f, -0.04f,   0.60f, 0.20f, -0.04f,
            0.38f, 0.12f, -0.06f,   0.62f, 0.12f, -0.06f,
            0.45f, 0.58f,  0.00f,   0.55f, 0.58f,  0.00f,
            0.42f, 0.70f,  0.02f,   0.58f, 0.70f,  0.02f,
            0.42f, 0.83f,  0.04f,   0.58f, 0.83f,  0.04f,
            0.42f, 0.85f,  0.05f,   0.58f, 0.85f,  0.05f
        };

        // Frame 3: contact + push — legs extending, wrists higher, slight forward lean
        static const CompactFrame S3 = {
            0.50f, 0.14f, -0.06f,
            0.43f, 0.25f, -0.02f,   0.57f, 0.25f, -0.02f,
            0.40f, 0.18f, -0.05f,   0.60f, 0.18f, -0.05f,
            0.38f, 0.08f, -0.07f,   0.62f, 0.08f, -0.07f,
            0.45f, 0.56f,  0.00f,   0.55f, 0.56f,  0.00f,
            0.43f, 0.68f,  0.02f,   0.57f, 0.68f,  0.02f,
            0.43f, 0.82f,  0.04f,   0.57f, 0.82f,  0.04f,
            0.43f, 0.84f,  0.05f,   0.57f, 0.84f,  0.05f
        };

        // Frame 4: follow-through — arms extending upward, body rising
        static const CompactFrame S4 = {
            0.50f, 0.13f, -0.06f,
            0.43f, 0.25f, -0.02f,   0.57f, 0.25f, -0.02f,
            0.40f, 0.17f, -0.05f,   0.60f, 0.17f, -0.05f,
            0.38f, 0.05f, -0.07f,   0.62f, 0.05f, -0.07f,
            0.45f, 0.54f,  0.00f,   0.55f, 0.54f,  0.00f,
            0.43f, 0.67f,  0.02f,   0.57f, 0.67f,  0.02f,
            0.43f, 0.82f,  0.04f,   0.57f, 0.82f,  0.04f,
            0.43f, 0.84f,  0.05f,   0.57f, 0.84f,  0.05f
        };

        // Frame 5: recovery — return to neutral
        static const CompactFrame S5 = {
            0.50f, 0.15f, -0.05f,
            0.43f, 0.28f,  0.00f,   0.57f, 0.28f,  0.00f,
            0.40f, 0.40f,  0.03f,   0.60f, 0.40f,  0.03f,
            0.38f, 0.52f,  0.05f,   0.62f, 0.52f,  0.05f,
            0.45f, 0.55f,  0.00f,   0.55f, 0.55f,  0.00f,
            0.44f, 0.68f,  0.02f,   0.56f, 0.68f,  0.02f,
            0.43f, 0.83f,  0.04f,   0.57f, 0.83f,  0.04f,
            0.43f, 0.85f,  0.05f,   0.57f, 0.85f,  0.05f
        };

        std::vector<CompactFrame> kf = { S0, S1, S2, S3, S4, S5 };
        ReferenceMotion m;
        m.name         = "Ground Set";
        m.player_style = "Micah Christenson style";
        m.description  = "Setter ground set: move under ball, form the hand window above the "
                          "forehead, push through with leg drive, and follow through upward.";
        m.play_type    = PlayType::SET_QUICK;
        m.frames       = build_sequence(kf, 8);
        motions.push_back(std::move(m));
    }

    // ──────────────────────────────────────────────────────────────────────────
    // 4. SERVE RECEIVE  (libero, 5 keyframes)
    // ──────────────────────────────────────────────────────────────────────────
    {
        // Frame 0: ready position — wide stance, low COG, arms forward and down
        static const CompactFrame R0 = {
            0.50f, 0.17f, -0.04f,
            0.43f, 0.30f,  0.01f,   0.57f, 0.30f,  0.01f,
            0.42f, 0.44f,  0.04f,   0.58f, 0.44f,  0.04f,
            0.41f, 0.58f,  0.08f,   0.59f, 0.58f,  0.08f,
            0.44f, 0.62f,  0.01f,   0.56f, 0.62f,  0.01f,
            0.38f, 0.72f,  0.03f,   0.62f, 0.72f,  0.03f,
            0.32f, 0.84f,  0.05f,   0.68f, 0.84f,  0.05f,
            0.32f, 0.86f,  0.06f,   0.68f, 0.86f,  0.06f
        };

        // Frame 1: reading incoming ball — weight forward, knees more bent
        static const CompactFrame R1 = {
            0.50f, 0.18f, -0.06f,
            0.43f, 0.32f,  0.02f,   0.57f, 0.32f,  0.02f,
            0.42f, 0.46f,  0.05f,   0.58f, 0.46f,  0.05f,
            0.40f, 0.60f,  0.09f,   0.60f, 0.60f,  0.09f,
            0.44f, 0.64f,  0.02f,   0.56f, 0.64f,  0.02f,
            0.36f, 0.74f,  0.04f,   0.64f, 0.74f,  0.04f,
            0.31f, 0.84f,  0.05f,   0.69f, 0.84f,  0.05f,
            0.31f, 0.86f,  0.06f,   0.69f, 0.86f,  0.06f
        };

        // Frame 2: platform contact — arms flat together at ~45 deg, deep knee bend
        static const CompactFrame R2 = {
            0.50f, 0.22f, -0.02f,
            0.43f, 0.34f,  0.03f,   0.57f, 0.34f,  0.03f,
            0.44f, 0.50f,  0.05f,   0.56f, 0.50f,  0.05f,
            0.45f, 0.70f,  0.06f,   0.55f, 0.70f,  0.06f,
            0.44f, 0.66f,  0.02f,   0.56f, 0.66f,  0.02f,
            0.38f, 0.74f,  0.04f,   0.62f, 0.74f,  0.04f,
            0.32f, 0.84f,  0.05f,   0.68f, 0.84f,  0.05f,
            0.32f, 0.86f,  0.06f,   0.68f, 0.86f,  0.06f
        };

        // Frame 3: follow-through — body drives through ball, arms swing up
        static const CompactFrame R3 = {
            0.50f, 0.18f, -0.05f,
            0.43f, 0.30f,  0.01f,   0.57f, 0.30f,  0.01f,
            0.42f, 0.40f,  0.02f,   0.58f, 0.40f,  0.02f,
            0.41f, 0.55f,  0.04f,   0.59f, 0.55f,  0.04f,
            0.44f, 0.60f,  0.01f,   0.56f, 0.60f,  0.01f,
            0.40f, 0.70f,  0.03f,   0.60f, 0.70f,  0.03f,
            0.34f, 0.83f,  0.05f,   0.66f, 0.83f,  0.05f,
            0.34f, 0.85f,  0.06f,   0.66f, 0.85f,  0.06f
        };

        // Frame 4: recovery — stand up, return to ready
        static const CompactFrame R4 = {
            0.50f, 0.16f, -0.04f,
            0.43f, 0.29f,  0.00f,   0.57f, 0.29f,  0.00f,
            0.41f, 0.42f,  0.03f,   0.59f, 0.42f,  0.03f,
            0.40f, 0.56f,  0.06f,   0.60f, 0.56f,  0.06f,
            0.44f, 0.62f,  0.01f,   0.56f, 0.62f,  0.01f,
            0.38f, 0.72f,  0.03f,   0.62f, 0.72f,  0.03f,
            0.32f, 0.84f,  0.05f,   0.68f, 0.84f,  0.05f,
            0.32f, 0.86f,  0.06f,   0.68f, 0.86f,  0.06f
        };

        std::vector<CompactFrame> kf = { R0, R1, R2, R3, R4 };
        ReferenceMotion m;
        m.name         = "Serve Receive (Libero)";
        m.player_style = "Jenia Grebennikov style";
        m.description  = "Libero serve receive: wide-stance ready position, read-and-load, "
                          "flat platform contact with deeply bent knees, body-drive follow-through, "
                          "and recovery to ready.";
        m.play_type    = PlayType::SERVE_RECEIVE;
        m.frames       = build_sequence(kf, 8);
        motions.push_back(std::move(m));
    }

    return motions;
}

// ── RefVideoState ──────────────────────────────────────────────────────────────
struct RefVideoState {
    cv::VideoCapture cap;
    cv::Mat          current_frame;
    std::vector<std::vector<Point3D>> poses;   // extracted pose sequence
    std::string      path;
    bool             loaded        = false;
    int              total_frames  = 0;
    double           fps           = 30.0;
    GLuint           texture       = 0;        // uploaded preview frame texture
    std::string      display_name;
};

// ── RefSource ──────────────────────────────────────────────────────────────────
enum class RefSource { NONE, BUILTIN, USER_CLIP };

// ── ReferenceState ─────────────────────────────────────────────────────────────
struct ReferenceState {
    RefSource     source       = RefSource::NONE;
    int           builtin_sel  = 0;
    RefVideoState user_vid;
    char          path_buf[512] = {};

    // Human-readable name of the currently active reference (empty if none).
    std::string active_name(const std::vector<ReferenceMotion>& builtins) const {
        if (source == RefSource::BUILTIN &&
            builtin_sel < (int)builtins.size())
            return builtins[builtin_sel].name;
        if (source == RefSource::USER_CLIP && user_vid.loaded)
            return user_vid.display_name;
        return {};
    }
};

// ── get_ref_poses ──────────────────────────────────────────────────────────────
// Returns a pointer to the active reference pose sequence, or nullptr if none.
// The caller must keep 'builtins' alive for the lifetime of the returned pointer.
static const std::vector<std::vector<Point3D>>* get_ref_poses(
    const ReferenceState& rs,
    const std::vector<ReferenceMotion>& builtins)
{
    if (rs.source == RefSource::BUILTIN &&
        rs.builtin_sel < (int)builtins.size())
        return &builtins[rs.builtin_sel].frames;
    if (rs.source == RefSource::USER_CLIP && rs.user_vid.loaded)
        return &rs.user_vid.poses;
    return nullptr;
}
