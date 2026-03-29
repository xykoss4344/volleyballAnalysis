import cv2
import mediapipe as mp
import json
import logging

mp_pose = mp.solutions.pose

def extract_poses(video_path: str, output_json_path: str = None) -> list:
    """
    Reads a video, extracts 3D pose landmarks for each frame using MediaPipe,
    and returns a sequence of frames. Optionally saves to JSON.
    """
    cap = cv2.VideoCapture(video_path)
    if not cap.isOpened():
        logging.error(f"Error opening video file: {video_path}")
        return []

    pose_sequence = []
    frame_idx = 0

    fps = cap.get(cv2.CAP_PROP_FPS)

    # Initialize MediaPipe Pose
    with mp_pose.Pose(
        static_image_mode=False,
        model_complexity=2, # Highest accuracy
        enable_segmentation=False,
        min_detection_confidence=0.5,
        min_tracking_confidence=0.5
    ) as pose:
        while cap.isOpened():
            ret, frame = cap.read()
            if not ret:
                break

            # Convert the BGR image to RGB
            image_rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            
            # Process the image and find poses
            results = pose.process(image_rgb)
            
            frame_data = {
                "frame_idx": frame_idx,
                "timestamp_ms": (frame_idx / fps) * 1000 if fps > 0 else 0,
                "landmarks": []
            }

            if results.pose_world_landmarks:
                # `pose_world_landmarks` gives 3D coordinates in meters, 
                # origin at center of hips. Ideal for angle calculations.
                for landmark in results.pose_world_landmarks.landmark:
                    frame_data["landmarks"].append({
                        "x": landmark.x,
                        "y": landmark.y,
                        "z": landmark.z,
                        "visibility": landmark.visibility
                    })
            
            pose_sequence.append(frame_data)
            frame_idx += 1

    cap.release()

    if output_json_path:
        with open(output_json_path, 'w') as f:
            json.dump(pose_sequence, f)

    return pose_sequence
