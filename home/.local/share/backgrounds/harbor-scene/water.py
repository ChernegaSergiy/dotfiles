import cv2 as cv
import numpy as np

def ease(x):
    x=np.clip(x,0,1)
    return x*x*(3-2*x)

class Water:
    def __init__(self,base):
        self.wy,self.wx=np.indices((475,1550),dtype='float32')
        self.wy+=605
        self.surface=base[605:1080,:1550].astype('float32')
        self.watermask=np.zeros(base.shape[:2],'uint8')
        # Trace the quay and the underside of moored hulls in painting coordinates.
        poly=np.int32([(0,233),(35,232),(78,231),(104,225),(115,216),(150,216),(163,216),(180,213),(204,212),(212,209),(249,209),(260,212),(273,212),(277,209),(327,209),(346,210),(365,209),(401,210),(425,211),(425,219),(432,221),(426,226),(416,231),(406,235),(399,238),(376,239),(369,246),(356,251),(346,261),(335,269),(321,276),(198,360),(0,360)])*3
        cv.fillPoly(self.watermask,[poly],255)
        self.watermask=ease(cv.distanceTransform(self.watermask,cv.DIST_L2,3)[605:,:1550]/7)
        self.waterline=np.interp(self.wx[0],[0,280,350,610,790,1030,1550],[687,681,647,631,630,623,623]).astype('float32')[None,:]
        self.depth=np.maximum(0,self.wy-self.waterline)
        

    def draw(self,scene,phase):
        # Compress wave spacing toward the horizon. Slopes perturb the reflected viewing direction.
        z=np.log1p(self.depth/35)*47
        s1=np.sin(z*1.05+self.wx*.012-phase*3)
        s2=np.sin(z*1.87-self.wx*.019-phase*4+.75*s1)
        s3=np.sin(z*.61+self.wx*.031+phase*2)
        slope=.56*s1+.32*s2+.18*s3
        near=np.minimum(self.depth/340,1)
        rx=self.wx+(4+near*29)*(s2+.35*s3)
        ry=self.waterline-self.depth*.94+(3+near*28)*slope
        reflection=cv.remap(scene,rx.astype('float32'),ry.astype('float32'),cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE).astype('float32')
        # Preserve the painted water pigment below the reflection and break its existing highlights into ripples.
        pigment=cv.remap(self.surface,(self.wx+(2+near*7)*s2).astype('float32'),(self.wy-605+(1+near*2.5)*slope).astype('float32'),cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
        fresnel=(.32-.12*near+.14*slope)[:,:,None]
        radiance=pigment*(1-fresnel)+reflection*fresnel
        crest=np.maximum(0,slope-.49)**2*(15+23*near)
        radiance+=crest[:,:,None]*np.array([.84,.96,1.0])
        region=scene[605:,:1550]
        region[:]=np.clip(region+(radiance-region)*self.watermask[:,:,None],0,255)
