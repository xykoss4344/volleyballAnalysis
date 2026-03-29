
import sys,json,os,cv2,traceback
import mediapipe as mp
from mediapipe.tasks import python as mpt
from mediapipe.tasks.python import vision as mpv
def main():
    if len(sys.argv)<3: print("ERROR need video+model"); sys.exit(1)
    vp,mp_=sys.argv[1],sys.argv[2]
    bbox=None
    if len(sys.argv)>=7:
        try: bbox=[float(sys.argv[3]),float(sys.argv[4]),float(sys.argv[5]),float(sys.argv[6])]
        except: pass
    for p in [vp,mp_]:
        if not os.path.exists(p): print(f"ERROR not found: {p}"); sys.exit(1)
    cap=cv2.VideoCapture(vp)
    if not cap.isOpened(): print(f"ERROR open: {vp}"); sys.exit(1)
    tot=int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); fps=cap.get(cv2.CAP_PROP_FPS) or 30.0
    fw=int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)); fh=int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    if bbox:
        pad=0.15; bx=max(0.,bbox[0]-bbox[2]*pad); by=max(0.,bbox[1]-bbox[3]*pad)
        bw=min(1.-bx,bbox[2]*(1.+2*pad)); bh=min(1.-by,bbox[3]*(1.+2*pad)); bbox=[bx,by,bw,bh]
    opts=mpv.PoseLandmarkerOptions(
        base_options=mpt.BaseOptions(model_asset_path=mp_),
        running_mode=mpv.RunningMode.VIDEO,num_poses=1,
        min_pose_detection_confidence=0.4,min_pose_presence_confidence=0.4,min_tracking_confidence=0.4,
        output_segmentation_masks=False)
    frames=[]; cnt=0
    with mpv.PoseLandmarker.create_from_options(opts) as lmk:
        fi=0
        while True:
            ret,frm=cap.read()
            if not ret: break
            cx,cy,cw,ch=0,0,fw,fh
            if bbox and bbox[2]>0 and bbox[3]>0:
                x1=max(0,int(bbox[0]*fw)); y1=max(0,int(bbox[1]*fh))
                x2=min(fw,int((bbox[0]+bbox[2])*fw)); y2=min(fh,int((bbox[1]+bbox[3])*fh))
                if x2>x1+16 and y2>y1+16: frm=frm[y1:y2,x1:x2]; cx,cy,cw,ch=x1,y1,x2-x1,y2-y1
            rgb=cv2.cvtColor(frm,cv2.COLOR_BGR2RGB)
            img=mp.Image(image_format=mp.ImageFormat.SRGB,data=rgb)
            res=lmk.detect_for_video(img,int((fi/fps)*1000))
            if res.pose_landmarks and len(res.pose_landmarks)>0:
                l=[]
                for lm2 in res.pose_landmarks[0]:
                    l.append([round((cx+lm2.x*cw)/fw,5),round((cy+lm2.y*ch)/fh,5),
                               round(float(lm2.z),5),round(float(lm2.visibility) if hasattr(lm2,'visibility') else 1.,3)])
                frames.append(l); cnt+=1
            else: frames.append([])
            fi+=1
            if fi%30==0: print(f"PROGRESS {fi}/{tot}",flush=True)
    cap.release()
    out=vp+"_poses.json"
    with open(out,'w') as f: json.dump({"version":1,"fps":fps,"total_frames":tot,"width":fw,"height":fh,"landmark_count":33,"frames":frames},f,separators=(',',':'))
    print(f"DONE {cnt}/{tot}",flush=True)
if __name__=="__main__":
    try: main()
    except Exception as e: traceback.print_exc(); print(f"ERROR {e}",flush=True); sys.exit(1)
