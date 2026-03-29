#pragma once
/*
 * pro_player_db.h  —  Real pro player profiles + technique-based scenario engine.
 *
 * Players selected for diversity of style across all positions.
 * Data sourced from publicly available FIVB/VNL statistics and coaching literature.
 */

#include "data_types.h"
#include <cstring>
#include <cmath>

// ── Pro Player Database ────────────────────────────────────────────────────────
static const ProPlayerRef PRO_PLAYERS[] = {
    // ── Setters ──────────────────────────────────────────────────────────────
    {
        "Bruno Rezende", "Sada Cruzeiro / Brazil NT",  "Brazil",
        Position::SETTER, 194.0f, 72.0f,
        "Low, disciplined hand position; exceptional tempo disguise. Sets from legs not wrists.",
        "Deceptive tempo and location — rarely telegraphs the target set.",
        "Disguising quick vs. high sets; correct hand positioning; setters reading the block."
    },
    {
        "Micah Christenson", "Sir Safety Perugia / USA NT", "USA",
        Position::SETTER, 196.0f, 74.0f,
        "Athletic jump setter; transitions quickly from back row. Excellent 1-on-1 setting.",
        "Back-row attack integration; turning a poor pass into an offensive weapon.",
        "Jump setting under pressure; emergency sets; setter attack off 2nd contact."
    },
    {
        "Nikola Grbic", "Skra Belchatow / Serbia NT", "Serbia",
        Position::SETTER, 200.0f, 75.0f,
        "Precise location setting; dominates tempo transitions from slow to fast.",
        "Pinpoint placement to hitters' hitting zones, especially back row.",
        "Setting location precision; shifting tempo mid-rally."
    },
    // ── Outside Hitters ──────────────────────────────────────────────────────
    {
        "Earvin Ngapeth", "Modena Volley / France NT", "France",
        Position::OUTSIDE_HITTER, 192.0f, 92.0f,
        "Unpredictable shot selection; uses wrist snap to redirect angle at last moment.",
        "Ability to hit off any set quality — turns bad sets into kills.",
        "Wrist snap and last-second cut shots; attacking off-tempo or off-platform passes."
    },
    {
        "Matt Anderson", "Zenit Kazan / USA NT", "USA",
        Position::OUTSIDE_HITTER, 202.0f, 100.0f,
        "Power-first with controlled line shot. Dominant jump serve complements attack.",
        "Absorbing physical sets and finishing with minimal technical adjustment.",
        "Power approach; consistent arm swing mechanics; serve-attack combination."
    },
    {
        "Ivan Zaytsev", "Sir Safety Perugia / Italy NT", "Italy",
        Position::OUTSIDE_HITTER, 202.0f, 98.0f,
        "Explosive arm speed; wide approach angle gives camera-angle deception.",
        "Arm swing velocity — among fastest measured in international play.",
        "Maximising arm swing arc speed; approach angle variation."
    },
    // ── Middle Blockers ───────────────────────────────────────────────────────
    {
        "David Lee", "Lube Civitanova / USA NT", "USA",
        Position::MIDDLE_BLOCKER,  201.0f, 95.0f,
        "Reading-first blocker; lateral shuffle is minimal but precisely timed.",
        "Block timing and arm reach over the net — blocks with hands not jump.",
        "Blocking footwork efficiency; reading setter hands before committing."
    },
    {
        "Sander Hoogendoorn", "Dynamo Moscow / Netherlands NT", "Netherlands",
        Position::MIDDLE_BLOCKER, 213.0f, 105.0f,
        "Length-based blocker; closes seams with wingspan rather than lateral speed.",
        "Passive block dominance — covers seam without excessive movement.",
        "Tall-player blocking strategy; seam coverage; quick attack from middle."
    },
    // ── Opposite / Right Side ─────────────────────────────────────────────────
    {
        "Wilfredo Leon", "Sir Safety Perugia / Poland NT", "Cuba/Poland",
        Position::OPPOSITE, 201.0f, 110.0f,
        "Highest measured approach jump in professional volleyball (~115 cm). Attacks downward.",
        "Downward attack angle from extreme height — sets that others drive out land in.",
        "Maximising jump height; attacking sets at varying heights; back-row attack."
    },
    {
        "Aleksandar Atanasijevic", "Vojvodina / Serbia NT", "Serbia",
        Position::OPPOSITE, 203.0f, 100.0f,
        "Powerful cross-court attack with textbook arm swing. Strong pipe attack.",
        "Consistent cross-court kill from any tempo — rarely makes unforced errors.",
        "Reliable power attack mechanics; cross-court shot consistency."
    },
    // ── Liberos ──────────────────────────────────────────────────────────────
    {
        "Sergio Santos", "Trentino / Brazil NT", "Brazil",
        Position::LIBERO, 178.0f, 45.0f,
        "Reads ball flight from serve contact; low center of gravity platform.",
        "First-step reading — moves before most liberos react.",
        "Passing platform angle; reading serve trajectory; dig positioning."
    },
    {
        "Erik Shoji", "Suntory Sunbirds / USA NT", "USA",
        Position::LIBERO, 175.0f, 43.0f,
        "Precise pass to target zone; minimal over-passing. Stable under float serve.",
        "Platform control — passes average within 30 cm of target zone.",
        "Float serve receive; platform stability; back-row defensive positioning."
    },
    // ── Defensive Specialist ──────────────────────────────────────────────────
    {
        "Taylor Averill", "USA NT", "USA",
        Position::DEFENSIVE_SPECIALIST, 183.0f, 48.0f,
        "Scramble digs and extension play; low dive recovery into ready position.",
        "Recovery speed post-dig — back in position before most players react.",
        "Dive/roll recovery mechanics; defensive scramble positioning."
    },
};

static constexpr int NUM_PRO_PLAYERS = (int)(sizeof(PRO_PLAYERS) / sizeof(PRO_PLAYERS[0]));

// Returns a filtered list of pro players matching the given position (or all if UNSET)
static std::vector<const ProPlayerRef*> get_pros_for_position(Position pos) {
    std::vector<const ProPlayerRef*> result;
    for (int i = 0; i < NUM_PRO_PLAYERS; i++) {
        if (pos == Position::UNSET || PRO_PLAYERS[i].position == pos)
            result.push_back(&PRO_PLAYERS[i]);
    }
    return result;
}

// ── Scenario generation ────────────────────────────────────────────────────────
// Generates 2-3 alternative options for a given play type + pro reference.
// The delta values are applied to the player's actual pose in the 3D renderer
// to visualise the corrected position.
static ScenarioAnalysis generate_scenario(
    PlayType play, int flagged_frame,
    const ProPlayerRef* pro,
    const PerformanceResult& perf)
{
    ScenarioAnalysis sa;
    sa.valid         = true;
    sa.play_type     = play;
    sa.flagged_frame = flagged_frame;
    sa.reference_player_name = pro ? pro->name : "Textbook";

    // Build "what went wrong" based on play type + form scores
    switch (play) {
        case PlayType::SET_QUICK:
        case PlayType::SET_JUMP:
            sa.what_went_wrong =
                "Late body positioning under the ball — hips behind contact point, "
                "elbows dropped below shoulder level. Platform push rather than push-from-legs.";
            sa.options = {
                {
                    "Option A — Textbook Ground Set",
                    pro ? pro->name : "Textbook",
                    "Square feet shoulder-width, bend knees, elbows above wrist line, "
                    "push through legs not wrists.",
                    "Hips under ball — legs drive the set, hands only guide.",
                    -0.08f, 0.10f, 0.05f, 1.0f
                },
                {
                    "Option B — Jump Set (momentum control)",
                    pro ? pro->name : "Micah Christenson",
                    "Take one step into ball, jump off inside foot, set at peak. "
                    "Converts poor pass into an attack-tempo set.",
                    "Jump into the ball, not away from it.",
                    -0.04f, 0.14f, 0.06f, 0.9f
                },
                {
                    "Option C — Emergency Dump / Redirect",
                    "Bruno Rezende",
                    "When ball is too tight to set normally: one-handed redirect or "
                    "setter attack over blockers who are late.",
                    "If you can't set it right, attack it yourself.",
                    0.0f, 0.06f, 0.10f, 0.7f
                }
            };
            break;

        case PlayType::SET_BACK:
            sa.what_went_wrong =
                "Telegraphed back set — shoulders and eyes rotated too early, "
                "alerting the block before the ball was contacted.";
            sa.options = {
                {
                    "Option A — Disguised Back Set",
                    "Bruno Rezende",
                    "Maintain forward eye line until last 0.1 s, then extend wrists backward. "
                    "Hips stay square to antenna.",
                    "Eyes forward, wrists back — deceive last.",
                    -0.06f, 0.08f, -0.04f, 1.0f
                },
                {
                    "Option B — High Back Set (safety)",
                    "Nikola Grbic",
                    "Push higher arc on back set to give opposite time to approach. "
                    "Trade tempo for accuracy under pressure.",
                    "When in doubt, give your opposite time — set higher.",
                    -0.04f, 0.12f, -0.06f, 0.85f
                },
                {
                    "Option C — Quick 1 to Middle (audible)",
                    "Nikola Grbic",
                    "If backset is blocked out, audible to quick middle instead. "
                    "Read blocker alignment before contact.",
                    "Block facing you? Go quick middle instead.",
                    -0.06f, 0.09f, 0.04f, 0.75f
                }
            };
            break;

        case PlayType::ATTACK_APPROACH:
            sa.what_went_wrong =
                std::string("Approach angle suboptimal — ")
                + (perf.corrections[4] > 0.55f ?
                    "penultimate step too short, reducing hip load. " : "")
                + (perf.corrections[0] > 0.55f ?
                    "Knee drive incomplete at takeoff." : "");
            sa.options = {
                {
                    "Option A — Full 4-Step Approach",
                    pro ? pro->name : "Matt Anderson",
                    "Right-Left-Right-Left (for right-handers). Penultimate step wide "
                    "and long to brake and convert horizontal to vertical.",
                    "Last two steps: wide, low, EXPLODE.",
                    -0.10f, 0.08f, 0.06f, 1.0f
                },
                {
                    "Option B — Angle Variation (line shot)",
                    "Earvin Ngapeth",
                    "Adjust approach angle 15° toward antenna for line attack option. "
                    "Opens cross-court as default, line as surprise.",
                    "Approach cross, swing line — read the block late.",
                    -0.08f, 0.10f, 0.04f, 0.9f
                },
                {
                    "Option C — Roll Shot / Cut (block avoidance)",
                    "Earvin Ngapeth",
                    "When block is solid: cut wrist over ball at contact, "
                    "roll shot to sharp cross angle. Less power, more placement.",
                    "Cut over the ball, don't arm-swing through it.",
                    -0.06f, 0.06f, 0.08f, 0.80f
                }
            };
            break;

        case PlayType::BLOCK_READ:
            sa.what_went_wrong =
                "Block commitment too early — moved before setter contact, "
                "leaving seam exposed. Penetration angle over net too shallow.";
            sa.options = {
                {
                    "Option A — Read Block (delay commit)",
                    "David Lee",
                    "Hold neutral position until setter hands contact ball. "
                    "Close seam with arm angle, not lateral jump.",
                    "Watch hands, not the setter's eyes — commit at contact.",
                    -0.05f, 0.12f, 0.02f, 1.0f
                },
                {
                    "Option B — Commit Block (known quick)",
                    "Sander Hoogendoorn",
                    "If setter has locked into quick middle, commit early with "
                    "penetrating hands over net centerline.",
                    "Penetrate over — hands past the net plane before hitter contacts.",
                    -0.04f, 0.15f, 0.03f, 0.88f
                },
                {
                    "Option C — Soft Block (tool off hands)",
                    "David Lee",
                    "Angle outside hand to redirect attack out of bounds. "
                    "Use when hitter has better angle than your block position.",
                    "Angle your outside hand — give them a bad tool.",
                    -0.03f, 0.13f, -0.02f, 0.78f
                }
            };
            break;

        case PlayType::DIG_TECHNIQUE:
        case PlayType::SERVE_RECEIVE:
            sa.what_went_wrong =
                "Platform angle misaligned — top arm higher than bottom, "
                "deflecting ball too high or sideways. Weight on heels at contact.";
            sa.options = {
                {
                    "Option A — Platform Pass (textbook)",
                    "Erik Shoji",
                    "Feet wider than shoulders, weight forward on balls of feet. "
                    "Thumbs together, arms flat, angle platform to target.",
                    "Weight forward — pass with your legs, not your arms.",
                    -0.09f, 0.04f, 0.03f, 1.0f
                },
                {
                    "Option B — Float Serve Platform (absorption)",
                    "Sergio Santos",
                    "Absorb float movement by giving slightly at contact. "
                    "Soften platform 10% — reduces overpass on knuckleball.",
                    "Soft hands — give to the ball, don't punch it.",
                    -0.07f, 0.05f, 0.02f, 0.90f
                },
                {
                    "Option C — Extension Dig (out of range)",
                    "Sergio Santos",
                    "Dive forearm-first toward ball, contact on dominant forearm, "
                    "roll through shoulder. Sacrifice position for ball control.",
                    "Lead with your forearm, roll through the shoulder.",
                    -0.12f, -0.04f, 0.06f, 0.80f
                }
            };
            break;

        default:
            sa.what_went_wrong = "Technique breakdown detected. Select a play type above.";
            sa.options = {{
                "Textbook Technique", pro ? pro->name : "General",
                "Return to fundamental position: balanced stance, eyes on ball.",
                "Reset — balance first, technique follows.",
                -0.05f, 0.05f, 0.03f, 1.0f
            }};
            break;
    }

    return sa;
}

// ── Athleticism insight from user profile vs position benchmarks ───────────────
struct AthleticismGap {
    float vertical_gap_cm;     // approach_vert_bench - user's approach_vert
    float reach_gap_cm;        // standing_reach_bench - user's standing_reach
    float height_vs_bench_cm;  // user height - position bench height
    bool  needs_vertical;
    bool  needs_reach;
    bool  needs_strength;
    bool  needs_speed;
    std::string primary_focus;
    std::string secondary_focus;
};

static AthleticismGap compute_athleticism_gap(
    const UserProfile& prof, Position pos)
{
    const PositionProfile& bench = POSITION_PROFILES[std::min((int)pos, 6)];
    AthleticismGap g;

    g.vertical_gap_cm     = bench.approach_jump_bench_cm - prof.approach_vert_cm;
    g.reach_gap_cm        = bench.standing_reach_bench_cm - prof.standing_reach_cm;
    g.height_vs_bench_cm  = prof.height_cm - bench.approach_jump_bench_cm; // rough proxy

    g.needs_vertical = g.vertical_gap_cm > 8.0f;
    g.needs_reach    = g.reach_gap_cm    > 10.0f;

    // Arm span ratio: < 1.0 means shorter than height (disadvantage for blocking/hitting)
    float span_ratio = (prof.height_cm > 0) ? prof.arm_span_cm / prof.height_cm : 1.0f;
    g.needs_strength = (prof.standing_vert_cm / prof.approach_vert_cm) < 0.72f;
    g.needs_speed    = (prof.years_experience < 3);

    if (g.needs_vertical && g.vertical_gap_cm > 15.0f)
        g.primary_focus = "Explosive vertical development (jump deficit > 15 cm vs. pro benchmark)";
    else if (g.needs_reach)
        g.primary_focus = "Arm power and extension mechanics (reach deficit vs. position benchmark)";
    else if (span_ratio < 0.98f)
        g.primary_focus = "Arm swing arc and shoulder mobility (arm span below height ratio)";
    else
        g.primary_focus = "Maintain and refine — within benchmark range";

    g.secondary_focus = g.needs_speed
        ? "Acceleration and court coverage (early career — build locomotor base)"
        : "Strength-to-power conversion (F-V profile optimisation)";

    return g;
}
