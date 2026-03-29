#pragma once
/*
 * coaching_engine.h — Generates plain-English coaching feedback from analysis data.
 *
 * Offline template-based (always available).
 * The return value is a 3–5 sentence coaching string ready to display in the UI.
 */

#include "data_types.h"
#include <string>
#include <sstream>
#include <cmath>

static std::string generate_coaching_text(
    const PerformanceResult& perf,
    const JumpMetrics&       jump,
    const InjuryRiskResult&  injury,
    Position                 pos)
{
    std::ostringstream out;

    // ── Overall opener ─────────────────────────────────────────────────────────
    float avg = (perf.power_score + perf.height_score + perf.form_score) / 3.0f;
    if (avg >= 0.80f)
        out << "Your overall form is strong — this session shows solid mechanics. ";
    else if (avg >= 0.60f)
        out << "Your fundamentals are developing well with room to sharpen a few key details. ";
    else
        out << "Focus on the foundational corrections below — consistent, deliberate repetition will accelerate your improvement. ";

    // ── Find top 2 worst corrections ───────────────────────────────────────────
    int worst1 = 0, worst2 = 1;
    for (int i = 1; i < NUM_CORRECTIONS; i++)
        if (perf.corrections[i] > perf.corrections[worst1]) worst1 = i;
    for (int i = 0; i < NUM_CORRECTIONS; i++) {
        if (i == worst1) continue;
        if (perf.corrections[i] > perf.corrections[worst2]) worst2 = i;
    }

    // ── Position-specific correction advice ───────────────────────────────────
    if (pos == Position::SETTER) {
        static const char* setter_tips[NUM_CORRECTIONS] = {
            /* 0 Hand Setting Position  */
            "Shape your hands to the ball before contact — thumbs angled toward each other and fingers spread. "
            "Your hands are reaching for the ball slightly late; aim to have them set 15–20 cm above your forehead.",
            /* 1 Hip Rotation          */
            "Drive your hips under the ball on every set. "
            "Your upper body is compensating for reduced hip engagement, which costs consistency.",
            /* 2 Setting Window Height */
            "Contact the ball at forehead height with elbows at 90°. "
            "You are currently setting from chest level — raising your window by 10–15 cm will improve trajectory control.",
            /* 3 Wrist Follow-through  */
            "Follow through with both wrists flicking outward simultaneously. "
            "A soft wrist snap reduces topspin and accuracy on outside sets.",
            /* 4 Jump Set Timing       */
            "Time your jump so you peak just as the ball arrives. "
            "Your jump sets are initiating slightly early — pause one beat longer before leaving the floor.",
            /* 5 Jump Set Height       */
            "You have the leg strength for higher jump sets — focus on a fuller arm swing on the approach to add 5–8 cm of vertical.",
            /* 6 Platform Stability    */
            "Keep a shoulder-width base and slightly bent knees throughout the play. "
            "Your platform collapses on back-row emergency balls, which telegraphs the set.",
        };
        if (perf.corrections[worst1] > 0.35f) out << setter_tips[worst1] << " ";
        if (perf.corrections[worst2] > 0.35f) out << setter_tips[worst2] << " ";
    } else {
        static const char* hitter_tips[NUM_CORRECTIONS] = {
            /* 0 Knee Drive        */
            "Drive your trail knee forward on your approach — it creates the upward momentum that transfers into your jump.",
            /* 1 Hip Rotation      */
            "Load your hips before your shoulders on every swing. "
            "Your rotational sequence is reversing, losing power from the kinetic chain.",
            /* 2 Arm Swing Arc     */
            "Your arm swing is truncating early. Reach back further on the wind-up and let the arm follow through past your hip.",
            /* 3 Wrist Snap        */
            "Snap your wrist aggressively at contact — your hitting hand is staying too stiff, losing topspin and pace.",
            /* 4 Approach Timing   */
            "Check your four-step approach: the penultimate step should be long and low to convert horizontal into vertical. "
            "Your second-to-last step is too short.",
            /* 5 Jump Height       */
            "Plant your heels on your last step and swing both arms simultaneously upward — "
            "you are leaving 10–15 cm on the table by not fully using your arm swing.",
            /* 6 Landing Mechanics */
            "Land with both feet shoulder-width apart and immediately absorb with bent knees. "
            "Stiff landings put high shear load on your knees on every rep.",
        };
        if (perf.corrections[worst1] > 0.35f) out << hitter_tips[worst1] << " ";
        if (perf.corrections[worst2] > 0.35f) out << hitter_tips[worst2] << " ";
    }

    // ── Jump height comment ─────────────────────────────────────────────────────
    if (jump.total_jumps > 0 && jump.avg_height_cm > 0.0f) {
        int h = (int)std::round(jump.avg_height_cm);
        if (h >= 60)
            out << "Excellent jump height of " << h << " cm this session. ";
        else if (h >= 40)
            out << "Your average jump of " << h << " cm is competitive — plyometric cycles can add another 5–10 cm. ";
        else
            out << "Average jump height is " << h << " cm. Prioritize lower-body power work (box jumps, depth jumps, Bulgarian splits) in your next training block. ";
    }

    // ── Injury note ─────────────────────────────────────────────────────────────
    if (injury.jumpers_knee_level == RiskLevel::HIGH ||
        injury.jumpers_knee_level == RiskLevel::CRITICAL) {
        out << "Knee load indicators are elevated — add eccentric single-leg work (Nordic curls, decline squats) "
               "and reduce jump volume by 20% until you build patellar tendon capacity.";
    } else if (injury.acl_level == RiskLevel::HIGH ||
               injury.acl_level == RiskLevel::CRITICAL) {
        out << "ACL valgus risk is elevated — focus on landing mechanics and hip abductor strength before the next competition block.";
    }

    std::string s = out.str();
    if (s.empty())
        s = "Analyze a full video clip to receive detailed coaching feedback specific to your movement patterns.";
    // Trim trailing space
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}
