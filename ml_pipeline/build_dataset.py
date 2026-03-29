import cv2
import mediapipe as mp
import numpy as np
import os
import json

mp_pose = mp.solutions.pose
pose = mp_pose.Pose(
    static_image_mode=False,
    model_complexity=2,
    enable_segmentation=False,
    min_detection_confidence=0.5,
    min_tracking_confidence=0.5
)

def extract_sequence(video_path, max_frames=300):
    """
    Extracts 3D pose landmarks for a sequence of frames.
    Returns shape: (frames, 33, 3) representing (x,y,z) of 33 landmarks.
    """
    cap = cv2.VideoCapture(video_path)
    sequence = []
    
    while cap.isOpened() and len(sequence) < max_frames:
        ret, frame = cap.read()
        if not ret: break
            
        img_rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        results = pose.process(img_rgb)
        
        frame_landmarks = np.zeros((33, 3))
        if results.pose_world_landmarks:
            for i, lm in enumerate(results.pose_world_landmarks.landmark):
                frame_landmarks[i] = [lm.x, lm.y, lm.z]
                
        sequence.append(frame_landmarks)
        
    cap.release()
    
    # Pad if sequence is shorter
    if len(sequence) < max_frames:
        pad_len = max_frames - len(sequence)
        padding = np.zeros((pad_len, 33, 3))
        sequence = np.vstack([sequence, padding]) if sequence else padding
    
    return np.array(sequence)

def build_dataset(videos_dir, output_file):
    """
    Reads all mp4 files in videos_dir, scores them based on filename (e.g. 'pro_1.mp4' -> 1.0, 'amateur_1.mp4' -> 0.0),
    and saves the raw sequence data to an npz file.
    """
    if not os.path.exists(videos_dir):
        print(f"Directory {videos_dir} not found. Creating it.")
        os.makedirs(videos_dir)
        return
        
    X = []
    y = [] # Power/Form score (0.0 to 1.0)
    
    for filename in os.listdir(videos_dir):
        if not filename.endswith('.mp4'): continue
            
        path = os.path.join(videos_dir, filename)
        print(f"Processing {filename}...")
        
        seq = extract_sequence(path)
        X.append(seq)
        
        # Simple labeling based on filename for MVP
        if 'pro' in filename.lower():
            y.append(1.0) # Perfect score
        else:
            y.append(0.5) # Average amateur
            
    if X:
        np.savez(output_file, X=np.array(X), y=np.array(y))
        print(f"Saved dataset of {len(X)} clips to {output_file}")
    else:
        print("No videos found to process.")

if __name__ == "__main__":
    build_dataset('raw_clips', 'dataset.npz')
