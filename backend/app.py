from fastapi import FastAPI, UploadFile, File, Form, HTTPException
from fastapi.middleware.cors import CORSMiddleware
import shutil
import os
import uuid
import logging

from core.pose_estimator import extract_poses
from core.analyzer import analyze_sequences
from core.llm_client import configure_genai, generate_feedback

app = FastAPI(title="Volleyball Analysis API")
logging.basicConfig(level=logging.INFO)

# Set up Gemini client
gemini_client = configure_genai()

# Allow CORS for Next.js/React frontend
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

UPLOAD_DIR = "uploads"
os.makedirs(UPLOAD_DIR, exist_ok=True)

@app.get("/")
def read_root():
    return {"message": "Volleyball Analysis API is running."}

@app.post("/api/analyze")
async def analyze_clips(
    user_video: UploadFile = File(...),
    pro_video: UploadFile = File(...)
):
    """
    Endpoint to receive user and pro videos, run the full pipeline,
    and return the 3D sequence, metrics, and LLM feedback.
    """
    try:
        user_filename = f"{uuid.uuid4()}_{user_video.filename}"
        pro_filename = f"{uuid.uuid4()}_{pro_video.filename}"
        user_path = os.path.join(UPLOAD_DIR, user_filename)
        pro_path = os.path.join(UPLOAD_DIR, pro_filename)
        
        with open(user_path, "wb") as buffer:
            shutil.copyfileobj(user_video.file, buffer)
        with open(pro_path, "wb") as buffer:
            shutil.copyfileobj(pro_video.file, buffer)

        logging.info("Starting Pose Extraction")
        user_poses = extract_poses(user_path)
        pro_poses = extract_poses(pro_path)
        
        logging.info("Starting C++ Core Analysis")
        analysis_data = analyze_sequences(user_poses, pro_poses)
        
        logging.info("Generating LLM Feedback")
        feedback = generate_feedback(gemini_client, analysis_data)

        # For the frontend 3D canvas we just need to send down the landmarks sequence
        # We cap at 300 frames to avoid huge payload size if videos are extremely long.
        return {
            "status": "success",
            "message": "Analysis complete.",
            "user_video": user_filename,
            "pro_video": pro_filename,
            "user_pose_sequence": user_poses[:300],
            "pro_pose_sequence": pro_poses[:300],
            "metrics": analysis_data["metrics"],
            "feedback": feedback
        }
        
    except Exception as e:
        logging.error(f"Analysis failed: {e}")
        raise HTTPException(status_code=500, detail=str(e))
