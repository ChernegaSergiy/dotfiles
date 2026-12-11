"""Keep the knit top opaque and the exposed strip alongside it transparent."""
import cv2 as cv
import numpy as np


def garment_edge(frame):
    # Guide points on the outside of the knit top, in phone-video coordinates.
    ys=np.arange(312,426)
    guide=np.interp(ys,[312,327,345,360,375,390,405,425],
                          [256,264,276,293,309,319,323,323])
    offsets=np.arange(-14,15)
    xs=np.rint(guide[:,None]+offsets).astype(int)
    image=cv.GaussianBlur(frame,(3,3),.7).astype(np.float32)
    warm=image[:,:,2]-image[:,:,0]
    # The outside of the shirt changes from warm fabric to a cooler background.
    contrast=warm[ys[:,None],xs-2]-warm[ys[:,None],xs+2]
    gradient=np.linalg.norm(image[ys[:,None],xs-2]-image[ys[:,None],xs+2],axis=2)
    cost=.18*np.abs(offsets)[None,:]-.55*contrast-.35*gradient
    back=np.zeros(cost.shape,np.int32)
    total=cost[0].copy()
    for row in range(1,len(ys)):
        step=np.abs(xs[row,:,None]-xs[row-1,None,:])
        proposals=total[None,:]+.8*np.abs(offsets[:,None]-offsets)+np.where(step>3,10000,0)
        back[row]=np.argmin(proposals,axis=1)
        total=proposals.min(axis=1)+cost[row]
    pos=int(total.argmin())
    edge=np.empty(len(ys),np.float32)
    for row in range(len(ys)-1,-1,-1):
        edge[row]=xs[row,pos]
        pos=back[row,pos]
    return ys,edge


def clear_chest(alpha,frame):
    ys,edge=garment_edge(frame)
    # Limit the correction to the shirt's perimeter. Loose locks farther away
    # retain their own matte. Taper into the collar and lower ribbon mattes.
    x=np.arange(frame.shape[1])[None,:]
    distance=x-edge[:,None]
    weight=np.clip((ys-312)/14,0,1)*np.clip((425-ys)/13,0,1)
    blend=weight[:,None]*np.clip((distance+15)/7,0,1)*np.clip((33-distance)/12,0,1)
    shape=255*np.clip(.5-distance,0,1)
    alpha[ys]=np.uint8(alpha[ys]*(1-blend)+shape*blend)
    # A sliver of plate can also be classified as a floating foreground island.
    # Keep components attached to the actor, including faint strand connections.
    count,labels,stats,_=cv.connectedComponentsWithStats(np.uint8(alpha>3),8)
    if count>1:
        main=1+np.argmax(stats[1:,cv.CC_STAT_AREA])
        roi=np.s_[337:426,300:449]
        alpha[roi]=np.where(labels[roi]==main,alpha[roi],0)

# Negative space above the lavender strand, traced in the source clip.
# Each pose gives the fabric/strand junction followed by the upper strand
# boundary at source x=335, 345, 355, 365, 375, and 385.
POST_POSES = np.float32([
    [325,420,425,429,432,434,435,432],
    [326,413,417,421,423,424,424,422],
    [326,412,415,418,420,420,420,417],
    [326,420,423,426,427,427,425,418],
    [325,429,433,436,437,436,433,426],
    [324,437,443,447,449,450,448,435],
    [322,437,453,457,459,460,460,447],
    [322,433,452,458,462,464,464,458],
    [323,432,445,451,455,459,459,451],
    [323,427,434,440,444,447,447,443],
])

def remove_source_post(alpha,frame,n):
    # The phone-camera post is partly beige. Use its position between the
    # two contours, not a chroma threshold that can switch from frame to frame.
    t=(n%100)/10
    k=int(t)
    pose=(1-(t-k))*POST_POSES[k]+(t-k)*POST_POSES[(k+1)%10]
    junction,height=pose[:2]
    bottom=list(zip([335,345,355,365,375,385],pose[2:]))
    polygon=[(311,377),(385,377),*reversed(bottom),(junction,height),
             (325,410),(324,399),(320,390)]
    ox,oy=300,367
    roi=np.s_[oy:477,ox:391]
    hole=np.zeros((110,91),np.uint8)
    cv.fillPoly(hole,[np.int32(np.rint(np.asarray(polygon)-[ox,oy]))],255)
    kernel=np.ones((7,7),np.uint8)
    inner=cv.erode(hole,kernel); outer=cv.dilate(hole,kernel)
    labels=np.where(hole>0,cv.GC_PR_BGD,cv.GC_PR_FGD).astype('uint8')
    labels[inner>0]=cv.GC_BGD
    labels[outer==0]=cv.GC_FGD
    cv.grabCut(frame[roi],labels,None,np.zeros((1,65)),np.zeros((1,65)),2,cv.GC_INIT_WITH_MASK)
    keep=cv.GaussianBlur(np.uint8(labels%2)*255,(3,3),.5)
    np.minimum(alpha[roi],keep,out=alpha[roi])
