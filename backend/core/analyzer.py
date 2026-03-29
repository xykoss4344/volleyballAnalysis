import cpp_analyzer
import logging

def analyze_sequences(user_poses: list, pro_poses: list) -> dict:
    """
    Bridge function that converts Python lists of MediaPipe landmarks 
    into C++ FrameData structs, processes them using the compiled C++ extension,
    and returns alignment and metric data.
    """
    logging.info("Starting C++ analysis...")
    
    # 1. Convert Python dicts to C++ FrameData structs
    cpp_user_seq = []
    for frame in user_poses:
        fd = cpp_analyzer.FrameData()
        fd.frame_idx = frame["frame_idx"]
        fd.timestamp_ms = frame["timestamp_ms"]
        for lm in frame["landmarks"]:
            pt = cpp_analyzer.Point3D()
            pt.x = lm["x"]
            pt.y = lm["y"]
            pt.z = lm["z"]
            pt.visibility = lm["visibility"]
            fd.landmarks.append(pt)
        cpp_user_seq.append(fd)
        
    cpp_pro_seq = []
    for frame in pro_poses:
        fd = cpp_analyzer.FrameData()
        fd.frame_idx = frame["frame_idx"]
        fd.timestamp_ms = frame["timestamp_ms"]
        for lm in frame["landmarks"]:
            pt = cpp_analyzer.Point3D()
            pt.x = lm["x"]
            pt.y = lm["y"]
            pt.z = lm["z"]
            pt.visibility = lm["visibility"]
            fd.landmarks.append(pt)
        cpp_pro_seq.append(fd)
        
    # 2. Extract Biomechanical Metrics (e.g., knee angles over time)
    # MediaPipe puts right side landmarks to the model's left usually, 
    # but we'll extract both or just default to right side for now.
    user_knee_angles = cpp_analyzer.extract_knee_angles(cpp_user_seq, True)
    pro_knee_angles = cpp_analyzer.extract_knee_angles(cpp_pro_seq, True)

    # Calculate min, max, average knees bend during load
    def get_stats(angles):
        if not angles: return 0, 0, 0
        valid_angles = [a for a in angles if a > 0]
        if not valid_angles: return 0, 0, 0
        return min(valid_angles), max(valid_angles), sum(valid_angles)/len(valid_angles)

    u_min, u_max, u_avg = get_stats(user_knee_angles)
    p_min, p_max, p_avg = get_stats(pro_knee_angles)

    # 3. Dynamic Time Warping (DTW) distance metric
    dtw_dist = cpp_analyzer.dtw_distance(user_knee_angles, pro_knee_angles)

    # Prepare delta metrics for the LLM
    result = {
        "dtw_alignment_score": dtw_dist,
        "metrics": {
            "user_knee_bend_min_deg": round(u_min, 2),
            "pro_knee_bend_min_deg": round(p_min, 2), # the lowest angle means deepest bend
            "user_knee_bend_max_deg": round(u_max, 2),
            "pro_knee_bend_max_deg": round(p_max, 2)
        },
        "highlights": []
    }

    # Generate some quick highlights based on C++ math
    if u_min > p_min + 15: # User is 15 degrees higher than pro's deepest bend
        result["highlights"].append("User did not bend knees deeply enough during load phase.")
    elif u_min < p_min - 15:
        result["highlights"].append("User bent knees excessively compared to pro.")
        
    logging.info(f"C++ analysis complete. DTW Dist: {dtw_dist}")
    return result
