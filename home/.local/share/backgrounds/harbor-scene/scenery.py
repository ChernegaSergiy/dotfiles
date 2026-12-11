from pathlib import Path
"""Source coordinates for the boats are in a 960 by 540 preview of the painting."""
import cv2 as cv
import numpy as np

BOATS = [
    ((78,344),2.0,0.2,[(17,331),(39,329),(47,317),(72,316),(80,311),(80,190),(77,185),(79,181),(82,189),(84,200),(98,218),(115,245),(126,271),(137,310),(131,313),(143,322),(154,324),(149,334),(141,344),(124,349),(41,349),(21,343)]),
    ((210,323),2.8,1.65,[(179,315),(191,312),(202,307),(207,253),(207,246),(210,255),(221,273),(229,303),(230,310),(236,313),(240,315),(235,322),(189,326),(179,322)]),
    ((271,319),2.45,2.9,[(244,311),(254,308),(262,304),(264,246),(263,237),(266,247),(281,270),(287,299),(286,305),(303,310),(306,312),(300,318),(251,322),(243,318)]),
    ((398,312),3.0,4.45,[(382,309),(386,306),(395,277),(397,272),(398,279),(407,293),(410,305),(414,310),(406,315),(387,316)]),
]

def foreground_hole(image):
    # Retouch pixels hidden by the original portrait. All visible scenery is
    # sampled from the original painting. This patch has no pixels outside the hole.
    patch=cv.imread(str(Path(__file__).parent/'layers'/'portrait-fill.png'),cv.IMREAD_UNCHANGED)
    donor=patch[:,:,:3]
    mask=patch[:,:,3]
    weight=np.clip(cv.distanceTransform(mask,cv.DIST_L2,5)/14,0,1)[:,:,None]
    return np.uint8(image*(1-weight)+donor*weight)

class Boat:
    def __init__(self,base,index,definition):
        anchor,self.roll,self.phase,points=definition
        points=np.int32(points)*2
        if index == 0:
            from left_boat import matte
            traced = matte(base.shape[:2])
            x,y,w,h=cv.boundingRect(traced)
        else:
            x,y,w,h=cv.boundingRect(points)
        self.x,self.y=x-18,y-12
        self.pivot=(2*anchor[0]-self.x,2*anchor[1]-self.y)
        self.size=(w+36,h+24)
        box=(slice(self.y,self.y+self.size[1]),slice(self.x,self.x+self.size[0]))
        self.mask=np.zeros(base.shape[:2],np.uint8)
        cv.fillPoly(self.mask,[points],255,lineType=cv.LINE_AA)
        hull=self.mask[box].copy()
        pixels=base[box].copy()
        # Refine broad sail silhouettes against surrounding sea and sky.
        gc=np.where(hull>128,cv.GC_PR_FGD,cv.GC_BGD).astype('uint8')
        gc[cv.erode(hull,np.ones((5,5),np.uint8))==255]=cv.GC_FGD
        cv.grabCut(pixels,gc,None,np.zeros((1,65)),np.zeros((1,65)),2,cv.GC_INIT_WITH_MASK)
        alpha=cv.GaussianBlur(np.uint8(gc%2)*255,(3,3),.65)
        if index == 0:
            alpha=traced[box].copy()
        self.mask[box]=alpha
        self.rgba=np.dstack((pixels,alpha))
        self.box=box
    def draw(self,frame,t):
        angle=self.roll*(.8*np.sin(t+self.phase)+.2*np.sin(2*t-self.phase))
        m=cv.getRotationMatrix2D(self.pivot,angle,1)
        m[:,2]+=(1.1*np.cos(t+self.phase),2.7*np.sin(2*t+self.phase))
        if not hasattr(self,"premultiplied"):
            self.premultiplied=self.rgba.astype("float32")
            self.premultiplied[:,:,:3]*=self.premultiplied[:,:,3:]/255
        layer=cv.warpAffine(self.premultiplied,m,self.size)
        frame[self.box]=frame[self.box]*(1-layer[:,:,3:]/255)+layer[:,:,:3]

from pier import pier_mask

class Harbor:
    def __init__(self,painting,folder):
        folder.mkdir(exist_ok=True,parents=True)
        self.background=foreground_hole(painting)
        self.boats=[Boat(painting,k,b) for k,b in enumerate(BOATS)]
        remove=np.maximum.reduce([b.mask for b in self.boats])
        # Use neighboring sky and water at matching elevation for the narrow
        # strips revealed as the masts and hulls move.
        painted=self.background.copy()
        for boat,offset in zip(self.boats,[320,205,101,95]):
            y,x=np.indices(boat.mask.shape,dtype=np.float32)
            donor=cv.remap(painted,x+offset,y,cv.INTER_LINEAR,borderMode=cv.BORDER_REFLECT)
            weight=cv.GaussianBlur(cv.dilate(boat.mask,np.ones((5,5),np.uint8)),(0,0),1.3).astype('float32')[:,:,None]/255
            self.background=np.uint8(self.background*(1-weight)+donor*weight)
        # Restore the narrow gaps between the left boat's mast and standing rigging.
        left_region=np.s_[316:703,:326]
        footprint=cv.dilate(self.boats[0].mask[left_region],np.ones((5,5),np.uint8))
        self.background[left_region]=cv.inpaint(painting[left_region],footprint,6,cv.INPAINT_TELEA)
        plate_path=folder/'harbor.png'
        if plate_path.exists():
            self.background=cv.imread(str(plate_path))
        else:
            cv.imwrite(str(plate_path),self.background)
        for k,b in enumerate(self.boats,1):
            path=folder/f'boat-{k}.png'
            if path.exists():
                b.rgba=cv.imread(str(path),cv.IMREAD_UNCHANGED)
            else:
                cv.imwrite(str(path),b.rgba)
        self.pier = pier_mask()
        self.fixed = self.background.copy()
        self.fixed[:720, :900] = painting[:720, :900]
        for boat in self.boats:
            cover = self.pier[boat.box].astype('float32') / 255
            boat.rgba[:,:,3] = np.uint8(boat.rgba[:,:,3] * (1-cover))

    def draw_pier(self,frame):
        cv.copyTo(self.fixed,self.pier,frame)
    def frame(self,t):
        frame=self.background.copy()
        for b in self.boats:b.draw(frame,t)
        return frame
