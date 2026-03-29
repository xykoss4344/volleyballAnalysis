#pragma once
/*
 * posture_db.h — Posture fault detection + corrective drill progressions.
 *
 * Fault detection maps existing analysis outputs to named technique errors.
 * Drills follow a three-phase motor-learning model:
 *   Phase 1 — Awareness & Isolation (slow, isolated movement pattern)
 *   Phase 2 — Loaded Integration (add load/speed in a drill context)
 *   Phase 3 — Sport Transfer (volleyball-specific expression)
 *
 * References:
 *   Shumway-Cook & Woollacott (2007) — motor learning stages
 *   Newell (1986) — constraints-led motor learning
 *   Hewett et al. (2005) — valgus correction protocol
 *   Rio et al. (2015) — tendon pain inhibition
 */

#include "data_types.h"
#include <vector>
#include <string>

// ── Fault taxonomy ─────────────────────────────────────────────────────────────
enum class PostureFault {
    KNEE_VALGUS,            // dynamic valgus at landing/takeoff
    STIFF_LANDING,          // insufficient knee flexion at ground contact
    HIP_ROTATION_DEFICIT,   // limited hip turn in approach/swing
    ARM_SWING_SHORT,        // incomplete arm arc before contact
    FORWARD_TRUNK_LEAN,     // trunk too far forward (kills vertical)
    APPROACH_TIMING_EARLY,  // penultimate step taken too early — hop, not drive
    LOW_ELBOW,              // elbows drop below shoulder on overhead contacts
    KNEE_DRIVE_INCOMPLETE,  // knees don't fully extend at jump peak
};

struct PostureDrill {
    const char* name;
    const char* phase;       // "Phase 1", "Phase 2", "Phase 3"
    const char* phase_label; // readable goal of the phase
    const char* reps;
    const char* cue;         // coaching cue (one line, quote-worthy)
    const char* how_to_spot; // what to look for in video to know it's wrong
    const char* progression; // how to progress to next phase / when to advance
};

struct DetectedFault {
    PostureFault        type;
    const char*         label;
    float               severity;       // 0–1 from analysis scores
    const char*         brief;          // one-line diagnosis
    const char*         mechanism;      // why the body does this (root cause)
    std::vector<PostureDrill> drills;   // ordered P1 → P3
};

// ── Drill databases ────────────────────────────────────────────────────────────

static const PostureDrill DRILLS_KNEE_VALGUS[] = {
    {
        "Band-Resisted Squat (knees out cue)",
        "Phase 1", "Awareness & Motor Pattern",
        "3 × 10 BW, slow (3 s down, 1 s up)",
        "Push the band out with your knees the whole way down.",
        "Knees cave inward before or at the bottom of squat / landing.",
        "When knees track over toe consistently — add load (Phase 2)."
    },
    {
        "Lateral Band Walk + Step Squat",
        "Phase 2", "Loaded Glute Activation",
        "3 × 12/side, resistance band at ankles",
        "Hips drive the movement — your knee follows your hip, not the floor.",
        "Knee collapses on the standing leg during lateral step.",
        "When no collapse visible for 3 sets — progress to single-leg (Phase 3)."
    },
    {
        "Single-Leg Squat onto Box (with mirror / video feedback)",
        "Phase 3", "Sport-Transfer Unilateral Control",
        "3 × 8/leg, bodyweight → add load when clean",
        "Land knee over second toe. If it caves, step off and reset.",
        "Knee tracks medially past the big toe on descent.",
        "Progress to loaded SL squat, then approach landing with mirror."
    },
    {
        "Approach + Stick Landing (valgus focus)",
        "Phase 3", "Volleyball-Specific Transfer",
        "3 × 6 approaches, video every set",
        "Penultimate step — brake wide, land with knees out.",
        "Valgus on the penultimate step under fatigue (last 2 reps of set).",
        "Use video each set. Once consistent for 3 sessions, phase complete."
    },
};

static const PostureDrill DRILLS_STIFF_LANDING[] = {
    {
        "Drop Landing Knee Flex Drill (target tape)",
        "Phase 1", "Awareness — Feel Deep Flex",
        "3 × 8, drop from 20 cm box",
        "Land quiet as a cat — knees bend to at least 90°. No sound = correct.",
        "Audible thud on landing; knee angle less than 45° at ground contact.",
        "3 consecutive noiseless landings → Phase 2."
    },
    {
        "Seated Box Jump (land and hold 3 s)",
        "Phase 2", "Controlled Eccentric Loading",
        "3 × 5, land and freeze — coach checks knee angle",
        "Sink and stick — hold it for 3 seconds, feel your hips below your knees.",
        "Knees straighten back out within 0.5 s of landing (rebound reflex).",
        "Hold 3 s with <10° valgus for all reps → Phase 3."
    },
    {
        "Reactive Jump + Stick (game speed)",
        "Phase 3", "Sport-Speed Transfer",
        "3 × 5, throw ball to self then land and hold",
        "Peak then GIVE — the faster you land, the more you have to absorb.",
        "Landing stiffness returns under fatigue / with ball distraction.",
        "Maintained over 3 sessions at game speed → complete."
    },
};

static const PostureDrill DRILLS_HIP_ROTATION[] = {
    {
        "Hip 90/90 Active Rotation",
        "Phase 1", "Mobility — Unlock the Hip",
        "3 × 10 each direction, daily",
        "Drive through the hip, not the knee. The knee follows.",
        "Restricted hip external rotation — foot stays flat when knee tries to open.",
        "Full active ROM pain-free → Phase 2."
    },
    {
        "Cable Wood Chop (hip-driven, not shoulder)",
        "Phase 2", "Isolation — Load the Pattern",
        "3 × 10/side, moderate load, slow tempo",
        "Initiate from the hip. Hands are along for the ride.",
        "Shoulders rotate before hips — energy leaks at the trunk.",
        "Hip clearly leads shoulder for all 30 reps → Phase 3."
    },
    {
        "Med Ball Rotational Throw (wall)",
        "Phase 3", "Ballistic Hip-to-Shoulder Transfer",
        "3 × 8/side, maximal intent",
        "Whip from the ground up — feet → hips → trunk → arm.",
        "Ball velocity doesn't increase despite effort (energy leak present).",
        "Measurable ball speed increase vs. Phase 1 throw → complete."
    },
};

static const PostureDrill DRILLS_ARM_SWING[] = {
    {
        "Slow-Motion Swing Rehearsal (no ball)",
        "Phase 1", "Groove the Full Arc",
        "3 × 10 each arm, standing",
        "Touch your ear with your elbow at the top — max arc before snap.",
        "Elbow tucked forward instead of high and back — short arc.",
        "Full arc feels natural without cueing for 3 consecutive sets → Phase 2."
    },
    {
        "Resistance Band Spike Swing",
        "Phase 2", "Strength Through Full Arc",
        "3 × 10/arm, light resistance band anchored behind",
        "Fight the band all the way through — don't let it shorten your arc.",
        "Arc shortens when fatigued (last 3 reps noticeably shorter).",
        "No arc shortening over 3 sets with medium band → Phase 3."
    },
    {
        "Approach + Jump + Arm Swing (toss to self)",
        "Phase 3", "Full Integration — Contact Quality",
        "3 × 8 spikes, focus on snap not power",
        "Snap the wrist over the top of the ball — hear the CRACK of contact.",
        "Ball contact is flat (no spin) — elbow dropped, snap incomplete.",
        "Consistent topspin + audible crack for 3 sessions → complete."
    },
};

static const PostureDrill DRILLS_TRUNK_LEAN[] = {
    {
        "Wall-Assisted Vertical Jump Rehearsal",
        "Phase 1", "Awareness — Stack Your Body",
        "3 × 8, stand facing wall 6 inches away, jump without touching",
        "Head up, chest up — you'll hit the wall if you lean forward.",
        "Shoulders over or past toes at takeoff — center of mass shifts forward.",
        "Zero wall contact for 8 consecutive reps → Phase 2."
    },
    {
        "Dumbbell Jump Shrug",
        "Phase 2", "Load the Upright Pattern",
        "4 × 5 @ light weight, focus on vertical drive",
        "Drive your traps to your ears — body stacks vertically.",
        "Hips extend but trunk doesn't follow — gains lost at the trunk.",
        "Visible vertical bar path for all reps → Phase 3."
    },
    {
        "Approach Jump + Eyes on Target",
        "Phase 3", "Visual Anchor for Upright Attack",
        "3 × 6 full approaches with coach-held target high above net",
        "Eyes on the target above — your body will follow your eyes.",
        "Trunk leans to generate ball power (compensating for short arm arc).",
        "Upright trunk at takeoff consistently for 3 sessions → complete."
    },
};

static const PostureDrill DRILLS_APPROACH_TIMING[] = {
    {
        "4-Step Shadow Approach (no ball, metronome)",
        "Phase 1", "Establish Timing Pattern",
        "3 × 10, metronome at 72 BPM — beat = each step",
        "Last two steps: WIDE, LONG, then explode. Not fast, not slow — timed.",
        "Penultimate step is short or rushed — no horizontal-to-vertical conversion.",
        "Consistent rhythm at tempo for 20 reps → Phase 2."
    },
    {
        "Reactive Approach (coach signals set)",
        "Phase 2", "Read-React-Approach",
        "3 × 6, react to coach hand signal, then full approach",
        "Wait for the set, not the setter. The ball tells you when.",
        "Starting approach before setter contacts ball — commitment too early.",
        "Timing matches ball trajectory for 6 consecutive sets → Phase 3."
    },
    {
        "Live Setting + Approach Feedback",
        "Phase 3", "Game-Condition Transfer",
        "2 × 10 live reps, video every other set",
        "Read the ball, read the block — your approach angle changes last.",
        "Rushing approach under competition pressure — kills angle options.",
        "Maintained timing at game pace for 3 sessions → complete."
    },
};

static const PostureDrill DRILLS_LOW_ELBOW[] = {
    {
        "Mirror Setting — Elbow Window Drill",
        "Phase 1", "Awareness — Hands Above Head",
        "3 × 20 sets into wall (toss, set, catch), facing mirror",
        "Make a window above your forehead — elbows at cheekbone height.",
        "Elbows below ear level at contact — wrists doing all the work.",
        "Window shape visible in mirror for all 20 reps → Phase 2."
    },
    {
        "Overhead Balloon Setting (no ball)",
        "Phase 2", "Muscle Memory Without Load",
        "5 min continuous, balloon only (lighter than ball)",
        "High hands, light fingers — the balloon punishes arm setting.",
        "Ball pops off one side (unequal finger pressure / elbow drop).",
        "Consistent straight set direction for 3+ minutes → Phase 3."
    },
    {
        "Jump Set from Varied Passes",
        "Phase 3", "Transfer Under Pressure",
        "3 × 8 jump sets from deliberately imperfect passes (coach tosses off)",
        "High elbow platform first, THEN extend — even on bad balls.",
        "Elbow drops on off-platform sets (emergency mode triggers bad habit).",
        "Elbow window maintained on tight/off-set balls → complete."
    },
};

static const PostureDrill DRILLS_KNEE_DRIVE[] = {
    {
        "Standing Knee Drive to Chest",
        "Phase 1", "Pattern Awareness",
        "3 × 10/leg, slow and controlled",
        "Drive the knee to your chest — thigh parallel then past parallel.",
        "Knee only reaches hip height at jump peak (partial drive).",
        "Hip flexor can pull knee above hip for all reps → Phase 2."
    },
    {
        "Box Step-Up + Knee Drive Jump",
        "Phase 2", "Loaded Single-Leg Drive",
        "3 × 6/leg, step onto 40 cm box and explode",
        "Step, DRIVE the knee, jump — single motion from the hip.",
        "Knee drops back down before peak height reached (lost leverage).",
        "Continuous drive to full extension for all 18 reps → Phase 3."
    },
    {
        "Broad Jump + Volleyball Approach",
        "Phase 3", "Horizontal-to-Vertical Transfer",
        "3 × 5, broad jump into immediate 2-step approach + jump",
        "Convert horizontal speed to vertical — penultimate step = brake + load.",
        "Knee drive disappears when tired or distracted by ball.",
        "Height maintained on reps 4 and 5 as well as 1 and 2 → complete."
    },
};

// ── Fault detector ─────────────────────────────────────────────────────────────
static std::vector<DetectedFault> detect_posture_faults(
    const PerformanceResult& perf,
    const InjuryRiskResult&  risk,
    const JumpMetrics&       jm)
{
    std::vector<DetectedFault> faults;

    // ── Knee valgus (injury data takes priority) ───────────────────────────
    float valgus_sev = std::min(risk.avg_knee_valgus_deg / 20.0f, 1.0f);
    if (valgus_sev > 0.30f) {
        DetectedFault f;
        f.type     = PostureFault::KNEE_VALGUS;
        f.label    = "Knee Valgus (Dynamic)";
        f.severity = valgus_sev;
        f.brief    = "Knees cave inward at landing/takeoff — elevated ACL & tendon load.";
        f.mechanism = "Typically: weak glute medius allowing femoral adduction under load. "
                      "Compound factor: ankle pronation and limited hip external rotation.";
        f.drills = {DRILLS_KNEE_VALGUS[0], DRILLS_KNEE_VALGUS[1],
                    DRILLS_KNEE_VALGUS[2], DRILLS_KNEE_VALGUS[3]};
        faults.push_back(f);
    }

    // ── Stiff landing (jump data) ──────────────────────────────────────────
    float stiff_sev = jm.total_jumps > 0
        ? std::max(0.0f, (60.0f - jm.avg_knee_flex_land) / 60.0f)
        : 0.0f;
    if (stiff_sev > 0.25f) {
        DetectedFault f;
        f.type     = PostureFault::STIFF_LANDING;
        f.label    = "Stiff Landing Mechanics";
        f.severity = stiff_sev;
        f.brief    = "Insufficient knee flexion at ground contact — shock loads the tendon.";
        f.mechanism = "Quad-dominant strategy or poor reactive timing. "
                      "Body \"braces\" instead of absorbing — tendon sees 4–7× bodyweight.";
        f.drills = {DRILLS_STIFF_LANDING[0], DRILLS_STIFF_LANDING[1], DRILLS_STIFF_LANDING[2]};
        faults.push_back(f);
    }

    // ── Knee drive (corrections[0]) ────────────────────────────────────────
    if (perf.corrections[0] > 0.45f) {
        DetectedFault f;
        f.type     = PostureFault::KNEE_DRIVE_INCOMPLETE;
        f.label    = "Incomplete Knee Drive at Takeoff";
        f.severity = perf.corrections[0];
        f.brief    = "Knee doesn't fully extend at jump peak — leaving height on the table.";
        f.mechanism = "Hip flexor weakness or early quad fatigue. "
                      "Often caused by a shortened penultimate step reducing pre-load.";
        f.drills = {DRILLS_KNEE_DRIVE[0], DRILLS_KNEE_DRIVE[1], DRILLS_KNEE_DRIVE[2]};
        faults.push_back(f);
    }

    // ── Hip rotation (corrections[1]) ─────────────────────────────────────
    if (perf.corrections[1] > 0.40f) {
        DetectedFault f;
        f.type     = PostureFault::HIP_ROTATION_DEFICIT;
        f.label    = "Hip Rotation Deficit";
        f.severity = perf.corrections[1];
        f.brief    = "Rotational power not transferring from hips into arm swing.";
        f.mechanism = "Restricted hip IR/ER mobility or failure to sequence the kinetic chain "
                      "(arm fires before hips — energy bypasses the biggest movers).";
        f.drills = {DRILLS_HIP_ROTATION[0], DRILLS_HIP_ROTATION[1], DRILLS_HIP_ROTATION[2]};
        faults.push_back(f);
    }

    // ── Arm swing (corrections[2]) ────────────────────────────────────────
    if (perf.corrections[2] > 0.45f) {
        DetectedFault f;
        f.type     = PostureFault::ARM_SWING_SHORT;
        f.label    = "Short Arm Swing Arc";
        f.severity = perf.corrections[2];
        f.brief    = "Elbow drops early — truncated arc reduces velocity and contact height.";
        f.mechanism = "Posterior shoulder tightness limiting full abduction, "
                      "or compensation for late timing (chopping at the ball vs. swinging through).";
        f.drills = {DRILLS_ARM_SWING[0], DRILLS_ARM_SWING[1], DRILLS_ARM_SWING[2]};
        faults.push_back(f);
    }

    // ── Trunk lean (corrections[3]) ───────────────────────────────────────
    if (perf.corrections[3] > 0.45f) {
        DetectedFault f;
        f.type     = PostureFault::FORWARD_TRUNK_LEAN;
        f.label    = "Forward Trunk Lean at Takeoff";
        f.severity = perf.corrections[3];
        f.brief    = "Centre of mass forward — converts vertical jump into diagonal drift.";
        f.mechanism = "Typically a compensation: short arm arc forces trunk to lean forward "
                      "to reach the ball. Fix arm swing first, trunk often self-corrects.";
        f.drills = {DRILLS_TRUNK_LEAN[0], DRILLS_TRUNK_LEAN[1], DRILLS_TRUNK_LEAN[2]};
        faults.push_back(f);
    }

    // ── Approach timing (corrections[4]) ──────────────────────────────────
    if (perf.corrections[4] > 0.50f) {
        DetectedFault f;
        f.type     = PostureFault::APPROACH_TIMING_EARLY;
        f.label    = "Approach Timing — Penultimate Step Fault";
        f.severity = perf.corrections[4];
        f.brief    = "Penultimate step is short or rushed — horizontal load not converted to vertical.";
        f.mechanism = "Starting the approach from the wrong position relative to the set, "
                      "or committing too early (reading the setter's body not the ball).";
        f.drills = {DRILLS_APPROACH_TIMING[0], DRILLS_APPROACH_TIMING[1], DRILLS_APPROACH_TIMING[2]};
        faults.push_back(f);
    }

    // ── Low elbow / setting mechanics (corrections[6]) ────────────────────
    if (perf.corrections[6] > 0.45f) {
        DetectedFault f;
        f.type     = PostureFault::LOW_ELBOW;
        f.label    = "Low Elbow Position (Setting / Overhead Contact)";
        f.severity = perf.corrections[6];
        f.brief    = "Elbows below shoulder level at contact — wrists compensate, inconsistent output.";
        f.mechanism = "Under-rotating into the ball or late movement — no time to set up correctly. "
                      "Also common as a fatigue pattern late in training.";
        f.drills = {DRILLS_LOW_ELBOW[0], DRILLS_LOW_ELBOW[1], DRILLS_LOW_ELBOW[2]};
        faults.push_back(f);
    }

    // Sort by severity descending (worst fault first)
    std::sort(faults.begin(), faults.end(),
        [](const DetectedFault& a, const DetectedFault& b) {
            return a.severity > b.severity;
        });

    return faults;
}

// ── Fault → play type link (used to highlight relevant scenario in scenario tab)
static PlayType fault_to_play_type(PostureFault f) {
    switch (f) {
        case PostureFault::KNEE_VALGUS:
        case PostureFault::STIFF_LANDING:
        case PostureFault::KNEE_DRIVE_INCOMPLETE:
        case PostureFault::APPROACH_TIMING_EARLY:
            return PlayType::ATTACK_APPROACH;
        case PostureFault::HIP_ROTATION_DEFICIT:
        case PostureFault::ARM_SWING_SHORT:
        case PostureFault::FORWARD_TRUNK_LEAN:
            return PlayType::ATTACK_APPROACH;
        case PostureFault::LOW_ELBOW:
            return PlayType::SET_QUICK;
        default:
            return PlayType::ATTACK_APPROACH;
    }
}
