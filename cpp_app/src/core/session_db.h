#pragma once
/*
 * session_db.h — JSON-backed session history.
 * Persists to "sessions.json" next to the executable.
 * Uses nlohmann/json (header-only, fetched via CMake FetchContent).
 */

#include "data_types.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

static std::string current_timestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    struct tm tm_info {};
#ifdef _WIN32
    localtime_s(&tm_info, &t);
#else
    localtime_r(&t, &tm_info);
#endif
    std::ostringstream ss;
    ss << std::put_time(&tm_info, "%Y-%m-%d %H:%M:%S");
    return ss.str();
}

static std::vector<SessionRecord> load_sessions(const std::string& path = "sessions.json") {
    std::vector<SessionRecord> records;
    std::ifstream f(path);
    if (!f.is_open()) return records;
    try {
        nlohmann::json j;
        f >> j;
        for (const auto& item : j) {
            SessionRecord r;
            r.timestamp       = item.value("timestamp",       "");
            r.video_path      = item.value("video_path",      "");
            r.position        = (Position)item.value("position", 0);
            r.power_score     = item.value("power_score",     0.0f);
            r.height_score    = item.value("height_score",    0.0f);
            r.form_score      = item.value("form_score",      0.0f);
            r.overall_risk    = item.value("overall_risk",    0.0f);
            r.avg_jump_height = item.value("avg_jump_height", 0.0f);
            r.max_jump_height = item.value("max_jump_height", 0.0f);
            r.jumps_detected  = item.value("jumps_detected",  0);
            records.push_back(r);
        }
    } catch (...) {}
    return records;
}

static void save_session(const SessionRecord& rec,
                         const std::string& path = "sessions.json") {
    auto records = load_sessions(path);
    records.push_back(rec);

    nlohmann::json j = nlohmann::json::array();
    for (const auto& r : records) {
        j.push_back({
            {"timestamp",       r.timestamp},
            {"video_path",      r.video_path},
            {"position",        (int)r.position},
            {"power_score",     r.power_score},
            {"height_score",    r.height_score},
            {"form_score",      r.form_score},
            {"overall_risk",    r.overall_risk},
            {"avg_jump_height", r.avg_jump_height},
            {"max_jump_height", r.max_jump_height},
            {"jumps_detected",  r.jumps_detected}
        });
    }

    std::ofstream out(path);
    if (out.is_open()) out << j.dump(2);
}

static SessionRecord make_session_record(
    const std::string& video_path,
    Position           position,
    const FullAnalysisResult& ar)
{
    SessionRecord rec;
    rec.timestamp       = current_timestamp();
    rec.video_path      = video_path;
    rec.position        = position;
    rec.power_score     = ar.performance.power_score;
    rec.height_score    = ar.performance.height_score;
    rec.form_score      = ar.performance.form_score;
    rec.overall_risk    = ar.injury.overall_risk;
    rec.avg_jump_height = ar.jump.avg_height_cm;
    rec.max_jump_height = ar.jump.max_height_cm;
    rec.jumps_detected  = ar.jump.total_jumps;
    return rec;
}
