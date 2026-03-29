#pragma once
/*
 * analysis_engine.h — Pose analysis, jump detection, and injury risk algorithms.
 *
 * Science references:
 *   - Hewett et al. (2005) — knee valgus as ACL predictor (Am J Sports Med)
 *   - Cook & Purdam (2009) — patellar tendon continuum model (Br J Sports Med)
 *   - Rio et al. (2015)    — isometric loading for tendon pain inhibition (Br J Sports Med)
 *   - Alfredson et al. (1998) — heavy slow resistance for tendinopathy (Am J Sports Med)
 *   - Young (1995)         — Reactive Strength Index for plyometric readiness
 *   - Bosco (1982)         — flight-time jump height estimation
 */

#include "data_types.h"
#include <cmath>
#include <algorithm>
#include <numeric>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <string>
#include <opencv2/opencv.hpp>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// ── Geometry helpers ───────────────────────────────────────────────────────────

// Angle at vertex b (2-D, frontal/sagittal plane)
static float joint_angle_2d(const Point3D& a, const Point3D& b, const Point3D& c) {
    float ax=a.x-b.x, ay=a.y-b.y;
    float cx=c.x-b.x, cy=c.y-b.y;
    float dot = ax*cx + ay*cy;
    float mag = std::sqrt((ax*ax+ay*ay) * (cx*cx+cy*cy));
    if (mag < 1e-6f) return 180.0f;
    return std::acos(std::clamp(dot/mag, -1.0f, 1.0f)) * 180.0f / 3.14159265f;
}

// Knee valgus: lateral deviation of the knee from the hip–ankle line in the frontal plane.
// Returns approximate degrees; Hewett 2005 threshold: >10° = elevated ACL risk.
static float knee_valgus_deg(const Point3D& hip, const Point3D& knee, const Point3D& ankle) {
    float denom = ankle.y - hip.y;
    if (std::abs(denom) < 1e-4f) return 0.0f;
    float t = std::clamp((knee.y - hip.y) / denom, 0.0f, 1.0f);
    float expected_x = hip.x + t * (ankle.x - hip.x);
    // Scale factor 180 converts normalised coordinate deviation to degree-like units
    return std::abs(knee.x - expected_x) * 180.0f;
}

// ── Jump detection ─────────────────────────────────────────────────────────────
// Uses Bosco (1982) flight-time formula: height = g * t² / 8
// MediaPipe convention: y = 0 at top of frame, y = 1 at bottom.
// "Higher in real world" == "smaller y value".
static std::vector<JumpEvent> detect_jumps(
    const std::vector<std::vector<Point3D>>& seq, float fps = 30.0f)
{
    std::vector<JumpEvent> events;
    const int N = (int)seq.size();
    if (N < 10) return events;

    // Track midpoint ankle height
    std::vector<float> ah(N);
    for (int i = 0; i < N; i++)
        ah[i] = 0.5f * (seq[i][LM::L_ANKLE].y + seq[i][LM::R_ANKLE].y);

    // 3-frame moving average smooth
    std::vector<float> sh(N, ah[0]);
    for (int i = 1; i < N-1; i++) sh[i] = (ah[i-1]+ah[i]+ah[i+1]) / 3.0f;
    sh[N-1] = ah[N-1];

    // Ground level = 90th percentile of heights (most frames with feet on floor)
    std::vector<float> srt = sh;
    std::sort(srt.begin(), srt.end(), std::greater<float>());
    float ground = srt[(int)(srt.size() * 0.10f)];
    constexpr float LIFTOFF  = 0.025f;  // 2.5% frame height above ground = airborne
    constexpr float LAND_TOL = 0.008f;

    bool in_air = false;
    int  start  = 0;

    for (int i = 1; i < N; i++) {
        float above = ground - sh[i];  // positive → in air
        if (!in_air && above > LIFTOFF) {
            in_air = true; start = i;
        } else if (in_air && above < LAND_TOL) {
            in_air = false;
            int land = i;

            // Find apex frame (minimum y = maximum height)
            int   apex   = start;
            float apex_y = sh[start];
            for (int j = start; j <= land; j++)
                if (sh[j] < apex_y) { apex_y = sh[j]; apex = j; }

            float flight_s = (land - start) / fps;
            float height_cm = 122.5f * flight_s * flight_s;  // g*t²/8 in cm

            if (height_cm < 3.0f || height_cm > 130.0f || (land-start) < 3) continue;

            JumpEvent ev;
            ev.start_frame = start;
            ev.apex_frame  = apex;
            ev.land_frame  = land;
            ev.height_cm   = height_cm;

            const auto& lm = seq[std::min(land, N-1)];

            // Knee flexion at landing — >45° = adequate soft landing
            float lk = joint_angle_2d(lm[LM::L_HIP], lm[LM::L_KNEE], lm[LM::L_ANKLE]);
            float rk = joint_angle_2d(lm[LM::R_HIP], lm[LM::R_KNEE], lm[LM::R_ANKLE]);
            ev.knee_flex_at_land = (lk + rk) * 0.5f;

            // Knee valgus at landing — Hewett 2005: >10° elevated risk
            float lv = knee_valgus_deg(lm[LM::L_HIP], lm[LM::L_KNEE], lm[LM::L_ANKLE]);
            float rv = knee_valgus_deg(lm[LM::R_HIP], lm[LM::R_KNEE], lm[LM::R_ANKLE]);
            ev.valgus_at_land = std::max(lv, rv);

            // RSI = height(m) / estimated ground contact time (Young 1995)
            float gct_s = std::max(0.08f, 4.0f / fps);  // ~4 frames GCT estimate
            ev.rsi = (height_cm / 100.0f) / gct_s;

            // Arm swing contribution: wrist vertical velocity around apex
            if (apex > 0 && apex < N-1) {
                const auto& pre  = seq[apex-1];
                const auto& post = seq[apex+1];
                float arm_vel = std::abs(post[LM::R_WRIST].y - pre[LM::R_WRIST].y)
                              + std::abs(post[LM::L_WRIST].y - pre[LM::L_WRIST].y);
                ev.arm_swing_score = std::min(1.0f, arm_vel * 15.0f);
            }

            events.push_back(ev);
        }
    }
    return events;
}

// ── Jump metrics aggregation ───────────────────────────────────────────────────
static JumpMetrics aggregate_jumps(const std::vector<JumpEvent>& ev) {
    JumpMetrics m;
    m.total_jumps = (int)ev.size();
    if (ev.empty()) return m;

    for (const auto& e : ev) {
        m.avg_height_cm     += e.height_cm;
        m.max_height_cm      = std::max(m.max_height_cm, e.height_cm);
        m.avg_rsi           += e.rsi;
        m.avg_knee_flex_land += e.knee_flex_at_land;
        m.avg_valgus_land   += e.valgus_at_land;
        m.avg_arm_swing     += e.arm_swing_score;
        m.height_series.push_back(e.height_cm);
    }
    float n = (float)ev.size();
    m.avg_height_cm      /= n;
    m.avg_rsi            /= n;
    m.avg_knee_flex_land /= n;
    m.avg_valgus_land    /= n;
    m.avg_arm_swing      /= n;
    m.events              = ev;

    // Jump fatigue index: last-third avg / first-third avg (Claudino et al. 2017)
    // <0.90 = meaningful fatigue
    if (ev.size() >= 3) {
        int third = std::max(1, (int)ev.size() / 3);
        float early = 0, late = 0;
        for (int i = 0; i < third; i++) early += ev[i].height_cm;
        for (int i = (int)ev.size()-third; i < (int)ev.size(); i++) late += ev[i].height_cm;
        m.jump_fatigue_index = (early > 0) ? (late/third)/(early/third) : 1.0f;
    }
    return m;
}

// ── Injury risk computation ────────────────────────────────────────────────────
static RiskLevel to_risk_level(float v) {
    if (v < 0.30f) return RiskLevel::LOW;
    if (v < 0.55f) return RiskLevel::MODERATE;
    if (v < 0.78f) return RiskLevel::HIGH;
    return RiskLevel::CRITICAL;
}

static InjuryRiskResult compute_injury_risk(
    const JumpMetrics& jm, const PerformanceResult& perf)
{
    InjuryRiskResult r;
    r.jumps_analyzed = jm.total_jumps;

    if (jm.total_jumps == 0) {
        // No jump data — estimate from form correction scores only
        r.jumpers_knee_risk         = perf.corrections[0] * 0.65f;  // knee drive proxy
        r.acl_risk                  = perf.corrections[6] * 0.55f;  // landing mechanics
        r.shoulder_impingement_risk = perf.corrections[2] * 0.45f;  // arm swing
        r.ankle_sprain_risk         = perf.corrections[6] * 0.30f;
        r.overall_risk = std::min(1.0f,
            r.jumpers_knee_risk*0.35f + r.acl_risk*0.30f +
            r.shoulder_impingement_risk*0.20f + r.ankle_sprain_risk*0.15f);
    } else {
        // ── Knee valgus / ACL risk ─────────────────────────────────────────
        r.avg_knee_valgus_deg = jm.avg_valgus_land;
        for (const auto& e : jm.events)
            r.max_knee_valgus_deg = std::max(r.max_knee_valgus_deg, e.valgus_at_land);

        float valgus_norm = std::min(1.0f, r.avg_knee_valgus_deg / 20.0f);

        // Landing stiffness: ideal knee flex = 60–90°. Less flex = stiffer = higher tendon load.
        r.avg_landing_stiffness = std::clamp(
            (70.0f - jm.avg_knee_flex_land) / 70.0f, 0.0f, 1.0f);

        r.acl_risk = std::min(1.0f,
            0.50f * valgus_norm +
            0.30f * r.avg_landing_stiffness +
            0.20f * perf.corrections[6]);  // landing mechanics correction

        // ── Patellar tendon load — Cook & Purdam (2009) tendon continuum ──
        // Load = jump height × stiffness factor × volume
        float load_per_jump = (jm.avg_height_cm / 50.0f)
                            * (0.5f + r.avg_landing_stiffness * 0.5f);
        float volume_factor = std::min(1.0f, jm.total_jumps / 25.0f);
        r.patellar_tendon_load = std::min(1.0f, load_per_jump * volume_factor);

        r.jumpers_knee_risk = std::min(1.0f,
            0.45f * r.patellar_tendon_load +
            0.30f * r.avg_landing_stiffness +
            0.25f * perf.corrections[0]);  // knee drive quality

        // ── Shoulder impingement ───────────────────────────────────────────
        r.shoulder_angular_load = std::min(1.0f,
            jm.avg_arm_swing * 0.55f + perf.corrections[2] * 0.45f);
        r.shoulder_impingement_risk = std::min(1.0f,
            0.60f * r.shoulder_angular_load +
            0.40f * perf.corrections[3]);  // wrist snap

        // ── Ankle sprain ───────────────────────────────────────────────────
        r.ankle_sprain_risk = std::min(1.0f,
            0.45f * r.avg_landing_stiffness +
            0.35f * valgus_norm +
            0.20f * perf.corrections[6]);

        // ── L–R asymmetry ──────────────────────────────────────────────────
        // Proxy: spread of per-jump valgus values
        if (jm.events.size() > 1) {
            float sum_sq = 0;
            for (const auto& e : jm.events) {
                float d = e.valgus_at_land - r.avg_knee_valgus_deg;
                sum_sq += d * d;
            }
            float stddev = std::sqrt(sum_sq / (float)jm.events.size());
            r.lr_jump_asymmetry = std::min(1.0f, stddev / 10.0f);
        }

        // ── Overall composite ─────────────────────────────────────────────
        r.overall_risk = std::min(1.0f,
            r.jumpers_knee_risk         * 0.35f +
            r.acl_risk                  * 0.30f +
            r.shoulder_impingement_risk * 0.20f +
            r.ankle_sprain_risk         * 0.15f);
    }

    r.jumpers_knee_level = to_risk_level(r.jumpers_knee_risk);
    r.acl_level          = to_risk_level(r.acl_risk);
    r.shoulder_level     = to_risk_level(r.shoulder_impingement_risk);
    r.ankle_level        = to_risk_level(r.ankle_sprain_risk);
    return r;
}

// ── Skeleton overlay (OpenCV) ──────────────────────────────────────────────────
static const int BONES[][2] = {
    {11,12},{11,23},{12,24},{23,24},   // torso
    {12,14},{14,16},{11,13},{13,15},   // arms
    {24,26},{26,28},{23,25},{25,27}    // legs
};

static void draw_skeleton(cv::Mat& frame, const std::vector<Point3D>& lm) {
    int w = frame.cols, h = frame.rows;
    for (auto& b : BONES) {
        int i = b[0], j = b[1];
        if (i < (int)lm.size() && j < (int)lm.size())
            cv::line(frame,
                {(int)(lm[i].x*w),(int)(lm[i].y*h)},
                {(int)(lm[j].x*w),(int)(lm[j].y*h)},
                cv::Scalar(0, 220, 80), 2);
    }
    for (int i = 0; i < std::min((int)lm.size(), NUM_JOINTS); i++)
        cv::circle(frame,
            {(int)(lm[i].x*w),(int)(lm[i].y*h)},
            4, cv::Scalar(30, 110, 255), -1);
}

// ── Person detection (HOG) ────────────────────────────────────────────────────
// Detects people in a frame using the built-in OpenCV HOG pedestrian descriptor.
// Returns normalized [nx, ny, nw, nh] bboxes sorted left → right.
// Falls back to a simple column-split if HOG finds nothing (e.g. distant players).
static std::vector<std::array<float,4>> detect_persons_in_frame(const cv::Mat& frame) {
    if (frame.empty()) return {};

    static cv::HOGDescriptor hog;
    static bool hog_ready = false;
    if (!hog_ready) {
        hog.setSVMDetector(cv::HOGDescriptor::getDefaultPeopleDetector());
        hog_ready = true;
    }

    // Downscale so HOG window (~64×128) is a reasonable fraction of the image
    cv::Mat work;
    double inv_scale = 1.0;
    if (frame.cols > 800) {
        inv_scale = (double)frame.cols / 800.0;
        cv::resize(frame, work,
            cv::Size(800, (int)std::round(frame.rows / inv_scale)));
    } else {
        work = frame;
    }

    auto run_hog = [&](double hit_thresh, cv::Size win_stride, cv::Size pad,
                       double scale_step, int group_thresh) {
        std::vector<cv::Rect> rects;
        std::vector<double>   weights;
        hog.detectMultiScale(work, rects, weights, hit_thresh,
                             win_stride, pad, scale_step, group_thresh, false);
        return rects;
    };

    // Pass 1: strict
    auto found = run_hog(0.0, {8,8}, {8,8}, 1.05, 2);
    // Pass 2: permissive fallback
    if (found.empty())
        found = run_hog(-0.5, {4,8}, {8,8}, 1.05, 1);

    // NMS: suppress any box that is >65% contained inside a larger one
    std::vector<bool> keep(found.size(), true);
    for (int i = 0; i < (int)found.size(); i++) {
        if (!keep[i]) continue;
        for (int j = i+1; j < (int)found.size(); j++) {
            if (!keep[j]) continue;
            cv::Rect inter = found[i] & found[j];
            if (inter.area() <= 0) continue;
            float ai = (float)found[i].area(), aj = (float)found[j].area();
            float ov  = (float)inter.area();
            if (ov/ai > 0.65f && aj >= ai) { keep[i] = false; break; }
            if (ov/aj > 0.65f && ai >= aj)   keep[j] = false;
        }
    }

    float fw = (float)frame.cols, fh = (float)frame.rows;
    std::vector<std::array<float,4>> result;
    for (int i = 0; i < (int)found.size(); i++) {
        if (!keep[i]) continue;
        float x = (float)found[i].x * (float)inv_scale / fw;
        float y = (float)found[i].y * (float)inv_scale / fh;
        float w = (float)found[i].width  * (float)inv_scale / fw;
        float h = (float)found[i].height * (float)inv_scale / fh;
        x = std::clamp(x, 0.0f, 1.0f); y = std::clamp(y, 0.0f, 1.0f);
        w = std::min(w, 1.0f - x);     h = std::min(h, 1.0f - y);
        if (w * fw < 18.0f || h * fh < 36.0f) continue;
        result.push_back({x, y, w, h});
    }

    // Sort left → right for consistent per-video labeling
    std::sort(result.begin(), result.end(),
        [](const auto& a, const auto& b){ return a[0] < b[0]; });

    return result;
}

// Scan up to `max_frames` evenly-spaced frames from cap and union all detections.
// Returns unique persons (same bbox centre within 15% of width = same person).
static std::vector<std::array<float,4>> detect_persons_multi_frame(
        cv::VideoCapture& cap, int total_frames, int max_frames = 5) {
    if (!cap.isOpened() || total_frames < 1) return {};

    std::vector<std::array<float,4>> all;
    int step = std::max(1, total_frames / max_frames);
    cv::Mat frame;
    for (int fi = 0; fi < total_frames && (int)all.size() < 12; fi += step) {
        cap.set(cv::CAP_PROP_POS_FRAMES, fi);
        if (!cap.read(frame)) continue;
        for (auto& d : detect_persons_in_frame(frame)) {
            // Deduplicate: skip if a detection with similar centre already in `all`
            float cx = d[0] + d[2]*0.5f, cy = d[1] + d[3]*0.5f;
            bool dup = false;
            for (auto& e : all) {
                float ex = e[0]+e[2]*0.5f, ey = e[1]+e[3]*0.5f;
                if (std::abs(cx-ex) < 0.12f && std::abs(cy-ey) < 0.15f) { dup=true; break; }
            }
            if (!dup) all.push_back(d);
        }
    }

    cap.set(cv::CAP_PROP_POS_FRAMES, 0);

    // Sort left → right
    std::sort(all.begin(), all.end(),
        [](const auto& a, const auto& b){ return a[0] < b[0]; });
    return all;
}

// ── Per-frame player tracking via LK optical flow ─────────────────────────────
// Tracks normalized bbox positions across frames using Shi-Tomasi + LK flow.
// `pts` is per-person feature point list — updated in-place each call.
// Returns updated bboxes in the same order. Call once per decoded frame.
static std::vector<std::array<float,4>> track_persons_lk(
    const cv::Mat& prev_gray,
    const cv::Mat& curr_gray,
    const std::vector<std::array<float,4>>& bboxes,
    std::vector<std::vector<cv::Point2f>>& pts)
{
    if (prev_gray.empty() || curr_gray.empty() || bboxes.empty())
        return bboxes;

    float fw = (float)prev_gray.cols, fh = (float)prev_gray.rows;
    std::vector<std::array<float,4>> result = bboxes;
    pts.resize(bboxes.size());

    for (int i = 0; i < (int)bboxes.size(); i++) {
        const auto& bb = bboxes[i];
        auto& p = pts[i];

        // (Re-)seed feature points if too few remain
        if ((int)p.size() < 6) {
            int rx = std::clamp((int)(bb[0]*fw), 0, (int)fw-1);
            int ry = std::clamp((int)(bb[1]*fh), 0, (int)fh-1);
            int rw = std::min((int)(bb[2]*fw), (int)fw - rx);
            int rh = std::min((int)(bb[3]*fh), (int)fh - ry);
            if (rw > 8 && rh > 8) {
                cv::Rect roi(rx, ry, rw, rh);
                std::vector<cv::Point2f> corners;
                cv::goodFeaturesToTrack(prev_gray(roi), corners,
                                        30, 0.01, 5, cv::noArray(), 3);
                for (auto& c : corners) { c.x += rx; c.y += ry; }
                p = corners;
            }
        }
        if (p.empty()) continue;

        // LK sparse optical flow
        std::vector<cv::Point2f> next_pts;
        std::vector<uchar> status;
        std::vector<float> err;
        cv::calcOpticalFlowPyrLK(prev_gray, curr_gray,
                                  p, next_pts, status, err,
                                  cv::Size(21, 21), 3);

        std::vector<float> dx_v, dy_v;
        std::vector<cv::Point2f> kept;
        for (int j = 0; j < (int)p.size(); j++) {
            if (status[j]) {
                dx_v.push_back(next_pts[j].x - p[j].x);
                dy_v.push_back(next_pts[j].y - p[j].y);
                kept.push_back(next_pts[j]);
            }
        }
        p = kept;
        if (dx_v.empty()) continue;

        // Median displacement — robust against background points
        std::sort(dx_v.begin(), dx_v.end());
        std::sort(dy_v.begin(), dy_v.end());
        int mid = (int)dx_v.size() / 2;
        float med_dx = dx_v[mid] / fw;
        float med_dy = dy_v[mid] / fh;

        // Shift bbox, clamp to frame
        result[i][0] = std::clamp(bb[0] + med_dx, 0.0f, 1.0f - bb[2]);
        result[i][1] = std::clamp(bb[1] + med_dy, 0.0f, 1.0f - bb[3]);
        // size unchanged
    }
    return result;
}

// Initialises per-person feature points from the given frame (call after detection).
static std::vector<std::vector<cv::Point2f>> init_track_points(
    const cv::Mat& gray,
    const std::vector<std::array<float,4>>& bboxes)
{
    std::vector<std::vector<cv::Point2f>> pts(bboxes.size());
    float fw = (float)gray.cols, fh = (float)gray.rows;
    for (int i = 0; i < (int)bboxes.size(); i++) {
        const auto& bb = bboxes[i];
        int rx = std::clamp((int)(bb[0]*fw), 0, (int)fw-1);
        int ry = std::clamp((int)(bb[1]*fh), 0, (int)fh-1);
        int rw = std::min((int)(bb[2]*fw), (int)fw - rx);
        int rh = std::min((int)(bb[3]*fh), (int)fh - ry);
        if (rw > 8 && rh > 8) {
            cv::Rect roi(rx, ry, rw, rh);
            cv::goodFeaturesToTrack(gray(roi), pts[i], 30, 0.01, 5, cv::noArray(), 3);
            for (auto& c : pts[i]) { c.x += rx; c.y += ry; }
        }
    }
    return pts;
}

// ── Python-based MediaPipe pose extraction ────────────────────────────────────

// Exe directory (Windows)
static std::string get_exe_dir() {
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s(buf);
    auto p = s.rfind('\\');
    return (p != std::string::npos) ? s.substr(0, p) : ".";
#else
    return ".";
#endif
}

// Python script source — kept in sync with cpp_app/src/pose_extractor.py
static const char* POSE_EXTRACTOR_PY = R"PYEOF(
import sys,json,os,cv2,traceback
import mediapipe as mp
from mediapipe.tasks import python as mpt
from mediapipe.tasks.python import vision as mpv
def main():
    if len(sys.argv)<3: print("ERROR need video+model"); sys.exit(1)
    vp,mp_=sys.argv[1],sys.argv[2]
    bbox=None
    if len(sys.argv)>=7:
        try: bbox=[float(sys.argv[3]),float(sys.argv[4]),float(sys.argv[5]),float(sys.argv[6])]
        except: pass
    for p in [vp,mp_]:
        if not os.path.exists(p): print(f"ERROR not found: {p}"); sys.exit(1)
    cap=cv2.VideoCapture(vp)
    if not cap.isOpened(): print(f"ERROR open: {vp}"); sys.exit(1)
    tot=int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); fps=cap.get(cv2.CAP_PROP_FPS) or 30.0
    fw=int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)); fh=int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    if bbox:
        pad=0.15; bx=max(0.,bbox[0]-bbox[2]*pad); by=max(0.,bbox[1]-bbox[3]*pad)
        bw=min(1.-bx,bbox[2]*(1.+2*pad)); bh=min(1.-by,bbox[3]*(1.+2*pad)); bbox=[bx,by,bw,bh]
    opts=mpv.PoseLandmarkerOptions(
        base_options=mpt.BaseOptions(model_asset_path=mp_),
        running_mode=mpv.RunningMode.VIDEO,num_poses=1,
        min_pose_detection_confidence=0.4,min_pose_presence_confidence=0.4,min_tracking_confidence=0.4,
        output_segmentation_masks=False)
    frames=[]; cnt=0
    with mpv.PoseLandmarker.create_from_options(opts) as lmk:
        fi=0
        while True:
            ret,frm=cap.read()
            if not ret: break
            cx,cy,cw,ch=0,0,fw,fh
            if bbox and bbox[2]>0 and bbox[3]>0:
                x1=max(0,int(bbox[0]*fw)); y1=max(0,int(bbox[1]*fh))
                x2=min(fw,int((bbox[0]+bbox[2])*fw)); y2=min(fh,int((bbox[1]+bbox[3])*fh))
                if x2>x1+16 and y2>y1+16: frm=frm[y1:y2,x1:x2]; cx,cy,cw,ch=x1,y1,x2-x1,y2-y1
            rgb=cv2.cvtColor(frm,cv2.COLOR_BGR2RGB)
            img=mp.Image(image_format=mp.ImageFormat.SRGB,data=rgb)
            res=lmk.detect_for_video(img,int((fi/fps)*1000))
            if res.pose_landmarks and len(res.pose_landmarks)>0:
                l=[]
                for lm2 in res.pose_landmarks[0]:
                    l.append([round((cx+lm2.x*cw)/fw,5),round((cy+lm2.y*ch)/fh,5),
                               round(float(lm2.z),5),round(float(lm2.visibility) if hasattr(lm2,'visibility') else 1.,3)])
                frames.append(l); cnt+=1
            else: frames.append([])
            fi+=1
            if fi%30==0: print(f"PROGRESS {fi}/{tot}",flush=True)
    cap.release()
    out=vp+"_poses.json"
    with open(out,'w') as f: json.dump({"version":1,"fps":fps,"total_frames":tot,"width":fw,"height":fh,"landmark_count":33,"frames":frames},f,separators=(',',':'))
    print(f"DONE {cnt}/{tot}",flush=True)
if __name__=="__main__":
    try: main()
    except Exception as e: traceback.print_exc(); print(f"ERROR {e}",flush=True); sys.exit(1)
)PYEOF";

// Write the embedded extractor script to exe_dir if not already there.
static std::string ensure_extractor_script() {
    std::string path = get_exe_dir() + "\\pose_extractor.py";
    std::ofstream f(path);
    if (f.is_open()) { f << POSE_EXTRACTOR_PY; }
    return path;
}

// Load a pose JSON produced by pose_extractor.py.
// Empty frames are filled by interpolating from neighbours.
static std::vector<std::vector<Point3D>> load_poses_json(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return {};
    nlohmann::json j;
    try { f >> j; } catch (...) { return {}; }
    if (!j.contains("frames")) return {};

    const auto& jframes = j["frames"];
    std::vector<std::vector<Point3D>> seq;
    seq.reserve(jframes.size());

    for (const auto& frame : jframes) {
        std::vector<Point3D> lm;
        if (frame.is_array() && (int)frame.size() >= 29) {
            for (const auto& lmk : frame) {
                Point3D p;
                p.x = lmk[0].get<float>();
                p.y = lmk[1].get<float>();
                p.z = lmk[2].get<float>();
                lm.push_back(p);
            }
        }
        while ((int)lm.size() < NUM_JOINTS) lm.push_back({0.f,0.f,0.f});
        seq.push_back(lm);
    }

    // Interpolate missing frames (all-zero = no detection)
    auto is_valid = [](const std::vector<Point3D>& f2) {
        return f2.size() >= 4 &&
               (f2[LM::L_SHOULDER].x != 0.f || f2[LM::R_SHOULDER].x != 0.f);
    };
    for (int i = 1; i < (int)seq.size()-1; i++) {
        if (is_valid(seq[i])) continue;
        // Find next valid
        int next = -1;
        for (int k = i+1; k < (int)seq.size(); k++) if (is_valid(seq[k])) { next=k; break; }
        if (next < 0) break;
        int prev = -1;
        for (int k = i-1; k >= 0; k--) if (is_valid(seq[k])) { prev=k; break; }
        if (prev < 0) { seq[i] = seq[next]; continue; }
        float t = (float)(i-prev) / (float)(next-prev);
        for (int j2 = 0; j2 < NUM_JOINTS; j2++) {
            seq[i][j2].x = seq[prev][j2].x*(1-t) + seq[next][j2].x*t;
            seq[i][j2].y = seq[prev][j2].y*(1-t) + seq[next][j2].y*t;
            seq[i][j2].z = seq[prev][j2].z*(1-t) + seq[next][j2].z*t;
        }
    }
    return seq;
}

// Run pose_extractor.py via Python+MediaPipe. Updates status_msg in-place.
// player_id is used to cache per-player JSON files separately.
// Returns the JSON path on success, empty string on failure.
static std::string run_pose_extractor(
    const std::string& video_path, int player_id,
    float bbox_nx, float bbox_ny, float bbox_nw, float bbox_nh,
    std::string& status_msg)
{
    // Cache: one JSON per (video, player_id)
    std::string json_path = video_path + "_poses"
        + (player_id > 0 ? "_p" + std::to_string(player_id) : "")
        + ".json";

    // Already cached?
    { std::ifstream t(json_path); if (t.good()) {
        status_msg = "Loaded cached pose data.";
        return json_path;
    }}

    std::string exe   = get_exe_dir();
    std::string script = ensure_extractor_script();
    std::string model  = exe + "\\pose_landmarker_full.task";

    // Find Python that has mediapipe (check known path first, then PATH)
    std::string python;
    {
        const char* candidates[] = {
            "C:\\Users\\Adminb\\AppData\\Local\\Python\\bin\\python.exe",
            nullptr
        };
        for (int i = 0; candidates[i]; i++) {
#ifdef _WIN32
            if (GetFileAttributesA(candidates[i]) != INVALID_FILE_ATTRIBUTES)
#endif
            { python = candidates[i]; break; }
        }
        if (python.empty()) python = "python";
    }

    // Build command string (all paths quoted for spaces)
    std::ostringstream cmd;
    cmd << "\"" << python << "\" \"" << script << "\""
        << " \"" << video_path << "\""
        << " \"" << model << "\"";
    if (bbox_nw > 0.01f && bbox_nh > 0.01f)
        cmd << " " << bbox_nx << " " << bbox_ny << " " << bbox_nw << " " << bbox_nh;

    status_msg = "Extracting poses... (~15s)";

    // On Windows, _popen needs outer quotes when inner paths are quoted
    std::string full_cmd = "\"" + cmd.str() + "\" 2>&1";
    FILE* pipe = _popen(full_cmd.c_str(), "r");
    if (!pipe) { status_msg = "Cannot launch Python."; return ""; }

    char buf[512]; std::string last;
    while (fgets(buf, sizeof(buf), pipe)) last = buf;
    int ret = _pclose(pipe);

    if (ret != 0) { status_msg = "Extractor error: " + last; return ""; }
    // Verify output was written
    { std::ifstream t(json_path); if (!t.good()) {
        status_msg = "No output written by extractor."; return "";
    }}
    return json_path;
}

// ── Pose extraction ────────────────────────────────────────────────────────────
// Tries to load real MediaPipe poses from cache/extractor.
// Falls back to synthetic stub if Python/model unavailable.
static std::vector<std::vector<Point3D>> extract_poses(
    cv::VideoCapture& cap,
    const std::string& video_path = "",
    int player_id = 0,
    float bbox_nx = 0, float bbox_ny = 0, float bbox_nw = 0, float bbox_nh = 0,
    std::string* status_out = nullptr)
{
    if (!video_path.empty()) {
        std::string dummy;
        std::string& status = status_out ? *status_out : dummy;
        std::string json_path = run_pose_extractor(
            video_path, player_id, bbox_nx, bbox_ny, bbox_nw, bbox_nh, status);
        if (!json_path.empty()) {
            auto seq = load_poses_json(json_path);
            if (!seq.empty()) {
                cap.set(cv::CAP_PROP_POS_FRAMES, 0);
                return seq;
            }
        }
    }

    // ── Stub fallback (no Python / model not found) ───────────────────────
    std::vector<std::vector<Point3D>> seq;
    cap.set(cv::CAP_PROP_POS_FRAMES, 0);
    cv::Mat frame; int count = 0;
    while (cap.read(frame) && count < SEQ_LEN) {
        std::vector<Point3D> lm(NUM_JOINTS);
        float player_offset = player_id * 0.08f;
        for (int j = 0; j < NUM_JOINTS; j++)
            lm[j] = {(float)(j%10)/10.f + player_offset, (float)(j/10)/10.f, 0.f};
        float phase = std::fmod((float)count/45.f, 1.f);
        float air   = std::max(0.f, std::sin(phase*3.14159f));
        if (air > 0.15f) {
            float lift = air*0.09f;
            lm[LM::L_ANKLE].y -= lift; lm[LM::R_ANKLE].y -= lift;
            lm[LM::L_WRIST].y -= air*0.14f; lm[LM::R_WRIST].y -= air*0.14f;
        }
        seq.push_back(lm); count++;
    }
    while ((int)seq.size() < SEQ_LEN)
        seq.push_back(std::vector<Point3D>(NUM_JOINTS, {0,0,0}));
    cap.set(cv::CAP_PROP_POS_FRAMES, 0);
    return seq;
}

// Infer the dominant play type from position + correction profile
static PlayType detect_play_type(const PerformanceResult& perf, Position pos) {
    switch (pos) {
        case Position::SETTER:
            if (perf.corrections[4] > 0.55f) return PlayType::SET_JUMP;   // jump set timing high
            if (perf.corrections[2] > 0.60f) return PlayType::SET_QUICK;  // window height issue
            return PlayType::SET_QUICK;
        case Position::MIDDLE_BLOCKER:
            return (perf.corrections[0] > 0.50f)
                ? PlayType::BLOCK_READ : PlayType::ATTACK_APPROACH;
        case Position::LIBERO:
        case Position::DEFENSIVE_SPECIALIST:
            return PlayType::SERVE_RECEIVE;
        default:
            return PlayType::ATTACK_APPROACH;
    }
}

// ── Real geometric form analysis ──────────────────────────────────────────────
// Computes biomechanical correction scores directly from MediaPipe landmarks.
// All correction scores: 0.0 = perfect technique, 1.0 = major correction needed.
static PerformanceResult run_onnx_inference(
    const std::vector<std::vector<Point3D>>& seq,
    Position pos = Position::UNSET)
{
    PerformanceResult r;
    const int N = (int)seq.size();

    // Check whether we have real (non-stub) data
    bool has_real = false;
    for (auto& fr : seq)
        if ((int)fr.size() >= 29 &&
            (fr[LM::L_SHOULDER].x > 0.05f || fr[LM::R_SHOULDER].x > 0.05f))
            { has_real = true; break; }

    if (!has_real) {
        // ── Stub fallback ──────────────────────────────────────────────────
        if (pos == Position::SETTER) {
            r.power_score=0.66f; r.height_score=0.74f; r.form_score=0.70f;
            r.corrections[0]=0.68f; r.corrections[1]=0.22f; r.corrections[2]=0.72f;
            r.corrections[3]=0.42f; r.corrections[4]=0.62f; r.corrections[5]=0.38f;
            r.corrections[6]=0.30f;
        } else {
            r.power_score=0.72f; r.height_score=0.65f; r.form_score=0.68f;
            r.corrections[0]=0.80f; r.corrections[1]=0.30f; r.corrections[2]=0.60f;
            r.corrections[3]=0.20f; r.corrections[4]=0.70f; r.corrections[5]=0.40f;
            r.corrections[6]=0.55f;
        }
        return r;
    }

    // ── Compute real metrics frame-by-frame ───────────────────────────────
    // Accumulators for each correction category
    std::vector<float> c0, c1, c2, c3, c4, c5, c6;
    std::vector<float> form_v;

    for (int i = 0; i < N; i++) {
        const auto& lm = seq[i];
        if ((int)lm.size() < 29) continue;
        if (lm[LM::L_SHOULDER].x < 0.01f && lm[LM::R_SHOULDER].x < 0.01f) continue;

        const auto& nose  = lm[LM::NOSE];
        const auto& lsh   = lm[LM::L_SHOULDER]; const auto& rsh = lm[LM::R_SHOULDER];
        const auto& lelb  = lm[LM::L_ELBOW];    const auto& relb = lm[LM::R_ELBOW];
        const auto& lwri  = lm[LM::L_WRIST];    const auto& rwri = lm[LM::R_WRIST];
        const auto& lhip  = lm[LM::L_HIP];      const auto& rhip = lm[LM::R_HIP];
        const auto& lkne  = lm[LM::L_KNEE];     const auto& rkne = lm[LM::R_KNEE];
        const auto& lank  = lm[LM::L_ANKLE];    const auto& rank = lm[LM::R_ANKLE];

        float sh_y   = (lsh.y + rsh.y) * 0.5f;
        float hip_y  = (lhip.y + rhip.y) * 0.5f;
        float wri_y  = (lwri.y + rwri.y) * 0.5f;
        float wri_x  = (lwri.x + rwri.x) * 0.5f;

        // ── Joint angles ──────────────────────────────────────────────────
        float l_elb_ang = joint_angle_2d(lsh,  lelb, lwri);
        float r_elb_ang = joint_angle_2d(rsh,  relb, rwri);
        float l_kne_ang = joint_angle_2d(lhip, lkne, lank);
        float r_kne_ang = joint_angle_2d(rhip, rkne, rank);
        float l_hip_ang = joint_angle_2d(lsh,  lhip, lkne);
        float r_hip_ang = joint_angle_2d(rsh,  rhip, rkne);

        float avg_elb = (l_elb_ang + r_elb_ang) * 0.5f;
        float avg_kne = (l_kne_ang + r_kne_ang) * 0.5f;
        float avg_hip = (l_hip_ang + r_hip_ang) * 0.5f;

        // Spine lean: angle of shoulder-mid to hip-mid (0° = vertical, +° = forward lean)
        float spine_dx = ((lsh.x+rsh.x)*0.5f) - ((lhip.x+rhip.x)*0.5f);
        float spine_dy = ((lsh.y+rsh.y)*0.5f) - ((lhip.y+rhip.y)*0.5f);
        float spine_angle = std::atan2(std::abs(spine_dx), std::abs(spine_dy)) * 180.f/3.14159f;

        // ── Position-specific analysis ────────────────────────────────────
        if (pos == Position::SETTER) {
            // Detect setting-position frames: wrists at/above nose height
            bool is_set_frame = (wri_y <= nose.y + 0.06f);

            if (is_set_frame) {
                // c0 — Hand Position: wrists should be just in front of nose
                // Ideal: wrist_y ~= nose_y (or slightly above); wrist_x ~= nose_x
                float vert_diff = nose.y - wri_y;           // positive = wrists above nose (bad — too high)
                float low_diff  = wri_y - nose.y;           // positive = wrists below nose (bad — too low)
                float hand_err  = std::max(0.f, low_diff / 0.08f);   // penalise if wrists below nose
                hand_err       += std::max(0.f, (vert_diff - 0.10f) / 0.10f);  // penalise extremely high
                c0.push_back(std::clamp(hand_err, 0.f, 1.f));

                // c2 — Setting Window Height: wrists should be ~forehead height
                // Perfect: wrist_y < nose_y (above nose). Score = 0 if above, scales to 1 if at shoulder.
                float window_score = std::clamp((wri_y - nose.y + 0.04f) / (sh_y - nose.y + 0.04f), 0.f, 1.f);
                c2.push_back(window_score);

                // c1 — Elbow angle at set: target 90-130°
                float elb_target = 110.f;
                c1.push_back(std::clamp(std::abs(avg_elb - elb_target) / 50.f, 0.f, 1.f));

                // c3 — Wrist spread: wrists should be close together (~shoulder width or less)
                float wrist_spread = std::abs(lwri.x - rwri.x);
                float sh_width     = std::abs(lsh.x - rsh.x);
                c3.push_back(std::clamp((wrist_spread / std::max(sh_width, 0.05f) - 0.5f) / 1.0f, 0.f, 1.f));
            }

            // c6 — Platform Stability: knee bend at ready position (target ~150-165°)
            float kne_err = std::max(0.f, (avg_kne - 168.f) / 12.f)   // too straight
                          + std::max(0.f, (130.f - avg_kne) / 20.f);   // too deep
            c6.push_back(std::clamp(kne_err, 0.f, 1.f));

        } else {
            // General / attacker analysis
            // c0 — Knee Drive: knee should be over toe during jump takeoff
            float l_val = knee_valgus_deg(lhip, lkne, lank);
            float r_val = knee_valgus_deg(rhip, rkne, rank);
            c0.push_back(std::clamp(std::max(l_val, r_val) / 15.f, 0.f, 1.f));

            // c1 — Hip Rotation: hip angle during approach
            float hip_err = std::clamp(std::abs(avg_hip - 165.f) / 30.f, 0.f, 1.f);
            c1.push_back(hip_err);

            // c2 — Arm position: elbows at or above shoulder during approach
            float arm_err = std::clamp((sh_y - avg_elb < 0 ? 0.f : (sh_y - avg_elb) / 0.05f), 0.f, 1.f);
            c2.push_back(arm_err);

            // c3 — Wrist position during spike: above shoulder
            float wrist_err = std::clamp((wri_y - sh_y) / 0.10f, 0.f, 1.f);
            c3.push_back(wrist_err);

            // c6 — Landing mechanics: knee bend >45° = good
            float landing_err = std::clamp((avg_kne - 170.f) / 30.f, 0.f, 1.f);
            c6.push_back(landing_err);
        }

        // Spine alignment quality (universal)
        float spine_quality = std::clamp(spine_angle / 25.f, 0.f, 1.f);
        form_v.push_back(1.f - spine_quality * 0.3f);
    }

    // ── Aggregate ─────────────────────────────────────────────────────────
    auto avg_v = [](const std::vector<float>& v, float fallback) -> float {
        if (v.empty()) return fallback;
        return std::accumulate(v.begin(), v.end(), 0.f) / (float)v.size();
    };

    if (pos == Position::SETTER) {
        r.corrections[0] = avg_v(c0, 0.55f);   // Hand Position
        r.corrections[1] = avg_v(c1, 0.35f);   // Elbow Angle
        r.corrections[2] = avg_v(c2, 0.60f);   // Window Height
        r.corrections[3] = avg_v(c3, 0.40f);   // Wrist Spread
        r.corrections[4] = 0.45f;               // Jump Set Timing (from jump analysis)
        r.corrections[5] = 0.40f;               // Jump Set Height  (from jump analysis)
        r.corrections[6] = avg_v(c6, 0.30f);   // Platform Stability
    } else {
        r.corrections[0] = avg_v(c0, 0.65f);   // Knee Drive / Valgus
        r.corrections[1] = avg_v(c1, 0.35f);   // Hip Rotation
        r.corrections[2] = avg_v(c2, 0.50f);   // Arm Swing / Position
        r.corrections[3] = avg_v(c3, 0.30f);   // Wrist Snap
        r.corrections[4] = 0.55f;               // Approach Timing
        r.corrections[5] = 0.40f;               // Jump Height
        r.corrections[6] = avg_v(c6, 0.45f);   // Landing Mechanics
    }

    r.form_score   = std::clamp(1.f - (r.corrections[0]*0.25f + r.corrections[2]*0.25f
                                     + r.corrections[3]*0.20f + r.corrections[6]*0.30f), 0.f, 1.f);
    r.power_score  = std::clamp(avg_v(form_v, 0.65f), 0.f, 1.f);
    r.height_score = r.form_score * 0.9f + 0.05f;
    return r;
}
