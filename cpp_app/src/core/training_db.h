#pragma once
/*
 * training_db.h — Exercise prescription database and weekly plan generator.
 *
 * Plan generation logic:
 *   1. Injury risk gates the plan first — high-risk conditions modify/restrict exercises.
 *   2. Top form weaknesses pick targeted corrective exercises.
 *   3. Position-specific conditioning fills the remainder.
 *
 * Periodization model: Daily Undulating Periodization (DUP)
 *   Rhea et al. (2002, J Strength Cond Res) — DUP produces superior gains to
 *   linear periodization for trained athletes. We vary daily focus (strength /
 *   hypertrophy / power) within the same 4-day week.
 */

#include "data_types.h"
#include <sstream>
#include <cstring>

// ── Position benchmark profiles ───────────────────────────────────────────────
struct PositionProfile {
    const char* name;
    float  approach_jump_bench_cm;   // pro average approach jump
    float  standing_reach_bench_cm;  // pro average standing vertical
    const char* primary_risks[2];
    const char* training_priorities[3];
};

static const PositionProfile POSITION_PROFILES[] = {
    /* UNSET */
    { "General",         70.0f, 55.0f,
      {"Patellar Tendinopathy","Shoulder Impingement"},
      {"Full-body power","Vertical jump","Injury prevention"} },
    /* OUTSIDE_HITTER */
    { "Outside Hitter",  75.0f, 58.0f,
      {"Patellar Tendinopathy","ACL (plant-and-cut)"},
      {"Approach jump power","Arm swing velocity","Court coverage agility"} },
    /* MIDDLE_BLOCKER */
    { "Middle Blocker",  80.0f, 62.0f,
      {"Patellar Tendinopathy","Hip flexor strain"},
      {"Explosive vertical","Lateral quickness","Blocking footwork"} },
    /* OPPOSITE */
    { "Opposite",        78.0f, 60.0f,
      {"Patellar Tendinopathy","Shoulder impingement"},
      {"Back-row attack power","Single-leg landing mechanics","Arm endurance"} },
    /* SETTER */
    { "Setter",          68.0f, 52.0f,
      {"Finger/wrist","Shoulder rotator cuff"},
      {"Quick lateral movement","Hand conditioning","Jump-set elevation"} },
    /* LIBERO */
    { "Libero",          55.0f, 42.0f,
      {"ACL (dive/recovery)","Ankle sprain"},
      {"Lateral quickness","Low-COG stability","Dive mechanics"} },
    /* DEFENSIVE_SPECIALIST */
    { "Defensive Specialist", 56.0f, 43.0f,
      {"ACL","Ankle sprain"},
      {"Reactive speed","Digging mechanics","Core stability"} },
};

// ── Exercise database ─────────────────────────────────────────────────────────
// Organised by category so the plan generator can pull selectively.

// --- Patellar Tendinopathy (Jumper's Knee) Protocol ---
// Rio et al. 2015 isometric → Docking/Cook heavy slow resistance → energy storage
static const Exercise JUMPERS_KNEE_ISO[] = {
    { "Isometric Wall Sit (45°)",
      "5 × 45 s, 2 min rest",
      "Patellar tendon — immediate cortical pain inhibition",
      "Rio et al. (2015) Br J Sports Med — isometric loading reduces pain 45%." },
    { "Spanish Squat (banded isometric)",
      "4 × 45 s each leg, 90 s rest",
      "Patellar tendon desensitisation",
      "Greater patellar tendon strain angle than wall sit; Malliaras et al. 2015." },
};
static const Exercise JUMPERS_KNEE_HSR[] = {
    { "Slow Leg Press (4 s eccentric)",
      "3 × 15 @ 70 % 1RM, 3 min rest",
      "Tendon collagen remodelling via heavy slow resistance",
      "Alfredson et al. (1998) — eccentric loading reverses tendinopathy." },
    { "Step-Down (eccentric)",
      "3 × 15/leg, 2 min rest",
      "Eccentric quad overload, patellar tracking",
      "Docking & Cook (2016) — progressive loading restores tendon structure." },
    { "Hex-Bar Deadlift",
      "4 × 5 @ 80 % 1RM",
      "Hip-dominant strength with reduced patellar tendon compressive load vs. squat",
      "Escamilla et al. (2000) — hex-bar reduces knee shear force ~30 %." },
};
static const Exercise JUMPERS_KNEE_ENERGY[] = {
    { "Depth Jump (20 cm box only)",
      "3 × 6, full recovery between reps",
      "Reintroduce tendon energy-storage function at low load",
      "Cook & Purdam (2009) tendon continuum — energy storage phase." },
    { "Countermovement Jump (no fatigue)",
      "3 × 5, stop if pain >3/10",
      "Graded return to volleyball-specific plyometric demand",
      "Progressive tendon loading; pain monitoring guideline VISA-P >80." },
};

// --- ACL / Knee Valgus Prevention ---
static const Exercise ACL_PREVENTION[] = {
    { "Nordic Curl",
      "3 × 6 (progress weekly)",
      "Eccentric hamstring — 51 % ACL injury reduction (meta-analysis)",
      "Petersen et al. (2011) Am J Sports Med — strongest evidence-based ACL prevention." },
    { "Single-Leg Romanian Deadlift",
      "3 × 10/leg",
      "Hip/glute stability, reduces knee valgus under load",
      "Myer et al. (2004) — hip strengthening targets valgus collapse mechanism." },
    { "Lateral Band Walk",
      "3 × 20 steps each direction",
      "Glute medius — primary valgus restraint muscle",
      "Distefano et al. (2009) — highest glute med activation of open-chain exercises." },
    { "Drop Landing with Mirror Feedback",
      "3 × 10 two-footed",
      "Neuromuscular landing reprogramming",
      "Hewett et al. (2005) — visual feedback reduces valgus in landing tasks." },
    { "Single-Leg Squat to Box",
      "3 × 10/leg (quality focus, not load)",
      "Frontal-plane knee control under unilateral load",
      "Stearns & Powers (2014) — SL squat training reduces peak valgus moment." },
};

// --- Shoulder / Rotator Cuff ---
static const Exercise SHOULDER_HEALTH[] = {
    { "Face Pull (cable or band)",
      "3 × 15–20",
      "Posterior rotator cuff, scapular retraction",
      "Reinold et al. (2004) — face pull maximises infraspinatus & teres minor." },
    { "Band External Rotation (arm at 90° ABD)",
      "3 × 15/arm, light load",
      "ER strength — primary overhead shoulder stabiliser",
      "Kibler et al. (2013) — ER:IR ratio >0.75 reduces impingement risk." },
    { "Serratus Anterior Push-Up Plus",
      "3 × 12",
      "Scapular upward rotation — opens subacromial space",
      "Ludewig & Cook (2000) — serratus weakness correlates with impingement." },
    { "Overhead Med Ball Slam",
      "3 × 8",
      "Arm swing conditioning, eccentric deceleration control",
      "Simulates spike mechanics; eccentric load builds rotator cuff endurance." },
    { "Lat Pulldown (pronated, full ROM)",
      "3 × 12 moderate load",
      "Latissimus — accelerates arm swing arc, shoulder depression",
      "Escamilla & Andrews (2009) — lat strength directly supports spike velocity." },
};

// --- Knee Drive / Lower Body Power ---
static const Exercise KNEE_DRIVE_POWER[] = {
    { "Bulgarian Split Squat",
      "3 × 8/leg @ 65–70 % 1RM",
      "Unilateral quad/glute power, mimics approach last-step mechanics",
      "McCurdy et al. (2010) — BSS produces equivalent strength gains to bilateral squat." },
    { "Hip Thrust",
      "4 × 8 @ 75 % 1RM",
      "Glute max strength — primary driver of hip extension power",
      "Contreras et al. (2011) — hip thrust produces highest glute EMG of all exercises." },
    { "Contrast Training: Back Squat → CMJ",
      "Back squat 3 × 3 @ 85 % 1RM; rest 3 min; CMJ 3 × 5",
      "Post-activation potentiation — acutely elevates jump height",
      "Hamada et al. (2000) — PAP increases RFD for 5–8 min post heavy lift." },
    { "Box Jump (step down, no rebound)",
      "4 × 5 onto 40–50 cm box",
      "Explosive knee extension velocity",
      "Young et al. (1999) — max effort box jump improves approach jump height." },
};

// --- Hip Rotation / Rotational Power ---
static const Exercise HIP_ROTATION_POWER[] = {
    { "Landmine Rotation",
      "3 × 10/side",
      "Hip-to-shoulder rotational power transfer",
      "McGill (2010) — rotational power originates from hip, not lumbar spine." },
    { "Cable Wood Chop (high to low)",
      "3 × 12/side",
      "Oblique and hip rotator conditioning for spike approach",
      "Transfers to rotational force in arm swing (biomechanical chain)." },
    { "Hip 90/90 Stretch",
      "3 × 60 s/side",
      "Hip IR/ER mobility — prerequisite for full hip rotation in approach",
      "Mobility deficit limits rotational power output (Cook, SFMA 2010)." },
    { "Med Ball Rotational Throw (against wall)",
      "3 × 8/side",
      "Ballistic hip rotation — sport-specific power expression",
      "Zemkova et al. (2017) — rotational throws transfer to spike velocity." },
};

// --- Arm Swing Arc ---
static const Exercise ARM_SWING[] = {
    { "Band Pull-Apart",
      "3 × 20",
      "Posterior shoulder, scapular stability for full arm arc",
      "Reverse the protraction pattern common in spikers." },
    { "Overhead Triceps Extension",
      "3 × 12",
      "Long-head triceps flexibility + strength in full arc",
      "Limits arm swing ROM if tight; extension strength adds snap." },
    { "Resistance Band Spike Swing",
      "3 × 10/arm, anchored band",
      "Sport-specific arm swing mechanics under resistance",
      "Overload principle applied directly to spike pattern." },
};

// --- Approach Timing / Footwork ---
static const Exercise APPROACH_TIMING[] = {
    { "4-Step Approach Footwork (no ball)",
      "3 × 10 with video feedback",
      "Approach timing, penultimate step braking mechanics",
      "Coleman & Dunn (2006) — consistent 4-step approach increases attack efficiency." },
    { "Agility Ladder — Icky Shuffle",
      "4 × 10 m",
      "Footspeed, coordination, approach rhythm",
      "SAQ training improves attack approach velocity (Sheppard 2008)." },
    { "Reactive Sprint + Approach",
      "3 × 5 with visual cue",
      "Decision-to-approach reaction time",
      "Combines cognitive and physical demand of game-like approach cues." },
};

// --- General Athleticism / Conditioning ---
static const Exercise GENERAL_CONDITIONING[] = {
    { "Sled Push (moderate load)",
      "6 × 20 m, full recovery",
      "Repeat sprint power, ATP-PCr system conditioning",
      "Gabbett et al. (2006) — volleyball work:rest ratio ~1:2.5, demands PCr recovery." },
    { "Core Anti-Rotation Press (Pallof)",
      "3 × 12/side",
      "Core stiffness — transfers force from lower to upper body",
      "McGill (2010) — anti-rotation core training > flexion for athletic power." },
    { "Repeated Broad Jump",
      "4 × 5 continuous",
      "Horizontal power + quick ground contact",
      "Samozino et al. (2014) — F-V profiling; horizontal power often undertrained." },
};

// ── Plan generator ─────────────────────────────────────────────────────────────
static WeeklyPlan generate_training_plan(
    const PerformanceResult& perf,
    const InjuryRiskResult&  risk,
    Position pos)
{
    WeeklyPlan plan;
    plan.periodization_model = "Daily Undulating Periodization (DUP) — Rhea et al. 2002";

    const PositionProfile& prof = POSITION_PROFILES[std::min((int)pos,6)];
    plan.title = std::string("Weekly Plan — ") + prof.name;

    // ── Athlete-specific caution note ─────────────────────────────────────
    std::ostringstream notes;
    if (risk.jumpers_knee_level == RiskLevel::HIGH ||
        risk.jumpers_knee_level == RiskLevel::CRITICAL) {
        notes << "JUMPER'S KNEE PROTOCOL ACTIVE: "
              << "Begin with Phase 1 (isometric) exercises only. "
              << "No reactive plyometrics until pain score <3/10 consistently. "
              << "Reference: Rio et al. (2015), Cook & Purdam (2009). ";
    }
    if (risk.acl_level == RiskLevel::HIGH || risk.acl_level == RiskLevel::CRITICAL) {
        notes << "HIGH KNEE VALGUS DETECTED ("
              << (int)risk.avg_knee_valgus_deg << "° avg, threshold 10°): "
              << "Prioritise ACL prevention circuit before all lower-body sessions. ";
    }
    if (risk.shoulder_level == RiskLevel::HIGH) {
        notes << "SHOULDER LOAD ELEVATED: "
              << "Reduce spike volume 20%, add rotator cuff pre-hab daily. ";
    }
    plan.athlete_notes = notes.str();
    if (plan.athlete_notes.empty())
        plan.athlete_notes = "No high-risk flags. Follow plan as written.";

    // ── Day 1 — Lower Body Strength ───────────────────────────────────────
    TrainingDay day1;
    day1.label = "Day 1";
    day1.focus = "Lower Body Strength + Injury Prevention";

    // ACL prevention always first if risk is elevated
    if (risk.acl_level >= RiskLevel::MODERATE) {
        for (const auto& e : ACL_PREVENTION)
            day1.exercises.push_back(e);
    }
    // Jumper's knee: choose protocol phase based on severity
    if (risk.jumpers_knee_level == RiskLevel::HIGH ||
        risk.jumpers_knee_level == RiskLevel::CRITICAL) {
        for (const auto& e : JUMPERS_KNEE_ISO) day1.exercises.push_back(e);
        for (const auto& e : JUMPERS_KNEE_HSR) day1.exercises.push_back(e);
    } else if (risk.jumpers_knee_level == RiskLevel::MODERATE) {
        for (const auto& e : JUMPERS_KNEE_HSR) day1.exercises.push_back(e);
    } else {
        // Healthy knee — load with power exercises
        for (const auto& e : KNEE_DRIVE_POWER) day1.exercises.push_back(e);
    }
    plan.days.push_back(day1);

    // ── Day 2 — Upper Body + Rotator Cuff ─────────────────────────────────
    TrainingDay day2;
    day2.label = "Day 2";
    day2.focus = "Upper Body Power + Shoulder Health";

    for (const auto& e : SHOULDER_HEALTH) day2.exercises.push_back(e);
    if (perf.corrections[2] > 0.5f)  // arm swing issue
        for (const auto& e : ARM_SWING) day2.exercises.push_back(e);
    if (perf.corrections[1] > 0.4f)  // hip rotation
        for (const auto& e : HIP_ROTATION_POWER) day2.exercises.push_back(e);
    plan.days.push_back(day2);

    // ── Day 3 — Plyometrics + Jump Training ───────────────────────────────
    TrainingDay day3;
    day3.label = "Day 3";

    if (risk.jumpers_knee_level == RiskLevel::HIGH ||
        risk.jumpers_knee_level == RiskLevel::CRITICAL) {
        day3.focus = "Modified Plyometrics — Jumper's Knee Protocol (Phase 2)";
        for (const auto& e : JUMPERS_KNEE_HSR) day3.exercises.push_back(e);
        // Only low-impact energy storage
        day3.exercises.push_back(JUMPERS_KNEE_ENERGY[0]);
    } else {
        day3.focus = "Plyometrics + Explosive Jump Training";
        for (const auto& e : JUMPERS_KNEE_ENERGY) day3.exercises.push_back(e);
        for (const auto& e : KNEE_DRIVE_POWER) day3.exercises.push_back(e);
    }
    plan.days.push_back(day3);

    // ── Day 4 — Mobility + Sport Skills + Conditioning ────────────────────
    TrainingDay day4;
    day4.label = "Day 4";
    day4.focus = "Mobility, Approach Mechanics + Conditioning";

    if (perf.corrections[4] > 0.55f)  // approach timing
        for (const auto& e : APPROACH_TIMING) day4.exercises.push_back(e);

    day4.exercises.push_back(GENERAL_CONDITIONING[0]);  // sled push
    day4.exercises.push_back(GENERAL_CONDITIONING[1]);  // pallof press
    day4.exercises.push_back(HIP_ROTATION_POWER[2]);    // hip 90/90 stretch

    // Position-specific finishing block
    if (pos == Position::LIBERO || pos == Position::DEFENSIVE_SPECIALIST) {
        day4.exercises.push_back(GENERAL_CONDITIONING[2]);  // broad jump
        day4.exercises.push_back(ACL_PREVENTION[4]);        // SL squat
    } else if (pos == Position::SETTER) {
        day4.exercises.push_back(ARM_SWING[0]);   // band pull-apart
        day4.exercises.push_back(SHOULDER_HEALTH[2]);  // serratus push-up
    } else {
        day4.exercises.push_back(GENERAL_CONDITIONING[2]);  // broad jump
    }

    plan.days.push_back(day4);
    return plan;
}
