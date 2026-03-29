#pragma once
/*
 * coaching_engine.h — Generates plain-English coaching feedback from analysis data.
 *
 * Always available offline via templates.
 * Optionally upgrades to Claude API if an API key is configured.
 *
 * API key stored at: %APPDATA%\VolleyballAnalyzer\config.ini
 */

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

#include "data_types.h"
#include <nlohmann/json.hpp>
#include <string>
#include <sstream>
#include <fstream>
#include <cmath>

// ── Config file helpers ────────────────────────────────────────────────────────
static std::string coaching_config_path() {
    char buf[MAX_PATH] = {};
    GetEnvironmentVariableA("APPDATA", buf, MAX_PATH);
    return std::string(buf) + "\\VolleyballAnalyzer\\config.ini";
}

static std::string get_api_key() {
    std::ifstream f(coaching_config_path());
    if (!f.is_open()) return "";
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("api_key=", 0) == 0) {
            std::string key = line.substr(8);
            // Trim whitespace/CR
            while (!key.empty() && (key.back() == '\r' || key.back() == '\n' || key.back() == ' '))
                key.pop_back();
            return key;
        }
    }
    return "";
}

static void save_api_key(const std::string& key) {
    char buf[MAX_PATH] = {};
    GetEnvironmentVariableA("APPDATA", buf, MAX_PATH);
    std::string dir = std::string(buf) + "\\VolleyballAnalyzer";
    CreateDirectoryA(dir.c_str(), NULL);
    std::ofstream f(dir + "\\config.ini");
    if (f.is_open()) f << "api_key=" << key << "\n";
}

// ── Template-based coaching (offline, always available) ───────────────────────
static std::string generate_coaching_text(
    const PerformanceResult& perf,
    const JumpMetrics&       jump,
    const InjuryRiskResult&  injury,
    Position                 pos)
{
    std::ostringstream out;

    float avg = (perf.power_score + perf.height_score + perf.form_score) / 3.0f;
    if (avg >= 0.80f)
        out << "Your overall form is strong — this session shows solid mechanics. ";
    else if (avg >= 0.60f)
        out << "Your fundamentals are developing well with room to sharpen a few key details. ";
    else
        out << "Focus on the foundational corrections below — consistent, deliberate repetition will accelerate your improvement. ";

    int worst1 = 0, worst2 = 1;
    for (int i = 1; i < NUM_CORRECTIONS; i++)
        if (perf.corrections[i] > perf.corrections[worst1]) worst1 = i;
    for (int i = 0; i < NUM_CORRECTIONS; i++) {
        if (i == worst1) continue;
        if (perf.corrections[i] > perf.corrections[worst2]) worst2 = i;
    }

    if (pos == Position::SETTER) {
        static const char* setter_tips[NUM_CORRECTIONS] = {
            "Shape your hands to the ball before contact — thumbs angled toward each other and fingers spread. "
            "Your hands are reaching for the ball slightly late; aim to have them set 15-20 cm above your forehead.",
            "Drive your hips under the ball on every set. "
            "Your upper body is compensating for reduced hip engagement, which costs consistency.",
            "Contact the ball at forehead height with elbows at 90 degrees. "
            "You are currently setting from chest level — raising your window by 10-15 cm will improve trajectory control.",
            "Follow through with both wrists flicking outward simultaneously. "
            "A soft wrist snap reduces topspin and accuracy on outside sets.",
            "Time your jump so you peak just as the ball arrives. "
            "Your jump sets are initiating slightly early — pause one beat longer before leaving the floor.",
            "You have the leg strength for higher jump sets — focus on a fuller arm swing on the approach to add 5-8 cm of vertical.",
            "Keep a shoulder-width base and slightly bent knees throughout the play. "
            "Your platform collapses on back-row emergency balls, which telegraphs the set.",
        };
        if (perf.corrections[worst1] > 0.35f) out << setter_tips[worst1] << " ";
        if (perf.corrections[worst2] > 0.35f) out << setter_tips[worst2] << " ";
    } else {
        static const char* hitter_tips[NUM_CORRECTIONS] = {
            "Drive your trail knee forward on your approach — it creates the upward momentum that transfers into your jump.",
            "Load your hips before your shoulders on every swing. "
            "Your rotational sequence is reversing, losing power from the kinetic chain.",
            "Your arm swing is truncating early. Reach back further on the wind-up and let the arm follow through past your hip.",
            "Snap your wrist aggressively at contact — your hitting hand is staying too stiff, losing topspin and pace.",
            "Check your four-step approach: the penultimate step should be long and low to convert horizontal into vertical. "
            "Your second-to-last step is too short.",
            "Plant your heels on your last step and swing both arms simultaneously upward — "
            "you are leaving 10-15 cm on the table by not fully using your arm swing.",
            "Land with both feet shoulder-width apart and immediately absorb with bent knees. "
            "Stiff landings put high shear load on your knees on every rep.",
        };
        if (perf.corrections[worst1] > 0.35f) out << hitter_tips[worst1] << " ";
        if (perf.corrections[worst2] > 0.35f) out << hitter_tips[worst2] << " ";
    }

    if (jump.total_jumps > 0 && jump.avg_height_cm > 0.0f) {
        int h = (int)std::round(jump.avg_height_cm);
        if (h >= 60)
            out << "Excellent jump height of " << h << " cm this session. ";
        else if (h >= 40)
            out << "Your average jump of " << h << " cm is competitive — plyometric cycles can add another 5-10 cm. ";
        else
            out << "Average jump height is " << h << " cm. Prioritize lower-body power work (box jumps, depth jumps, Bulgarian splits) in your next training block. ";
    }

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
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

// ── Claude API coaching ────────────────────────────────────────────────────────
static std::string build_coaching_prompt(
    const PerformanceResult& perf,
    const JumpMetrics&       jump,
    const InjuryRiskResult&  injury,
    Position                 pos)
{
    std::ostringstream p;
    p << "You are a professional volleyball coach giving feedback after reviewing an athlete's session data. "
         "Write 3-5 sentences of specific, actionable coaching advice. "
         "Be direct and conversational. No bullet points or headers.\n\n";
    p << "Position: " << position_name(pos) << "\n";
    p << "Form score: "   << (int)(perf.form_score   * 100) << "%\n";
    p << "Power score: "  << (int)(perf.power_score  * 100) << "%\n";
    p << "Height score: " << (int)(perf.height_score * 100) << "%\n";
    for (int i = 0; i < NUM_CORRECTIONS; i++) {
        if (perf.corrections[i] > 0.30f)
            p << correction_name(pos, i) << ": "
              << (int)(perf.corrections[i] * 100) << "% correction needed\n";
    }
    if (jump.total_jumps > 0)
        p << "Average jump height: " << (int)jump.avg_height_cm << " cm over "
          << jump.total_jumps << " jumps\n";
    if (injury.jumpers_knee_level != RiskLevel::LOW)
        p << "Injury flag: " << risk_label(injury.jumpers_knee_level) << " jumper's knee risk\n";
    if (injury.acl_level != RiskLevel::LOW)
        p << "Injury flag: " << risk_label(injury.acl_level) << " ACL risk\n";
    return p.str();
}

// Calls claude-haiku-4-5 via WinHTTP. Returns "" on any error (caller uses template fallback).
static std::string call_claude_api(const std::string& api_key, const std::string& prompt) {
    if (api_key.empty()) return "";

    HINTERNET hSession = WinHttpOpen(
        L"VolleyballAnalyzer/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";

    HINTERNET hConnect = WinHttpConnect(
        hSession, L"api.anthropic.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return ""; }

    HINTERNET hReq = WinHttpOpenRequest(
        hConnect, L"POST", L"/v1/messages",
        NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return ""; }

    // 10-second timeouts (resolve, connect, send, receive)
    WinHttpSetTimeouts(hReq, 10000, 10000, 10000, 10000);

    // Headers (convert API key ASCII → wide)
    std::wstring wkey(api_key.begin(), api_key.end());
    std::wstring hdrs =
        L"Content-Type: application/json\r\n"
        L"x-api-key: " + wkey + L"\r\n"
        L"anthropic-version: 2023-06-01\r\n";
    WinHttpAddRequestHeaders(hReq, hdrs.c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    // Body via nlohmann/json (handles all string escaping)
    nlohmann::json body = {
        {"model",      "claude-haiku-4-5-20251001"},
        {"max_tokens", 512},
        {"messages",   {{{"role","user"},{"content", prompt}}}}
    };
    std::string body_str = body.dump();

    BOOL ok = WinHttpSendRequest(
        hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        (LPVOID)body_str.c_str(), (DWORD)body_str.size(),
        (DWORD)body_str.size(), 0);
    if (!ok || !WinHttpReceiveResponse(hReq, NULL)) {
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    // Read full response
    std::string response;
    DWORD avail = 0, read = 0;
    do {
        avail = 0;
        WinHttpQueryDataAvailable(hReq, &avail);
        if (!avail) break;
        std::string chunk(avail, '\0');
        WinHttpReadData(hReq, &chunk[0], avail, &read);
        response.append(chunk, 0, read);
    } while (avail > 0);

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    // Parse response: {"content":[{"type":"text","text":"..."}], ...}
    auto resp = nlohmann::json::parse(response, nullptr, false);
    if (resp.is_discarded()) return "";
    // Check for API error
    if (resp.contains("error")) return "";
    if (!resp.contains("content") || resp["content"].empty()) return "";
    auto& first = resp["content"][0];
    if (!first.contains("text")) return "";
    return first["text"].get<std::string>();
}
