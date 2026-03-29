"""
YouTube Pro Volleyball Clip Scraper
Downloads and trims professional volleyball clips for training data.
Uses yt-dlp for downloading.

Usage:
    python scrape_clips.py
    
Place URLs in the CLIP_URLS list below, or provide a text file with one URL per line.
"""

import subprocess
import os
import sys
import json

# Directory to save downloaded clips
OUTPUT_DIR = "raw_clips"
os.makedirs(OUTPUT_DIR, exist_ok=True)

# ── CLIP SOURCES ──────────────────────────────────────────────────────────────
# Add YouTube URLs of professional volleyball highlights here.
# Ideally slow-motion or clear angle clips of: spikes, serves, blocks, sets.
# Label them by prefixing with the skill type and level.
#
# Format: (url, start_time_seconds, duration_seconds, label)
#   label should be: "pro_spike", "pro_serve", "pro_block", "amateur_spike", etc.
#
# Example entries (these are placeholders — replace with real URLs):
CLIP_SOURCES = [
    # PRO CLIPS - These would be real YouTube URLs of professional volleyball
    # ("https://www.youtube.com/watch?v=EXAMPLE1", 10, 5, "pro_spike"),
    # ("https://www.youtube.com/watch?v=EXAMPLE2", 30, 5, "pro_serve"),
    # ("https://www.youtube.com/watch?v=EXAMPLE3", 15, 5, "pro_block"),
    
    # AMATEUR CLIPS - For contrast training
    # ("https://www.youtube.com/watch?v=EXAMPLE4", 5, 5, "amateur_spike"),
]

# ── SEARCH QUERIES ────────────────────────────────────────────────────────────
# If you don't have specific URLs, we can search YouTube and download top results.
SEARCH_QUERIES = [
    "professional volleyball spike slow motion",
    "volleyball spike technique analysis",
    "pro volleyball serve slow motion",
    "volleyball approach jump technique",
    "olympic volleyball spike highlight",
]

MAX_RESULTS_PER_QUERY = 5  # Number of videos to download per search query
MAX_DURATION = 120  # Skip videos longer than 2 minutes (we want short clips)


def download_from_url(url, start_time, duration, label, index):
    """Download a specific segment of a YouTube video."""
    output_path = os.path.join(OUTPUT_DIR, f"{label}_{index:03d}.mp4")
    
    if os.path.exists(output_path):
        print(f"  [SKIP] {output_path} already exists")
        return output_path
    
    cmd = [
        "yt-dlp",
        "--format", "bestvideo[height<=720][ext=mp4]+bestaudio[ext=m4a]/best[height<=720]",
        "--merge-output-format", "mp4",
        "--download-sections", f"*{start_time}-{start_time + duration}",
        "--output", output_path,
        "--no-playlist",
        "--quiet",
        url
    ]
    
    try:
        subprocess.run(cmd, check=True, timeout=120)
        print(f"  [OK] Downloaded: {output_path}")
        return output_path
    except Exception as e:
        print(f"  [FAIL] {url}: {e}")
        return None


def search_and_download(query, label_prefix, max_results=5):
    """Search YouTube for a query and download the top N short results."""
    print(f"\n🔍 Searching: '{query}'")
    
    # First, search and get video metadata
    search_cmd = [
        "yt-dlp",
        f"ytsearch{max_results}:{query}",
        "--dump-json",
        "--no-download",
        "--flat-playlist",
    ]
    
    try:
        result = subprocess.run(search_cmd, capture_output=True, text=True, timeout=60)
        entries = []
        for line in result.stdout.strip().split('\n'):
            if line.strip():
                try:
                    entries.append(json.loads(line))
                except json.JSONDecodeError:
                    continue
        
        downloaded = 0
        for i, entry in enumerate(entries):
            video_id = entry.get('id', entry.get('url', ''))
            title = entry.get('title', 'unknown')
            duration = entry.get('duration', 999)
            
            if duration and duration > MAX_DURATION:
                print(f"  [SKIP] '{title}' too long ({duration}s)")
                continue
            
            url = f"https://www.youtube.com/watch?v={video_id}" if 'youtube' not in str(video_id) else video_id
            output_path = os.path.join(OUTPUT_DIR, f"{label_prefix}_{downloaded:03d}.mp4")
            
            if os.path.exists(output_path):
                print(f"  [SKIP] {output_path} already exists")
                downloaded += 1
                continue
            
            dl_cmd = [
                "yt-dlp",
                "--format", "bestvideo[height<=720][ext=mp4]+bestaudio[ext=m4a]/best[height<=720]",
                "--merge-output-format", "mp4",
                "--output", output_path,
                "--no-playlist",
                "--quiet",
                url
            ]
            
            try:
                subprocess.run(dl_cmd, check=True, timeout=180)
                print(f"  [OK] Downloaded: '{title}' -> {output_path}")
                downloaded += 1
            except Exception as e:
                print(f"  [FAIL] '{title}': {e}")
                
        return downloaded
        
    except Exception as e:
        print(f"  [ERROR] Search failed: {e}")
        return 0


def main():
    total = 0
    
    # 1. Download from explicit URLs
    if CLIP_SOURCES:
        print("=" * 60)
        print("📥 Downloading from explicit URLs...")
        print("=" * 60)
        for i, (url, start, dur, label) in enumerate(CLIP_SOURCES):
            result = download_from_url(url, start, dur, label, i)
            if result:
                total += 1
    
    # 2. Search and download
    print("\n" + "=" * 60)
    print("🔎 Searching YouTube for pro volleyball clips...")
    print("=" * 60)
    
    for query in SEARCH_QUERIES:
        # Derive a label from the query
        label = "pro_" + query.split()[1] if len(query.split()) > 1 else "pro_clip"
        label = label.replace(" ", "_")
        count = search_and_download(query, label, MAX_RESULTS_PER_QUERY)
        total += count
    
    print(f"\n✅ Done! Downloaded {total} clips to '{OUTPUT_DIR}/'")
    print(f"Next step: Run 'python build_dataset.py' to extract poses.")


if __name__ == "__main__":
    main()
