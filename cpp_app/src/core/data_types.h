#pragma once
/*
 * data_types.h — All shared enums, structs, and constants.
 * Every other header includes this first.
 */

#include <string>
#include <vector>
#include <array>

// ── Constants ──────────────────────────────────────────────────────────────────
constexpr int SEQ_LEN         = 300;
constexpr int NUM_JOINTS      = 33;
constexpr int COORDS          = 3;
constexpr int NUM_CORRECTIONS = 7;

inline const char* CORRECTION_NAMES[NUM_CORRECTIONS] = {
    "Knee Drive", "Hip Rotation", "Arm Swing Arc", "Wrist Snap",
    "Approach Timing", "Jump Height", "Landing Mechanics"
};

// MediaPipe 33-joint indices used by the analysis engine
namespace LM {
    constexpr int NOSE=0;
    constexpr int L_SHOULDER=11, R_SHOULDER=12;
    constexpr int L_ELBOW=13,    R_ELBOW=14;
    constexpr int L_WRIST=15,    R_WRIST=16;
    constexpr int L_HIP=23,      R_HIP=24;
    constexpr int L_KNEE=25,     R_KNEE=26;
    constexpr int L_ANKLE=27,    R_ANKLE=28;
    constexpr int L_HEEL=29,     R_HEEL=30;
}

// ── Enums ──────────────────────────────────────────────────────────────────────
enum class Position {
    UNSET = 0,
    OUTSIDE_HITTER,
    MIDDLE_BLOCKER,
    OPPOSITE,
    SETTER,
    LIBERO,
    DEFENSIVE_SPECIALIST
};

inline const char* position_name(Position p) {
    switch (p) {
        case Position::OUTSIDE_HITTER:       return "Outside Hitter";
        case Position::MIDDLE_BLOCKER:       return "Middle Blocker";
        case Position::OPPOSITE:             return "Opposite";
        case Position::SETTER:               return "Setter";
        case Position::LIBERO:               return "Libero";
        case Position::DEFENSIVE_SPECIALIST: return "Defensive Specialist";
        default:                             return "Not Set";
    }
}

inline const char* correction_name(Position pos, int i) {
    static const char* SETTER_NAMES[NUM_CORRECTIONS] = {
        "Hand Setting Position", "Hip Rotation",       "Setting Window Height",
        "Wrist Follow-through",  "Jump Set Timing",     "Jump Set Height",
        "Platform Stability"
    };
    if (pos == Position::SETTER) return SETTER_NAMES[i];
    return CORRECTION_NAMES[i];
}

enum class RiskLevel { LOW, MODERATE, HIGH, CRITICAL };

inline const char* risk_label(RiskLevel r) {
    switch (r) {
        case RiskLevel::LOW:      return "LOW";
        case RiskLevel::MODERATE: return "MODERATE";
        case RiskLevel::HIGH:     return "HIGH";
        case RiskLevel::CRITICAL: return "CRITICAL";
        default:                  return "UNKNOWN";
    }
}

// ── Geometry ───────────────────────────────────────────────────────────────────
struct Point3D { float x, y, z; };

// ── Performance ────────────────────────────────────────────────────────────────
struct PerformanceResult {
    float power_score  = 0.0f;
    float height_score = 0.0f;
    float form_score   = 0.0f;
    float corrections[NUM_CORRECTIONS] = {};
};

// ── Jump Analysis ──────────────────────────────────────────────────────────────
struct JumpEvent {
    int   start_frame         = 0;
    int   apex_frame          = 0;
    int   land_frame          = 0;
    float height_cm           = 0.0f;  // estimated via flight time: h = g*t²/8
    float rsi                 = 0.0f;  // reactive strength index = height(m)/GCT
    float knee_flex_at_land   = 0.0f;  // degrees; >45° = adequate soft landing
    float valgus_at_land      = 0.0f;  // degrees; >10° = elevated ACL risk (Hewett 2005)
    float arm_swing_score     = 0.0f;  // 0–1, contribution to jump height
};

struct JumpMetrics {
    int   total_jumps         = 0;
    float avg_height_cm       = 0.0f;
    float max_height_cm       = 0.0f;
    float avg_rsi             = 0.0f;
    float jump_fatigue_index  = 1.0f;  // <0.90 = meaningful fatigue
    float avg_knee_flex_land  = 0.0f;
    float avg_valgus_land     = 0.0f;
    float avg_arm_swing       = 0.0f;
    std::vector<JumpEvent>    events;
    std::vector<float>        height_series;  // per-jump heights for trend chart
};

// ── Injury Risk ────────────────────────────────────────────────────────────────
struct InjuryRiskResult {
    // Raw biomechanical metrics
    float avg_knee_valgus_deg       = 0.0f;  // Hewett 2005: >10° = elevated ACL risk
    float max_knee_valgus_deg       = 0.0f;
    float avg_landing_stiffness     = 0.0f;  // 0–1; derived from knee flex at land
    float patellar_tendon_load      = 0.0f;  // 0–1; Cook & Purdam 2009 tendon model
    float shoulder_angular_load     = 0.0f;  // 0–1; spike frequency × arm speed proxy
    float lr_jump_asymmetry         = 0.0f;  // 0–1; >0.15 = clinically relevant

    // Condition-specific risk (0–1)
    float jumpers_knee_risk         = 0.0f;  // patellar tendinopathy
    float acl_risk                  = 0.0f;
    float shoulder_impingement_risk = 0.0f;
    float ankle_sprain_risk         = 0.0f;
    float overall_risk              = 0.0f;

    RiskLevel jumpers_knee_level    = RiskLevel::LOW;
    RiskLevel acl_level             = RiskLevel::LOW;
    RiskLevel shoulder_level        = RiskLevel::LOW;
    RiskLevel ankle_level           = RiskLevel::LOW;

    int   jumps_analyzed            = 0;
};

// ── Play Type (needed by FullAnalysisResult below) ────────────────────────────
enum class PlayType {
    SET_QUICK,         // quick set to middle
    SET_BACK,          // back set / dump
    SET_JUMP,          // jump set
    SET_EMERGENCY,     // overpass / emergency ball
    ATTACK_APPROACH,   // spike approach
    BLOCK_READ,        // blocking footwork
    DIG_TECHNIQUE,     // defensive dig / dive
    SERVE_RECEIVE      // pass
};

inline const char* play_type_name(PlayType t) {
    switch (t) {
        case PlayType::SET_QUICK:      return "Quick Set";
        case PlayType::SET_BACK:       return "Back Set";
        case PlayType::SET_JUMP:       return "Jump Set";
        case PlayType::SET_EMERGENCY:  return "Emergency Set";
        case PlayType::ATTACK_APPROACH:return "Attack Approach";
        case PlayType::BLOCK_READ:     return "Block Read";
        case PlayType::DIG_TECHNIQUE:  return "Dig Technique";
        case PlayType::SERVE_RECEIVE:  return "Serve Receive";
        default:                       return "Unknown";
    }
}

// ── Training Plan ──────────────────────────────────────────────────────────────
struct Exercise {
    const char* name;
    const char* load;         // e.g. "3 × 10/leg" or "5 × 45 s"
    const char* targets;      // the weakness or risk it addresses
    const char* science_ref;  // brief evidence note
};

struct TrainingDay {
    const char*           label;   // e.g. "Day 1 — Lower Body Strength"
    const char*           focus;
    std::vector<Exercise> exercises;
};

struct WeeklyPlan {
    std::string              title;
    std::string              periodization_model;
    std::string              athlete_notes;       // generated cautions (e.g. jumper's knee)
    std::vector<TrainingDay> days;
};

// ── Full Analysis Result ───────────────────────────────────────────────────────
struct FullAnalysisResult {
    PerformanceResult performance;
    JumpMetrics       jump;
    InjuryRiskResult  injury;
    WeeklyPlan        training_plan;
    bool              valid = false;
    PlayType          detected_play   = PlayType::SET_QUICK;  // dominant play type in the clip
};

// ── User Profile ──────────────────────────────────────────────────────────────
struct UserProfile {
    char  name[64]            = "Athlete";
    int   age                 = 18;
    float height_cm           = 180.0f;
    float weight_kg           = 75.0f;
    float arm_span_cm         = 185.0f;   // fingertip to fingertip
    float standing_reach_cm   = 235.0f;  // fingertips at full stretch standing
    float standing_vert_cm    = 50.0f;   // no-step vertical
    float approach_vert_cm    = 65.0f;   // full-approach vertical
    int   years_experience    = 2;
    bool  has_injury          = false;
    char  injury_notes[256]   = "";
    bool  profile_set         = false;
};

// ── Pro Player Reference ───────────────────────────────────────────────────────
struct ProPlayerRef {
    const char* name;
    const char* team;
    const char* nationality;
    Position    position;
    float       height_cm;
    float       approach_vert_cm;
    const char* style;          // e.g. "Deceptive tempo, disguised back sets"
    const char* key_strength;
    const char* best_for;       // "Use as reference for: quick sets, deception"
};

// ── Scenario / Replay ─────────────────────────────────────────────────────────
// (PlayType enum is defined earlier, above FullAnalysisResult)

// A single suggested alternative for a play
struct ScenarioOption {
    const char* title;           // e.g. "Textbook — Forward Set"
    const char* pro_ref;         // e.g. "Bruno Rezende (Brazil)"
    const char* what_changed;    // Brief description of adjustment
    const char* coaching_cue;    // Single line cue: "Hips under ball, push not flick"
    // Ghost pose — key body position adjustments (delta from player's actual pose)
    float hip_delta_y;           // move hips lower (negative = squat more)
    float elbow_delta_y;         // raise elbows
    float wrist_forward;         // push wrists forward
    float foot_width_factor;     // widen/narrow stance
};

struct ScenarioAnalysis {
    bool          valid         = false;
    PlayType      play_type     = PlayType::SET_QUICK;
    int           flagged_frame = 0;
    std::string   what_went_wrong;
    std::string   reference_player_name;
    std::vector<ScenarioOption> options;   // 2-3 alternatives
};

// ── Session History ────────────────────────────────────────────────────────────
struct SessionRecord {
    std::string timestamp;
    std::string video_path;
    Position    position        = Position::UNSET;
    float       power_score     = 0.0f;
    float       height_score    = 0.0f;
    float       form_score      = 0.0f;
    float       overall_risk    = 0.0f;
    float       avg_jump_height = 0.0f;
    float       max_jump_height = 0.0f;
    int         jumps_detected  = 0;
};
