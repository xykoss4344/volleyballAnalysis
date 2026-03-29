from google import genai
import os
import logging

def configure_genai(api_key: str = None):
    # In a real app, you'd pull this from .env or os.environ
    key = api_key or os.environ.get("GEMINI_API_KEY")
    if not key:
        logging.warning("No Gemini API key found. LLM feedback will be stubbed.")
        return None
    return genai.Client(api_key=key)

def generate_feedback(client: genai.Client, analysis_data: dict) -> str:
    """
    Takes the metrics calculated by the C++ engine and builds a prompt
    for Gemini to generate coaching feedback.
    """
    if not client:
        return "Stubbed Feedback: Please set GEMINI_API_KEY to see real AI coaching. Your knee bend was differently angled than the pro."

    prompt = f"""
    You are an expert professional volleyball coach.
    You have analyzed side-by-side footage of an amateur and a pro player.
    
    Here are the biomechanical metrics extracted using 3D pose estimation:
    Amateur Deepest Knee Bend (Lowest Angle): {analysis_data['metrics']['user_knee_bend_min_deg']} degrees
    Pro Deepest Knee Bend (Lowest Angle): {analysis_data['metrics']['pro_knee_bend_min_deg']} degrees
    
    Automated Highlights:
    {', '.join(analysis_data['highlights']) if analysis_data['highlights'] else "Movements were relatively similar in terms of depth."}
    
    Provide a short, encouraging, and detailed improvement plan based ONLY on these small details. Address the user directly.
    Focus on the differences in movement or timing. Don't hallucinate metrics not provided.
    """

    try:
        response = client.models.generate_content(
            model='gemini-2.5-flash',
            contents=prompt,
        )
        return response.text
    except Exception as e:
        logging.error(f"Error calling Gemini: {e}")
        return f"Error generating feedback: {str(e)}"
