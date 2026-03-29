"""
pose_extractor.py — extract MediaPipe Pose landmarks from a video.

Usage:
  python pose_extractor.py <video_path> <model_path> [nx ny nw nh]

  nx ny nw nh  - optional normalised bbox (0-1) of the target player.

Output:
  <video_path>_poses.json
  Stdout: PROGRESS <frame>/<total>  |  DONE <good>/<total>  |  ERROR <msg>
"""

import sys, json, os, cv2, traceback
import mediapipe as mp
from mediapipe.tasks import python as mpt
from mediapipe.tasks.python import vision as mpv


def main():
    if len(sys.argv) < 3:
        print("ERROR usage: pose_extractor.py <video> <model>"); sys.exit(1)

    video_path = sys.argv[1]
    model_path = sys.argv[2]

    bbox = None
    if len(sys.argv) >= 7:
        try:
            bbox = [float(sys.argv[3]), float(sys.argv[4]),
                    float(sys.argv[5]), float(sys.argv[6])]
        except ValueError:
            pass

    for p in [video_path, model_path]:
        if not os.path.exists(p):
            print(f"ERROR file not found: {p}"); sys.exit(1)

    cap = cv2.VideoCapture(video_path)
    if not cap.isOpened():
        print(f"ERROR cannot open: {video_path}"); sys.exit(1)

    total = int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
    fps   = cap.get(cv2.CAP_PROP_FPS) or 30.0
    fw    = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    fh    = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))

    # Expand bbox by 15% each side for robustness against movement
    if bbox:
        pad = 0.15
        bx = max(0.0, bbox[0] - bbox[2] * pad)
        by = max(0.0, bbox[1] - bbox[3] * pad)
        bw = min(1.0 - bx, bbox[2] * (1.0 + 2 * pad))
        bh = min(1.0 - by, bbox[3] * (1.0 + 2 * pad))
        bbox = [bx, by, bw, bh]

    # Build pose landmarker (VIDEO mode keeps tracking across frames)
    options = mpv.PoseLandmarkerOptions(
        base_options=mpt.BaseOptions(model_asset_path=model_path),
        running_mode=mpv.RunningMode.VIDEO,
        num_poses=1,
        min_pose_detection_confidence=0.4,
        min_pose_presence_confidence=0.4,
        min_tracking_confidence=0.4,
        output_segmentation_masks=False
    )

    all_frames = []
    pose_count = 0

    with mpv.PoseLandmarker.create_from_options(options) as landmarker:
        fi = 0
        while True:
            ret, frame = cap.read()
            if not ret:
                break

            # Crop to player region if bbox provided
            crop_x, crop_y, crop_w, crop_h = 0, 0, fw, fh
            if bbox and bbox[2] > 0 and bbox[3] > 0:
                cx1 = max(0, int(bbox[0] * fw))
                cy1 = max(0, int(bbox[1] * fh))
                cx2 = min(fw, int((bbox[0] + bbox[2]) * fw))
                cy2 = min(fh, int((bbox[1] + bbox[3]) * fh))
                if cx2 > cx1 + 16 and cy2 > cy1 + 16:
                    frame      = frame[cy1:cy2, cx1:cx2]
                    crop_x, crop_y = cx1, cy1
                    crop_w, crop_h = cx2 - cx1, cy2 - cy1

            rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            mp_img = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)

            # timestamp in milliseconds for VIDEO mode
            ts_ms = int((fi / fps) * 1000)
            result = landmarker.detect_for_video(mp_img, ts_ms)

            if result.pose_landmarks and len(result.pose_landmarks) > 0:
                lms = []
                for lm in result.pose_landmarks[0]:    # first (most prominent) person
                    # Re-normalise from crop space back to full-frame
                    full_x = (crop_x + lm.x * crop_w) / fw
                    full_y = (crop_y + lm.y * crop_h) / fh
                    lms.append([
                        round(float(full_x),   5),
                        round(float(full_y),   5),
                        round(float(lm.z),     5),   # relative depth (body-scale)
                        round(float(lm.visibility) if hasattr(lm, 'visibility') else 1.0, 3)
                    ])
                all_frames.append(lms)
                pose_count += 1
            else:
                all_frames.append([])   # no detection this frame

            fi += 1
            if fi % 30 == 0:
                print(f"PROGRESS {fi}/{total}", flush=True)

    cap.release()

    out_path = video_path + "_poses.json"
    with open(out_path, 'w') as f:
        json.dump({
            "version":       1,
            "fps":           fps,
            "total_frames":  total,
            "width":         fw,
            "height":        fh,
            "landmark_count": 33,
            "frames":        all_frames
        }, f, separators=(',', ':'))

    print(f"DONE {pose_count}/{total}", flush=True)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        traceback.print_exc()
        print(f"ERROR {e}", flush=True)
        sys.exit(1)
