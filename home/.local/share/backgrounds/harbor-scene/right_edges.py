import cv2 as cv
import numpy as np

def ease(x):
    x=np.clip(x,0,1)
    return x*x*(3-2*x)

def make_masks(cap,start,end,mask,gray,mapping,refgray,remap):
    samples=[];priors=[]
    cap.set(cv.CAP_PROP_POS_FRAMES,start)
    for _ in range(start,end):
        ok,f=cap.read();assert ok
        prior=remap(mask,mapping(gray(f),refgray))
        samples.append(f[:,265:].copy());priors.append(prior[:,265:])
    samples=np.stack(samples)
    # Identify exposed harbor colors through moving locks. Positive red-green
    # chroma distinguishes lavender hair from the sea, sky and blue mast.
    signed=samples.astype(np.int16)
    rg=signed[:,:,:,2]-signed[:,:,:,1]
    idx=np.argmin(np.abs(rg-np.percentile(rg,15,axis=0)),axis=0)
    y,x=np.indices(idx.shape)
    background=signed[idx,y,x]
    bg_rg=background[:,:,2]-background[:,:,1]
    x=x+265
    locks=((y>156)&(y<408)&(x>310))|((y>411)&(y<565)&(x>345))
    weights=ease((x-285)/43).astype('float32')
    votes=[]
    for n,(f,p) in enumerate(zip(samples,priors)):
        near=cv.dilate(p,np.ones((55,55),np.uint8))>0
        # Follow the image where a narrow lock moves beyond the flow prior.
        band=locks & ((y<393)|((y>412)&(y<548)))
        candidate=near|band
        d=rg[n]-bg_rg
        chroma=rg[n]
        reliable_bg=(bg_rg<10)
        prob=np.where(reliable_bg,ease((d-3)/16)*ease((chroma+5)/14),ease((chroma-3)/17))
        # Overlapping hair that stays in place across the entire clip.
        prob=np.maximum(prob,ease((chroma-11)/12))
        hard_core=cv.erode(p,np.ones((15,15),np.uint8))>244
        hard_bg=~candidate
        labels=np.where(p>130,3,2).astype('uint8')
        labels[hard_core]=1
        labels[band]=np.where(prob[band]>.4,3,2)
        labels[band&(prob>.91)]=1
        labels[band&(prob<.03)&(d<4)&(chroma<5)]=0
        labels[hard_bg]=0
        cv.grabCut(f,labels,None,np.zeros((1,65)),np.zeros((1,65)),2,cv.GC_INIT_WITH_MASK)
        fg=np.uint8(labels%2)*255
        # Thin strands have partially covered edge pixels.
        alpha=cv.GaussianBlur(fg,(3,3),.65).astype('float32')
        hair=band&(cv.dilate(fg,np.ones((5,5),np.uint8))>0)
        alpha[hair]=.63*alpha[hair]+.37*255*prob[hair]
        votes.append(alpha.astype('uint8'))
    # The original phone shot has its own post and paving at torso height.
    # These are visible at two complementary poses: the ribbon is low at
    # frame 80 and high at frame 30. Use those unobscured source pixels to
    # identify the background even when GrabCut classifies it as clothing.
    split=ease((y-468)/12).astype("float32")[:,:,None]
    def clean_pose(phase):
        indices=[k for k in range(len(samples)) if abs((k-phase+50)%100-50)<=2]
        return np.median(samples[indices],axis=0).astype("float32")
    clear=clean_pose(80)*(1-split)+clean_pose(30)*split
    torso=ease((x-386)/20)*ease((y-386)/20)*ease((588-y)/18)
    # Transport both adjacent mattes to the current pose before combining.
    flow=cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_MEDIUM)
    grays=[cv.cvtColor(f,cv.COLOR_BGR2GRAY) for f in samples]
    gx=(x-265).astype('float32');gy=y.astype('float32')
    result=[]
    for n,v in enumerate(votes):
        aligned=[v]
        for k in [(n-1)%len(votes),(n+1)%len(votes)]:
            vec=flow.calc(grays[n],grays[k],None)
            aligned.append(cv.remap(votes[k],gx+vec[:,:,0],gy+vec[:,:,1],cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE))
        consensus=np.median(aligned,axis=0)
        alpha=priors[n]*(1-weights)+weights*(.78*consensus+.22*v)
        # Compare chroma as well as RGB so soft changes in the original
        # lighting cannot punch a moving rectangular hole in the new mast.
        delta=samples[n].astype("float32")-clear
        chroma=np.max(delta,axis=2)-np.min(delta,axis=2)
        distance=np.maximum(chroma,.55*np.max(np.abs(delta),axis=2))
        moving=ease((distance-8)/18)
        result.append(np.uint8(alpha*(1-torso+torso*moving)))
    return result

def extend_sleeve(scene,f,a):
    # The phone frame clips the outermost few pixels of the left sleeve.
    # Finish that short arc using its moving endpoints and its own edge color.
    col=a[380:510,0].astype(float)/255
    ys=np.flatnonzero(col>.65)
    if len(ys)<4:return
    top,bottom=ys[0],ys[-1]
    y=np.arange(130)
    radius=np.sqrt(np.maximum(0,1-((y-(top+bottom)/2)/max(1,(bottom-top)/2))**2))
    extent=np.minimum(10,(bottom-top)*.32)*radius
    offset=np.arange(14,0,-1)
    coverage=ease((extent[:,None]-offset+.8)/1.4)*col[:,None]
    edge=f[380:510,:1].repeat(14,axis=1)
    edge=cv.resize(edge,(18,164));coverage=cv.resize(coverage,(18,164))[:,:,None]
    patch=scene[481:645,1295:1313]
    patch[:]=patch*(1-coverage)+edge*coverage
