/*
 * Volleyball Form Analyzer — Main Entry Point
 */

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "core/data_types.h"
#include "core/analysis_engine.h"
#include "core/training_db.h"
#include "core/session_db.h"
#include "core/pro_player_db.h"
#include "core/coaching_engine.h"
#include "ui/panels.h"

#include <iostream>
#include <thread>
#include <atomic>
#include <mutex>

// ── Full analysis pipeline ─────────────────────────────────────────────────────
// Accepts a pre-extracted pose sequence and runs all analysis passes on it.
static FullAnalysisResult run_full_analysis(
    const std::vector<std::vector<Point3D>>& pose_seq,
    Position pos, float fps,
    const UserProfile& prof) {
    FullAnalysisResult result;
    result.performance   = run_onnx_inference(pose_seq, pos);
    result.detected_play = detect_play_type(result.performance, pos);
    auto jump_events     = detect_jumps(pose_seq, fps);
    result.jump          = aggregate_jumps(jump_events);
    result.injury        = compute_injury_risk(result.jump, result.performance);

    // Injury flag from profile overrides form-based estimate
    if (prof.has_injury && prof.injury_notes[0] != '\0') {
        std::string notes(prof.injury_notes);
        if (notes.find("knee") != std::string::npos ||
            notes.find("patellar") != std::string::npos)
            result.injury.jumpers_knee_risk = std::max(result.injury.jumpers_knee_risk, 0.80f);
    }
    result.injury.jumpers_knee_level = to_risk_level(result.injury.jumpers_knee_risk);

    result.training_plan = generate_training_plan(result.performance, result.injury, pos);
    result.valid = true;
    return result;
}

// ── App state ──────────────────────────────────────────────────────────────────
struct AppState {
    VideoState     video;
    ControlsState  controls;
    FullAnalysisResult analysis;
    std::vector<std::vector<Point3D>> pose_sequence;
    std::vector<SessionRecord>        history;

    UserProfile    profile;
    View3DState    view3d;
    ScenarioState  scenario;
    GameSenseState game_sense;

    ReferenceState          ref_state;
    std::vector<ReferenceMotion> builtin_motions;

    bool           show_profile_modal  = false;
    bool           show_settings_modal = false;
    std::string    coaching_text;        // plain-English coaching feedback
    std::string    api_key;              // Claude API key (loaded from config.ini)
    char           settings_key_buf[64] = {};

    // ── Background analysis ────────────────────────────────────────────────
    std::thread              analysis_thread;
    std::atomic<bool>        analysis_ready { false };
    std::mutex               work_mtx;
    std::string              work_status;    // protected by work_mtx
    std::vector<std::vector<Point3D>> pending_poses;
    FullAnalysisResult               pending_result;
    std::string                      pending_coaching;
};

static void on_glfw_error(int code, const char* msg) {
    std::cerr << "[GLFW " << code << "] " << msg << "\n";
}

// ── main ───────────────────────────────────────────────────────────────────────
int main() {
    glfwSetErrorCallback(on_glfw_error);
    if (!glfwInit()) return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(
        1440, 860, "Volleyball Form Analyzer", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename  = "volleyball_ui.ini";

    apply_theme();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    AppState app;
    app.video.texture      = create_video_texture();
    app.history            = load_sessions();
    app.show_profile_modal = true;   // prompt profile on first launch
    app.builtin_motions    = get_builtin_motions();
    app.api_key            = get_api_key();
    strncpy_s(app.settings_key_buf, sizeof(app.settings_key_buf),
              app.api_key.c_str(), _TRUNCATE);

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // Advance video playback
        if (app.video.is_playing && app.video.loaded) {
            double now = glfwGetTime();
            if (now - app.video.last_frame_t >= 1.0 / app.video.fps) {
                app.video.last_frame_t = now;
                if (!app.video.cap.read(app.video.current_frame)) {
                    app.video.is_playing = false;
                    app.video.frame_idx  = app.video.total_frames - 1;
                } else {
                    app.video.frame_idx =
                        std::min(app.video.frame_idx + 1, app.video.total_frames - 1);

                    // ── LK tracking update ─────────────────────────────────────
                    if (app.video.tracking_valid && !app.video.persons.empty() &&
                        !app.video.track_prev_gray.empty()) {
                        cv::Mat curr_gray;
                        cv::cvtColor(app.video.current_frame, curr_gray, cv::COLOR_BGR2GRAY);

                        // Collect current normalized bboxes
                        std::vector<std::array<float,4>> bboxes;
                        for (auto& tp : app.video.persons)
                            bboxes.push_back({tp.nx, tp.ny, tp.nw, tp.nh});

                        // Run LK and write updated positions back
                        auto updated = track_persons_lk(
                            app.video.track_prev_gray, curr_gray,
                            bboxes, app.video.track_pts);

                        for (int pi = 0; pi < (int)app.video.persons.size(); pi++) {
                            app.video.persons[pi].nx = updated[pi][0];
                            app.video.persons[pi].ny = updated[pi][1];
                            app.video.persons[pi].nw = updated[pi][2];
                            app.video.persons[pi].nh = updated[pi][3];
                        }

                        // Re-detect every 90 frames to correct drift and catch new players
                        app.video.redetect_counter++;
                        if (app.video.redetect_counter >= 90) {
                            app.video.redetect_counter = 0;
                            auto new_dets = detect_persons_in_frame(app.video.current_frame);
                            // Merge: update existing persons if a new det matches, add new ones
                            std::vector<bool> matched(new_dets.size(), false);
                            for (int pi2 = 0; pi2 < (int)app.video.persons.size(); pi2++) {
                                auto& tp = app.video.persons[pi2];
                                float cx = tp.nx + tp.nw*0.5f, cy = tp.ny + tp.nh*0.5f;
                                for (int di = 0; di < (int)new_dets.size(); di++) {
                                    if (matched[di]) continue;
                                    float dx = new_dets[di][0]+new_dets[di][2]*0.5f - cx;
                                    float dy = new_dets[di][1]+new_dets[di][3]*0.5f - cy;
                                    if (std::sqrt(dx*dx+dy*dy) < 0.15f) {
                                        tp.nx = new_dets[di][0]; tp.ny = new_dets[di][1];
                                        tp.nw = new_dets[di][2]; tp.nh = new_dets[di][3];
                                        app.video.track_pts[pi2].clear(); // reseed features
                                        matched[di] = true; break;
                                    }
                                }
                            }
                        }

                        app.video.track_prev_gray = curr_gray;
                    } else if (!app.video.persons.empty() &&
                               !app.video.current_frame.empty()) {
                        // First frame after seek — re-seed
                        cv::cvtColor(app.video.current_frame,
                                     app.video.track_prev_gray, cv::COLOR_BGR2GRAY);
                        std::vector<std::array<float,4>> bboxes;
                        for (auto& tp : app.video.persons)
                            bboxes.push_back({tp.nx, tp.ny, tp.nw, tp.nh});
                        app.video.track_pts = init_track_points(
                            app.video.track_prev_gray, bboxes);
                        app.video.tracking_valid = true;
                    }
                }
            }
        }

        // Load reference clip if requested by UI
        if (app.ref_state.source == RefSource::USER_CLIP &&
            !app.ref_state.user_vid.path.empty() &&
            !app.ref_state.user_vid.loaded) {
            app.ref_state.user_vid.cap.release();
            app.ref_state.user_vid.cap.open(app.ref_state.user_vid.path);
            if (app.ref_state.user_vid.cap.isOpened()) {
                app.ref_state.user_vid.total_frames =
                    (int)app.ref_state.user_vid.cap.get(cv::CAP_PROP_FRAME_COUNT);
                app.ref_state.user_vid.fps =
                    app.ref_state.user_vid.cap.get(cv::CAP_PROP_FPS);
                if (app.ref_state.user_vid.fps < 1.0)
                    app.ref_state.user_vid.fps = 30.0;
                app.ref_state.user_vid.poses =
                    extract_poses(app.ref_state.user_vid.cap);
                app.ref_state.user_vid.display_name = app.ref_state.user_vid.path;
                app.ref_state.user_vid.loaded = true;
            }
        }

        // ── Check if background analysis finished ──────────────────────────
        if (app.analysis_ready.load()) {
            app.analysis_ready = false;
            {
                std::lock_guard<std::mutex> lk(app.work_mtx);
                app.pose_sequence = std::move(app.pending_poses);
                app.analysis      = std::move(app.pending_result);
                app.coaching_text = std::move(app.pending_coaching);
                app.controls.status_msg = app.work_status;
            }
            app.controls.is_analyzing = false;
            app.scenario = ScenarioState{};
            app.game_sense.situation_sel =
                find_situation_for_play(app.analysis.detected_play, app.controls.position);
            app.game_sense.option_sel = 0;
            SessionRecord rec = make_session_record(
                app.controls.path_buf, app.controls.position, app.analysis);
            save_session(rec);
            app.history = load_sessions();
            // Reset 3D animation to start of sequence
            app.view3d.animating  = false;
            app.view3d.anim_t     = 0.0f;
        }

        // ── Sync worker status to controls display ─────────────────────────
        if (app.controls.is_analyzing) {
            std::lock_guard<std::mutex> lk(app.work_mtx);
            if (!app.work_status.empty())
                app.controls.status_msg = app.work_status;
        }

        // ── Video ↔ 3D view time sync ──────────────────────────────────────
        if (!app.pose_sequence.empty() && app.video.loaded) {
            int total = (int)app.pose_sequence.size();
            if (app.view3d.animating) {
                // 3D playback driving: seek video to matching frame
                int target = std::clamp(
                    (int)(app.view3d.anim_t * (total - 1)), 0, total - 1);
                if (target != app.video.frame_idx) {
                    app.video.cap.set(cv::CAP_PROP_POS_FRAMES, target);
                    app.video.cap.read(app.video.current_frame);
                    app.video.frame_idx      = target;
                    app.video.tracking_valid = false;
                }
            } else {
                // Video position driving: update 3D scrubber
                app.view3d.anim_t =
                    (float)app.video.frame_idx / (float)std::max(1, total - 1);
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // ── Full-window root ───────────────────────────────────────────────
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,   0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,    ImVec2(8.0f, 8.0f));
        ImGui::Begin("##Root", nullptr,
            ImGuiWindowFlags_NoTitleBar  | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoResize    | ImGuiWindowFlags_NoMove     |
            ImGuiWindowFlags_NoNavFocus  | ImGuiWindowFlags_MenuBar);
        ImGui::PopStyleVar(3);

        // ── Menu bar ──────────────────────────────────────────────────────
        if (ImGui::BeginMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Open Video...", "Ctrl+O")) {
                    std::string p = open_file_dialog();
                    if (!p.empty())
                        strncpy_s(app.controls.path_buf,
                                  sizeof(app.controls.path_buf),
                                  p.c_str(), _TRUNCATE);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Edit Profile..."))
                    app.show_profile_modal = true;
                if (ImGui::MenuItem("Settings..."))
                    app.show_settings_modal = true;
                ImGui::Separator();
                if (ImGui::MenuItem("Exit", "Alt+F4"))
                    glfwSetWindowShouldClose(window, GLFW_TRUE);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Help")) {
                if (ImGui::MenuItem("About")) ImGui::OpenPopup("##About");
                ImGui::EndMenu();
            }
            const char* title = "Volleyball Form Analyzer";
            ImGui::SetCursorPosX((vp->Size.x - ImGui::CalcTextSize(title).x) * 0.5f);
            ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "%s", title);
            ImGui::EndMenuBar();
        }

        // ── Profile modal (first launch + File > Edit Profile) ────────────
        if (app.show_profile_modal) {
            ImGui::OpenPopup("##Profile");
            app.show_profile_modal = false;
        }
        if (draw_profile_modal(app.profile, app.controls.position))
            app.controls.status_msg = "Profile saved.";

        // ── Settings modal ────────────────────────────────────────────────
        if (app.show_settings_modal) {
            ImGui::OpenPopup("##Settings");
            app.show_settings_modal = false;
        }
        if (draw_settings_modal(app.settings_key_buf, sizeof(app.settings_key_buf))) {
            app.api_key = app.settings_key_buf;
            app.controls.status_msg = app.api_key.empty()
                ? "API key cleared — using template coaching."
                : "API key saved — AI coaching enabled.";
        }

        // ── About modal ───────────────────────────────────────────────────
        ImGui::SetNextWindowSize({400, 160}, ImGuiCond_Always);
        if (ImGui::BeginPopupModal("##About", nullptr,
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextColored({0.95f,0.39f,0.10f,1.0f}, "Volleyball Form Analyzer");
            ImGui::Separator();
            ImGui::TextWrapped(
                "ST-GCN biomechanical analysis  |  Injury risk screening  |  "
                "Jump mechanics  |  3D skeleton viewer  |  Scenario replay  |  "
                "Science-backed training plans.");
            ImGui::Spacing();
            ImGui::Text("Stack:  C++17  |  OpenCV  |  ImGui  |  ONNX Runtime");
            ImGui::Spacing();
            if (ImGui::Button("Close", {80,0})) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        // ── Layout ────────────────────────────────────────────────────────
        const float CTRL_H = 70.0f;
        const float GAP    = ImGui::GetStyle().ItemSpacing.x;
        float avail_w = ImGui::GetContentRegionAvail().x;
        float avail_h = ImGui::GetContentRegionAvail().y;
        float main_h  = avail_h - CTRL_H - GAP * 2.0f;
        float left_w  = avail_w * 0.58f;
        float right_w = avail_w - left_w - GAP;

        // Left: video
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.06f,0.06f,0.09f,1.0f});
        ImGui::BeginChild("##Video", {left_w, main_h}, true);
        draw_video_panel(app.video, app.analysis, app.pose_sequence);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::SameLine();

        // Right: tabs
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.08f,0.08f,0.11f,1.0f});
        ImGui::BeginChild("##Results", {right_w, main_h}, true);
        draw_results_pane(
            app.analysis, app.controls.position, app.history,
            app.profile, app.view3d, app.scenario, app.game_sense,
            app.pose_sequence, app.coaching_text,
            app.ref_state, app.builtin_motions);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // Controls strip
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.11f,0.11f,0.15f,1.0f});
        ImGui::BeginChild("##Controls", {avail_w, CTRL_H}, true);
        bool trigger = draw_controls_panel(app.controls, app.video);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // ── Trigger analysis (launches background thread) ──────────────────
        if (trigger && !app.controls.is_analyzing) {
            app.controls.is_analyzing = true;
            app.analysis_ready = false;

            // Auto-play video from start so the user can watch the analysis pass-through
            if (app.video.loaded) {
                app.video.cap.set(cv::CAP_PROP_POS_FRAMES, 0);
                app.video.cap.read(app.video.current_frame);
                app.video.frame_idx     = 0;
                app.video.is_playing    = true;
                app.video.last_frame_t  = glfwGetTime();
                app.video.tracking_valid = false; // will re-seed on first played frame
            }

            // Get bbox of the selected player for focused pose extraction
            app.controls.player_sel = app.video.person_sel;
            float bbox_nx=0, bbox_ny=0, bbox_nw=0, bbox_nh=0;
            for (const auto& tp : app.video.persons) {
                if (tp.id == app.video.person_sel) {
                    bbox_nx=tp.nx; bbox_ny=tp.ny; bbox_nw=tp.nw; bbox_nh=tp.nh; break;
                }
            }

            std::string  video_path = app.controls.path_buf;
            Position     pos_val    = app.controls.position;
            float        fps_val    = (float)app.video.fps;
            int          psel       = app.controls.player_sel;
            UserProfile  prof_copy  = app.profile;

            {
                std::lock_guard<std::mutex> lk(app.work_mtx);
                app.work_status = "Extracting poses...";
            }
            app.controls.status_msg = "Extracting poses...";

            // Join any previous worker before launching a new one
            if (app.analysis_thread.joinable())
                app.analysis_thread.join();

            std::string api_key_copy = app.api_key;

            app.analysis_thread = std::thread(
                [&app, video_path, pos_val, fps_val, psel,
                 bbox_nx, bbox_ny, bbox_nw, bbox_nh, prof_copy, api_key_copy]() {
                    // Each worker opens its own VideoCapture (cv::VideoCapture is not thread-safe)
                    cv::VideoCapture wc(video_path);
                    std::string local_status;

                    auto poses = extract_poses(wc, video_path, psel,
                                               bbox_nx, bbox_ny, bbox_nw, bbox_nh,
                                               &local_status);
                    {
                        std::lock_guard<std::mutex> lk(app.work_mtx);
                        app.work_status = "Running analysis...";
                    }
                    auto res = run_full_analysis(poses, pos_val, fps_val, prof_copy);

                    // Generate coaching: try Claude API first, fall back to templates
                    {
                        std::lock_guard<std::mutex> lk(app.work_mtx);
                        app.work_status = !api_key_copy.empty()
                            ? "Generating AI coaching..." : "Building coaching tips...";
                    }
                    std::string coaching;
                    if (!api_key_copy.empty()) {
                        std::string prompt = build_coaching_prompt(
                            res.performance, res.jump, res.injury, pos_val);
                        coaching = call_claude_api(api_key_copy, prompt);
                    }
                    if (coaching.empty())
                        coaching = generate_coaching_text(
                            res.performance, res.jump, res.injury, pos_val);

                    {
                        std::lock_guard<std::mutex> lk(app.work_mtx);
                        app.pending_poses    = std::move(poses);
                        app.pending_result   = std::move(res);
                        app.pending_coaching = std::move(coaching);
                        app.work_status      = "Analysis complete!";
                    }
                    app.analysis_ready = true;
                }
            );
        }

        ImGui::End();

        ImGui::Render();
        int fb_w, fb_h;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.05f, 0.05f, 0.07f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    // Join background analysis thread before tearing down
    if (app.analysis_thread.joinable())
        app.analysis_thread.join();

    app.video.cap.release();
    glDeleteTextures(1, &app.video.texture);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
