#pragma once
/*
 * game_sense_db.h — Volleyball tactical decision trees + court geometry.
 *
 * Court coordinate system (normalised, full 18m court):
 *   x : 0 = left sideline, 1 = right sideline
 *   y : 0 = YOUR baseline, 0.5 = net, 1 = OPPONENT baseline
 * Your half : y = [0, 0.5]    Opponent half : y = [0.5, 1.0]
 *
 * Standard attack positions (your side, ~0.3 m inside net):
 *   Zone 4 (OH):    x ≈ 0.15
 *   Zone 3 (MB):    x ≈ 0.50
 *   Zone 2 (Opp):   x ≈ 0.85
 *   Pipe (BR):      x ≈ 0.50, y ≈ 0.22
 */

#include "data_types.h"
#include <vector>

// ── Court geometry primitives ──────────────────────────────────────────────────
struct CourtArrow {
    float  src_x, src_y;   // normalised full-court coords
    float  dst_x, dst_y;
    unsigned int color;    // IM_COL32
    const char*  label;    // short label shown near arrow head
};

struct BlockMark {
    float x, y;           // position on opponent's side near net (y ≈ 0.52)
    float width;          // normalised width (blocker arm spread)
    const char* label;
};

struct CourtOption {
    const char*  name;          // e.g. "Line shot"
    const char*  when_to_use;   // condition that opens this option
    const char*  execution_cue; // one-line how to do it
    const char*  why_it_works;  // tactical reason
    float        success_pct;   // approximate kill % vs this situation
    CourtArrow   arrow;         // visual on court diagram
};

struct GameSituation {
    const char*  label;          // short name for UI
    const char*  description;    // what's happening
    const char*  read_cue;       // what to look for BEFORE committing
    const char*  common_mistake; // what most players do wrong here
    PlayType     related_play;   // links to Scenario tab
    // Optional block marks for the diagram
    std::vector<BlockMark> blocks;
    std::vector<CourtOption> options; // 2-4 tactical choices
};

// ── Attack-position constants (full-court y ≈ 0.48 = just your side of net) ──
static constexpr float NET_Y    = 0.48f;  // attacker at net (your side)
static constexpr float BR_Y     = 0.22f;  // back-row attacker depth
static constexpr float OPP_NET  = 0.52f;  // just opp side of net

// ── Situation database ─────────────────────────────────────────────────────────
static const GameSituation GAME_SITUATIONS[] = {

// ────────────────────────────────────────────────────────────────────────────
//  1. Zone 4 — Single blocker, cheating cross
// ────────────────────────────────────────────────────────────────────────────
{
    "Z4 vs Single Block (cross cheat)",
    "You are hitting from zone 4. The lone blocker has shifted their hands to cover cross — "
    "the line is wide open. Set is decent height, you have time.",
    "LOOK AT THE BLOCKER'S OUTSIDE HAND as you approach. "
    "If it points toward your body, line is open. Check their feet — if shuffled left, line opens.",
    "Hitting cross anyway out of habit — giving the blocker exactly what they positioned for.",
    PlayType::ATTACK_APPROACH,
    { {0.12f, OPP_NET, 0.30f, "Block"} },
    {
        {
            "Line shot", "Block is shifted to cover cross — left channel open",
            "Approach cross, swing line last second — wrist cuts over the ball.",
            "Block can't reach; libero rarely covers deep line in time.",
            72.0f,
            {0.15f, NET_Y, 0.06f, 0.92f, IM_COL32(80,200,100,255), "Line"}
        },
        {
            "Cut shot (sharp angle)", "Block overcommits — wrist cuts over",
            "Contact ball high, snap wrist sharply over top — short angle across.",
            "Forces dig deep in zone 2 even if not a kill — sets up next ball.",
            58.0f,
            {0.15f, NET_Y, 0.82f, 0.56f, IM_COL32(242,100,26,255), "Cut"}
        },
        {
            "Tool off the block", "Block is up but reaching — tool it out",
            "Aim for blocker's outside hand — hit into it at a downward angle.",
            "Ball deflects out of bounds; turns a bad option into a point.",
            55.0f,
            {0.15f, NET_Y, 0.10f, 0.53f, IM_COL32(180,80,220,255), "Tool"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  2. Zone 4 — Double block, seam between blockers
// ────────────────────────────────────────────────────────────────────────────
{
    "Z4 vs Double Block (seam open)",
    "Two blockers — middle closes to help. The seam between them is visible. "
    "Their hands aren't touching. You can see daylight between their forearms.",
    "READ hands not heads — look for the gap between their inside hands 1 m above the net. "
    "If you see sky between the wrists, the seam is real.",
    "Trying to power through two blockers — even fast balls can be deflected.",
    PlayType::ATTACK_APPROACH,
    { {0.15f, OPP_NET, 0.22f, "Block L"}, {0.28f, OPP_NET, 0.22f, "Block R"} },
    {
        {
            "Hit the seam", "Clear daylight between blockers' wrists",
            "Aim dead-center between their hands. Don't redirect — drive straight through.",
            "Splits the block — both players' hands deflect away from each other.",
            65.0f,
            {0.15f, NET_Y, 0.24f, 0.75f, IM_COL32(80,200,100,255), "Seam"}
        },
        {
            "Roll shot over the block", "Blockers are both up — short ball wins",
            "Take half the power off. Roll your wrist OVER the ball. Land it zone 3.",
            "Blockers are committed to stopping power — a soft ball in z3 is undefended.",
            62.0f,
            {0.15f, NET_Y, 0.48f, 0.58f, IM_COL32(242,100,26,255), "Roll"}
        },
        {
            "Tool off outside blocker", "Outside blocker's hand is exposed",
            "Aim slightly outside the block — hit into the exposed palm, angle down.",
            "Ball goes out of bounds off their hand — free point regardless of defense.",
            50.0f,
            {0.15f, NET_Y, 0.06f, 0.52f, IM_COL32(180,80,220,255), "Tool"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  3. Setter Dump / 2nd-contact attack
// ────────────────────────────────────────────────────────────────────────────
{
    "Setter at Net — Dump Opportunity",
    "You are the setter. The pass is tight to the net. Blockers are watching the hitters. "
    "The middle blocker has already started moving to help on the outside.",
    "READ the middle blocker's feet as you move to the ball. "
    "If they've left zone 3, you have an open lane over the net. "
    "Also read: is the libero in position? Deep libero = zone 2 short is open.",
    "Setting the ball when a dump would end the rally — passing up a free point.",
    PlayType::SET_QUICK,
    { },
    {
        {
            "One-hand tip zone 2 (setter attack)", "Middle has drifted — z2 short is open",
            "Left hand on hip for disguise. Push one finger tip over at last second.",
            "Even if it doesn't land in, it forces the other team to cover short every time.",
            70.0f,
            {0.50f, NET_Y, 0.78f, 0.57f, IM_COL32(80,200,100,255), "Tip z2"}
        },
        {
            "Two-hand push deep zone 6", "Block gap over the middle exists",
            "Hands in set position until last 0.2 s, then drive straight over.",
            "Hard to read as an attack because the mechanics look like a back set.",
            55.0f,
            {0.50f, NET_Y, 0.50f, 0.88f, IM_COL32(242,100,26,255), "Push z6"}
        },
        {
            "Jump set + setter attack combo", "Jump gives you height to see the block",
            "Jump set. If blocker doesn't jump with you — tip it. If they do — set the hitter.",
            "Forces blocker to stay honest; even if you set, you gained a tactical read.",
            48.0f,
            {0.50f, NET_Y, 0.68f, 0.56f, IM_COL32(180,80,220,255), "Jump tip"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  4. Out-of-system — setter off the net
// ────────────────────────────────────────────────────────────────────────────
{
    "Out-of-System — Bad Pass, Setter Off Net",
    "The pass has pushed the setter back from the net. They can't set a tempo ball. "
    "The block has time to organize. Your approach angle is limited.",
    "READ ball trajectory first — don't start your approach until you know where the set is going. "
    "Look at setter's body — are they squared to you or facing the other hitter?",
    "Starting approach before the setter commits — ending up under the ball with no options.",
    PlayType::ATTACK_APPROACH,
    { },
    {
        {
            "High, flat set — go power", "High set gives you time to approach fully",
            "Wait. Take a full 4-step approach even if late. "
            "High set = time to hit your full swing regardless of approach angle.",
            "Out-of-system does not mean no attack — a patient approach beats a rushed one.",
            55.0f,
            {0.15f, NET_Y, 0.72f, 0.82f, IM_COL32(80,200,100,255), "Power"}
        },
        {
            "Adjust angle — attack where block isn't", "Block sets up expecting your default angle",
            "Approach 15° wider or narrower than usual. "
            "The block reads your approach — change it and the block is wrong.",
            "Approach angle is the block's primary read — change it and their position is wrong.",
            60.0f,
            {0.22f, NET_Y, 0.15f, 0.80f, IM_COL32(242,100,26,255), "Angle shift"}
        },
        {
            "Short roll shot over net", "Block is deep — they don't expect short",
            "Contact ball at peak but take 80% of power off. Wrist rolls over.",
            "Block jumps back expecting power. Short ball drops untouched in z3.",
            58.0f,
            {0.15f, NET_Y, 0.40f, 0.58f, IM_COL32(180,80,220,255), "Short roll"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  5. Serve Receive — Float serve, targeting your position
// ────────────────────────────────────────────────────────────────────────────
{
    "Serve Receive — Float Serve Targeting You",
    "Server is targeting your zone with a float serve. "
    "Ball movement is unpredictable. You need early platform positioning.",
    "Watch the server's contact point on the ball — "
    "low contact = floats DOWN, high contact = floats ACROSS. "
    "Move feet FIRST before extending arms.",
    "Reaching for the ball with arms instead of moving feet — platform angle becomes inconsistent.",
    PlayType::SERVE_RECEIVE,
    { },
    {
        {
            "Early feet + absorb platform", "Ball is still airborne — get under early",
            "Shuffle two steps toward predicted landing spot. Platform meets ball, don't chase.",
            "Stable platform = setter gets the ball in their hands every time.",
            78.0f,
            {0.30f, 0.22f, 0.50f, 0.44f, IM_COL32(80,200,100,255), "Pass"}
        },
        {
            "Soft hands (knuckleball absorption)", "Float is moving late",
            "Give slightly at contact — arms absorb rather than deflect.",
            "Reduces overpass risk on a late-moving knuckleball by 40%.",
            72.0f,
            {0.30f, 0.22f, 0.52f, 0.44f, IM_COL32(242,100,26,255), "Absorb"}
        },
        {
            "Call off teammate (overlap)", "Both you and teammate moving to the same ball",
            "Loud call: 'MINE' early + move to center of ball trajectory.",
            "Avoids collision; communication overrides positioning.",
            80.0f,
            {0.28f, 0.18f, 0.50f, 0.44f, IM_COL32(180,80,220,255), "Call"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  6. Block Read — Watch setter hands
// ────────────────────────────────────────────────────────────────────────────
{
    "Block — Reading the Setter",
    "You are a middle blocker. The setter has the ball. Your job is to commit late, "
    "not early. Hold your position until the setter's hands make contact.",
    "WATCH the setter's HIPS, not their eyes. "
    "Hips facing antenna = outside set. Hips square to net = quick middle. "
    "Don't watch the setter's head — it's used for deception.",
    "Jumping before setter contacts ball — landing as the hitter contacts = zero block.",
    PlayType::BLOCK_READ,
    { },
    {
        {
            "Hold + close on commit", "Setter hips rotate — you know the target",
            "Hold neutral until hips commit. Take ONE lateral step then jump.",
            "One step is faster than two — you arrive as the ball does.",
            68.0f,
            {0.50f, NET_Y, 0.15f, NET_Y, IM_COL32(80,200,100,255), "Close"}
        },
        {
            "Penetrate hands over net", "Blocker jumps with hitter — hands past net plane",
            "As you jump, push hands OVER the net centerline — not just up, but forward.",
            "Hands past center reduce attack angle from 30° to under 10°.",
            72.0f,
            {0.50f, NET_Y, 0.50f, 0.54f, IM_COL32(242,100,26,255), "Penetrate"}
        },
        {
            "Soft block — angle outside hand", "Hitter has better angle than your position",
            "Angle your OUTSIDE hand palm-down at 45°. Don't jump high — redirect.",
            "Ball deflects out of bounds. Low-risk alternative when out of position.",
            52.0f,
            {0.45f, NET_Y, 0.06f, 0.52f, IM_COL32(180,80,220,255), "Deflect"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  7. Transition — you just dug, now attack
// ────────────────────────────────────────────────────────────────────────────
{
    "Transition Attack After Dig",
    "Your team dug the ball. Setter is running the second ball. You just recovered from defense. "
    "Your approach position and timing are compromised.",
    "After digging, IMMEDIATELY look for the setter's position. "
    "Are they in system? If yes, anticipate your set zone and start moving. "
    "Don't watch your dig — trust it and move.",
    "Watching the dig travel instead of starting the approach — too late to get a full swing.",
    PlayType::ATTACK_APPROACH,
    { },
    {
        {
            "Abbreviated approach (2-step)", "No time for 4-step — take 2 explosive steps",
            "Right-left (for right-hander). Short but explosive. "
            "It's 85% of a full jump — better than no jump.",
            "Two explosive steps generate most of the vertical momentum of a full approach.",
            60.0f,
            {0.15f, 0.30f, 0.15f, NET_Y, IM_COL32(80,200,100,255), "Abbrev."}
        },
        {
            "Back-row attack if setter off net", "Setter can't reach net — back row available",
            "If setter is deep, signal you want the pipe. "
            "Approach from zone 6 — adds unpredictability.",
            "Block must shift to middle to cover back-row — opens antenna for hitters.",
            52.0f,
            {0.50f, BR_Y, 0.35f, 0.75f, IM_COL32(242,100,26,255), "Pipe"}
        },
        {
            "Emergency tip (setter too deep)", "No hitter can get there — tip it yourself",
            "If nobody can attack, the setter should tip or dump. "
            "Low-risk point attempt beats an uncontrolled free ball.",
            "A controlled free ball at 45% is better than an uncontrolled one at 10%.",
            45.0f,
            {0.50f, NET_Y, 0.50f, 0.60f, IM_COL32(180,80,220,255), "Tip"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  8. Serve — targeting weakest passer
// ────────────────────────────────────────────────────────────────────────────
{
    "Serve — Identify the Weakest Passer",
    "You are serving. Before you toss, read the opponent's passing formation. "
    "Find the most exposed zone and the player who looks least comfortable.",
    "Look at feet before they set up — nervous players shift weight back. "
    "Look at the setter's starting position — serves that push the setter late "
    "limit their tempo options.",
    "Serving to a comfortable player because it's the safe option — giving away a free ball.",
    PlayType::SERVE_RECEIVE,
    { },
    {
        {
            "Float to the seam", "Gap between two passers — nobody owns it",
            "Short float to the boundary between zone 5 and 6. "
            "Both players hesitate — communication breakdown.",
            "Seam serves force communication — the hardest skill to rehearse under pressure.",
            62.0f,
            {0.50f, 0.02f, 0.22f, 0.85f, IM_COL32(80,200,100,255), "Seam"},
        },
        {
            "Jump serve at zone 1 (setter's feet)", "Force the setter to pass before setting",
            "Target right behind the setter's starting position. "
            "They must pass first — no time to reach the net properly.",
            "Setter passing their own serve is the worst-case scenario for the other team.",
            68.0f,
            {0.50f, 0.02f, 0.85f, 0.72f, IM_COL32(242,100,26,255), "Z1 feet"}
        },
        {
            "Short float zone 5-6 boundary (libero movement)", "Target seam to create movement",
            "Float drops short forcing forward movement + shuffle. "
            "Libero running into the ball loses platform stability.",
            "Running platform loses 30% angle accuracy vs. stationary platform (Sheppard 2010).",
            55.0f,
            {0.50f, 0.02f, 0.28f, 0.62f, IM_COL32(180,80,220,255), "Short Z5"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
//  9. Setter — Read the block, choose the set
// ────────────────────────────────────────────────────────────────────────────
{
    "SETTER: Read Block — Which Hitter to Set",
    "You have a good pass. Three hitters available. Block is organized but you can read "
    "which blocker is late or mis-positioned before your hands touch the ball.",
    "WATCH the middle blocker's feet during the pass. If they're moving toward zone 4, "
    "the right-side blocker is alone — set a quick middle or a tight back set. "
    "Keep your hips SQUARE to net until the last 0.1s — don't telegraph with your shoulders.",
    "Telegraphing the set with your shoulder or eyes early — block closes before hitter arrives.",
    PlayType::SET_QUICK,
    { },
    {
        {
            "Quick set to middle (A or B)", "Middle blocker is late closing",
            "Keep hands up, drive ball out in front of body. "
            "High hands + early release = quicker tempo than the block can track.",
            "A quick set travels 1.5 m in under 0.4 s — blocker cannot close from Z4.",
            74.0f,
            {0.50f, NET_Y, 0.50f, 0.53f, IM_COL32(80,200,100,255), "Quick"}
        },
        {
            "Back set to opposite (deceptive)", "OH blocker is cheating toward middle",
            "Square hips to net, hands contact ball square, then PUSH backward not forward. "
            "The push direction is the only tell — delay it as long as possible.",
            "Hip square to net = blocker cannot read direction until hand push. Rezende average: 0.08s tell.",
            68.0f,
            {0.50f, NET_Y, 0.85f, NET_Y, IM_COL32(242,100,26,255), "Back"}
        },
        {
            "Outside set (safe option)", "Quick middle is covered, back set risk is high",
            "High set, zone 4 — give your OH time and a good ball above the net. "
            "A bad quick is worse than a safe outside.",
            "When in doubt: high, outside, let your best hitter work. 58% kill in good position.",
            58.0f,
            {0.50f, NET_Y, 0.15f, NET_Y, IM_COL32(180,80,220,255), "OH"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
// 10. Setter — Jump set decision: when to jump vs. stand
// ────────────────────────────────────────────────────────────────────────────
{
    "SETTER: Jump Set vs. Hand Set Decision",
    "You're in position at the net. Pass is comfortable. You can choose to jump set or "
    "stand. Jump sets change block timing, show pass quality to opponents, and let you see "
    "over the block — but they cost 0.1–0.3 s of set reaction time.",
    "READ the block's jump timing. If their middle blocker is already off the ground, "
    "stand and set — your jump adds nothing. If they're flat-footed, jump to force them "
    "to react to YOUR timing instead of the hitter's.",
    "Always jump setting regardless of pass quality — on a tight pass, a jump set risks a "
    "net touch or overset.",
    PlayType::SET_JUMP,
    { },
    {
        {
            "Jump set — see over the block", "Pass is comfortable, block is flat-footed",
            "Plant, jump, and release the ball at your highest comfortable point. "
            "You see the full block from above — set away from hands.",
            "Seeing the block from height gives 0.15s extra decision time vs. standing set.",
            70.0f,
            {0.50f, NET_Y, 0.50f, 0.54f, IM_COL32(80,200,100,255), "Jump set"}
        },
        {
            "Stand and set — tight pass", "Pass is inside 1m or off the net",
            "Two feet planted, drive the set with your legs and core — not just wrists. "
            "Standing gives maximum hand control on a difficult ball.",
            "Wrist-only setting loses 30% direction accuracy. Leg drive = consistent release.",
            65.0f,
            {0.50f, NET_Y, 0.50f, 0.54f, IM_COL32(242,100,26,255), "Stand"}
        },
        {
            "Single-leg jump — adjust on tight pass", "Ball is slightly off-line, need lateral reach",
            "One-foot takeoff lets you reach 30 cm wider than a standing set. "
            "Jump off outside foot, reach across body.",
            "Single-leg covers more court but reduces set accuracy — only for pass quality 2/5.",
            54.0f,
            {0.50f, NET_Y, 0.20f, NET_Y, IM_COL32(180,80,220,255), "1-leg"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
// 11. Setter — Setter dump: read when the block is out of system
// ────────────────────────────────────────────────────────────────────────────
{
    "SETTER: Setter Dump — Reading the Opportunity",
    "The opponent's block is late or the middle blocker followed your quick hitter. "
    "Zone 3 (directly in front of you) is open. A setter dump (tip or push) can score "
    "directly — but a failed dump gives free ball.",
    "WATCH the middle blocker: if they step toward zone 4 before you touch the ball, "
    "zone 3 is empty. Look for the defensive zone 2 player — if they're deep, tip short. "
    "Never dump on a tight pass — hand position gives it away.",
    "Dumping predictably on 2nd ball early in the set — opponent learns and covers.",
    PlayType::SET_BACK,
    { },
    {
        {
            "Push dump — aggressive placement", "Zone 3 is open, middle blocker chased quick",
            "Jump, fake set motion, push with one hand over the block. "
            "Attack from the setter position — full arm extension, not a tip.",
            "A pushed dump travels at attack speed — zone 6 defender cannot cover in time.",
            64.0f,
            {0.50f, NET_Y, 0.50f, 0.60f, IM_COL32(80,200,100,255), "Push"}
        },
        {
            "Soft tip to zone 2", "Right-side blocker is late, defender is deep",
            "Short tip over the net to the space the right-side blocker vacated. "
            "No more than 1 m past the net.",
            "Zone 2 is the least-defended area when the opposite is on the right pin.",
            60.0f,
            {0.50f, NET_Y, 0.85f, 0.58f, IM_COL32(242,100,26,255), "Tip Z2"}
        },
        {
            "Hold and set normally", "Dump opportunity is marginal — don't force it",
            "If the read isn't clear, set your best hitter. A dump you're unsure about "
            "is a free ball. Use this option when middle has NOT moved.",
            "Setter discipline = only dump when 80%+ confident. Patience is a skill.",
            78.0f,
            {0.50f, NET_Y, 0.15f, NET_Y, IM_COL32(180,80,220,255), "Hold"}
        },
    }
},

// ────────────────────────────────────────────────────────────────────────────
// 12. Setter — Run offense: read pass quality → choose tempo
// ────────────────────────────────────────────────────────────────────────────
{
    "SETTER: Pass Quality → Tempo Decision",
    "The serve is in the air. As the passer contacts the ball, you're already reading "
    "pass trajectory. Your tempo decision should be MADE before the ball reaches you — "
    "the best setters pre-commit to their first option and only check out if forced.",
    "READ the arc of the pass: flat low pass = use it for quick tempo. High pass = "
    "you have time but so does the block — run a combination. Off-pass = conservative, "
    "high set to your best hitter only.",
    "Waiting to see the pass before deciding — by the time you decide, it's too late for tempo.",
    PlayType::SET_QUICK,
    { },
    {
        {
            "Perfect pass — run combination", "Pass is near setter target, knee-height",
            "Pre-set your first option (quick middle). Check the middle blocker's position. "
            "If they bite, back set. If not, deliver the quick.",
            "World-class setters pre-commit to 2 options, not 1 — the check takes 0.05s.",
            72.0f,
            {0.50f, NET_Y, 0.50f, 0.54f, IM_COL32(80,200,100,255), "Combo"}
        },
        {
            "High pass — 5-1 rotation, high outside", "Pass is above head height",
            "On a high pass your quick timing is gone. Set high to zone 4. "
            "Use the extra time to read the block position carefully for your OH.",
            "High pass kills quick timing — don't fight it. Work with what you have.",
            63.0f,
            {0.50f, NET_Y, 0.15f, NET_Y, IM_COL32(242,100,26,255), "High OH"}
        },
        {
            "Off pass — emergency high set", "Pass is tight, away from target",
            "Get to the ball fast. Two-foot plant if possible. Set HIGH — 3m+ arc. "
            "Your OH needs time. Call 'free' if needed so hitters know.",
            "Off-pass + quick attempt = shanked set. High arc buys time for hitters to adjust.",
            55.0f,
            {0.50f, 0.38f, 0.15f, 0.52f, IM_COL32(180,80,220,255), "Emergency"}
        },
    }
},

}; // end GAME_SITUATIONS

static constexpr int NUM_SITUATIONS = (int)(sizeof(GAME_SITUATIONS)/sizeof(GAME_SITUATIONS[0]));

// Returns indices into GAME_SITUATIONS sorted by relevance for a given position.
// Setter: setter-specific situations first, then universal, attacker-specific last.
static std::vector<int> get_situation_order(Position pos) {
    std::vector<int> result;
    if (pos == Position::SETTER) {
        // Setter-first order: setter reads (8-11), then universal (4=serve recv, 7=serve, 5=out-of-system), then attack
        for (int i = 8; i < NUM_SITUATIONS; i++) result.push_back(i);
        result.push_back(4); result.push_back(7); result.push_back(3);
        result.push_back(5); result.push_back(0); result.push_back(1); result.push_back(2); result.push_back(6);
    } else if (pos == Position::LIBERO || pos == Position::DEFENSIVE_SPECIALIST) {
        result.push_back(4); result.push_back(7); result.push_back(5);
        result.push_back(3); result.push_back(6); result.push_back(0); result.push_back(1); result.push_back(2);
        for (int i = 8; i < NUM_SITUATIONS; i++) result.push_back(i);
    } else {
        // Attackers: attack situations first
        result.push_back(0); result.push_back(1); result.push_back(2);
        result.push_back(3); result.push_back(6); result.push_back(4); result.push_back(7); result.push_back(5);
        for (int i = 8; i < NUM_SITUATIONS; i++) result.push_back(i);
    }
    return result;
}

// Returns the ordered-index (into get_situation_order()) of the best matching situation
// for a given detected play type and position.
static int find_situation_for_play(PlayType pt, Position pos) {
    auto order = get_situation_order(pos);
    // First pass: exact related_play match
    for (int i = 0; i < (int)order.size(); i++) {
        if (GAME_SITUATIONS[order[i]].related_play == pt) return i;
    }
    return 0;  // fallback: first situation
}
