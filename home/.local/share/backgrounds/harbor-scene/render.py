import cv2 as cv, numpy as np, subprocess as sp
from pathlib import Path
import sys
import os
import tempfile
cv.setNumThreads(2)
h=Path.home()
def read(path,size):
    return cv.resize(cv.imread(str(path)),size,interpolation=cv.INTER_LANCZOS4)
still=read(h/'.local/share/backgrounds/summer-harbor.png',(1920,1080))
source=Path(__file__).resolve().parent/'assets'/'harbor-source.mp4'
cap=cv.VideoCapture(str(source))
frames=[]
while True:
    ok,f=cap.read()
    if not ok:break
    frames.append(cv.resize(f,(120,214)))
cap.release()
frames=np.array(frames)
roi=frames[:,10:150,20:115].astype(np.float32)
# Choose a long loop with a matching pose and motion at the cut.
score,i,j=min((np.abs(roi[a:a+3]-roi[b:b+3]).mean(),a,b) for a in range(0,60,2) for b in range(230,len(roi)-4,2))
print('loop',i,j,score,flush=True)
cap=cv.VideoCapture(str(source))
ok,ref=cap.read()
assert ref.shape[:2]==(854,480)
def gray(f):return cv.cvtColor(cv.resize(f,(240,427)),cv.COLOR_BGR2GRAY)
refgray=gray(ref)
dis=cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_FAST)
gx,gy=np.meshgrid(np.arange(480,dtype=np.float32),np.arange(854,dtype=np.float32))
def mapping(a,b):
    flow=cv.resize(dis.calc(a,b,None),(480,854))*2
    return gx+flow[:,:,0],gy+flow[:,:,1]
def remap(im,m):
    return cv.remap(im,*m,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
# A clean luminance reference in character coordinates, resistant to passing white haze.
samples=[]
for k in range(0,len(frames),14):
    cap.set(cv.CAP_PROP_POS_FRAMES,k);ok,f=cap.read()
    aligned=remap(f,mapping(refgray,gray(f)))
    samples.append(cv.resize(cv.GaussianBlur(aligned,(0,0),12),(120,214)))
tone=cv.resize(np.percentile(samples,18,axis=0).astype(np.uint8),(480,854))
outline=[(0,442),(26,410),(82,403),(88,366),(99,356),(105,321),(126,302),(149,292),(117,281),(94,253),(81,227),(81,184),(90,116),(104,100),(90,63),(114,69),(135,74),(167,61),(198,61),(208,40),(227,65),(256,78),(284,98),(310,130),(332,170),(347,211),(346,233),(389,251),(440,268),(479,286),(479,351),(450,330),(427,306),(401,293),(357,282),(322,274),(280,250),(249,247),(247,267),(270,276),(224,277),(217,264),(218,294),(253,306),(269,328),(282,354),(310,378),(324,402),(328,439),(351,452),(381,443),(366,462),(425,478),(479,487),(479,515),(398,504),(372,503),(367,551),(395,570),(412,584),(407,602),(453,617),(479,615),(479,853),(79,853),(51,791),(47,738),(58,693),(73,669),(60,640),(33,616),(23,591),(22,527),(29,486),(21,456),(0,464)]
mask=np.zeros(ref.shape[:2],np.uint8)
cv.fillPoly(mask,[np.int32(outline)],255)
def refine(f,m):
    inner=cv.erode(m,np.ones((11,11),np.uint8));outer=cv.dilate(m,np.ones((15,15),np.uint8))
    g=np.where(inner>220,1,np.where(m>127,3,np.where(outer>32,2,0))).astype(np.uint8)
    cv.grabCut(f,g,None,np.zeros((1,65)),np.zeros((1,65)),1,cv.GC_INIT_WITH_MASK)
    return cv.GaussianBlur(np.uint8(g%2)*255,(3,3),.7)
mask=refine(ref,mask)
# Open spaces between the loose locks show the new background.
for gap in [[(86,193),(92,169),(100,210),(117,244),(134,265),(135,285),(116,275),(99,252),(89,231)],[(344,244),(370,253),(415,271),(428,278),(395,272),(369,264)]]:
    cv.fillPoly(mask,[np.int32(gap)],0)
# Build one consensus silhouette in the reference pose. Later frames only
# transport this matte, so white fabric cannot switch to background labels.
votes=[]
for k in range(i,j,6):
    cap.set(cv.CAP_PROP_POS_FRAMES,k)
    ok,sample=cap.read()
    sg=gray(sample)
    current=refine(sample,remap(mask,mapping(sg,refgray)))
    votes.append(remap(current,mapping(refgray,sg)))
occupancy=np.median(votes,axis=0)
solid=(occupancy>=155).astype(np.uint8)
nlabels,labels,stats,_=cv.connectedComponentsWithStats(solid)
solid=np.uint8(labels==1+np.argmax(stats[1:,cv.CC_STAT_AREA]))
# Fill small holes inside the body, retaining openings between flying strands.
contours,_=cv.findContours(solid.copy(),cv.RETR_EXTERNAL,cv.CHAIN_APPROX_SIMPLE)
filled=np.zeros_like(solid)
cv.drawContours(filled,contours,-1,1,cv.FILLED)
solid[310:]=filled[310:]
for gap in [[(345,243),(377,254),(414,270),(421,276),(384,265),(365,259)],
            [(283,183),(290,169),(291,195),(286,205),(279,209)],
            [(296,207),(308,211),(317,210),(310,219)],
            [(307,227),(324,231),(328,239),(318,235)]]:
    cv.fillPoly(solid,[np.int32(gap)],0)
# Pull the edge just inside the source silhouette and antialias that edge.
distance=cv.distanceTransform(solid,cv.DIST_L2,5)
mask=np.uint8(np.clip((distance-1.35)/1.55,0,1)*255)
from scenery import Harbor
from water import Water
harbor=Harbor(still,Path(__file__).parent/'layers')
water=Water(harbor.background)
def blend(dst,src,alpha):
    return cv.blendLinear(dst,src,1-alpha,alpha)
import right_edges
from coat_gap import clear_background
from chest_edge import clear_chest, remove_source_post
right=right_edges.make_masks(cap,i,j,mask,gray,mapping,refgray,remap)
cap.set(cv.CAP_PROP_POS_FRAMES,i)
target=Path(sys.argv[1]) if len(sys.argv)>1 else h/'.local/share/backgrounds/summer-harbor.mp4'
with tempfile.NamedTemporaryFile(dir=target.parent,suffix='.mp4',delete=False) as temp:
    staging=temp.name
out=sp.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','bgr24','-s','1920x1080','-r','30','-i','-','-an','-c:v','mpeg4','-q:v','2','-g','30','-pix_fmt','yuv420p','-movflags','+faststart',staging],stdin=sp.PIPE)
for n in range(j-i):
    ok,f=cap.read();assert ok
    m=mapping(gray(f),refgray)
    a=remap(mask,m)
    a[:,265:]=right[n]
    clear_background(a,f,n)
    clear_chest(a,f)
    remove_source_post(a,f,n)
    correction=cv.subtract(cv.GaussianBlur(f,(0,0),12),remap(tone,m))
    f=cv.subtract(f,np.uint8(correction*.88))
    phase=2*np.pi*n/(j-i)
    scene=harbor.frame(phase)
    water.draw(scene,phase)
    harbor.draw_pier(scene)
    right_edges.extend_sleeve(scene,f,a)
    fg=cv.resize(f,(607,1080),interpolation=cv.INTER_CUBIC)
    
    matte=cv.resize(a,(607,1080)).astype('float32')/255
    scene[:,1313:]=blend(scene[:,1313:],fg,matte)
    out.stdin.write(scene.tobytes())
out.stdin.close();assert out.wait()==0
sp.run(["ffmpeg","-v","error","-xerror","-i",staging,"-f","null","-"],check=True)
os.replace(staging,target)
