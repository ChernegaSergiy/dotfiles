"""Composite the simulated sprite cycle over a locally restored patch of harbor sky."""
from pathlib import Path

import cv2 as cv
import numpy as np


class CloudBank:
    width, height = 768, 540

    def __init__(self, base):
        patch = base[:self.height, :self.width].copy()
        # Boundary lies above the hills and the small cloud line on the horizon.
        contour = [(0,129),(39,129),(51,92),(114,86),(152,106),(193,111),
                   (222,145),(220,171),(257,173),(291,188),(306,215),
                   (304,242),(272,251),(170,250),(100,245),(0,246)]
        cut = np.zeros(patch.shape[:2], np.uint8)
        cv.fillPoly(cut, [np.int32(contour)*2], 255)
        cut = cv.GaussianBlur(cut,(0,0),6).astype(np.float32)[:,:,None]/255
        # Sample unobstructed blue sky at the same elevation, outside the edited bank.
        reference = base[:self.height,625:1010]
        clear = np.percentile(reference, 20, axis=1).astype(np.float32)
        clear = cv.GaussianBlur(clear[:,None,:],(1,35),7).reshape(-1,1,3)
        # Extend the local sky gradient under the cloud from surrounding
        # clear pixels. Preserve already-clear pixels at the perimeter.
        residual=patch.astype(np.float32)-clear
        weights=np.exp(-np.maximum(residual[:,:,2]-10,0)**2/500).astype(np.float32)
        small=cv.resize(weights,(192,135),interpolation=cv.INTER_AREA)
        weighted=cv.resize(residual*weights[:,:,None],(192,135),interpolation=cv.INTER_AREA)
        norm=cv.GaussianBlur(small,(0,0),12)
        correction=cv.GaussianBlur(weighted,(0,0),12)/np.maximum(norm[:,:,None],.012)
        fill=np.clip(clear+cv.resize(correction,(self.width,self.height)),0,255)
        contrast=np.max(np.abs(patch-fill),axis=2)
        cut*=np.clip((contrast-5)/24,0,1)[:,:,None]
        self.clean = patch*(1-cut)+fill*cut

        with np.load(Path(__file__).parent/'layers/cloud-cycle.npz') as archive:
            self.frames = archive['frames']

    def draw(self,frame,t):
        index=round(t*len(self.frames)/(2*np.pi))%len(self.frames)
        cel=self.frames[index].astype(np.float32)
        cel[:,:,:3]*=cel[:,:,3:]/255
        sprite=cv.resize(cel,(810,360),interpolation=cv.INTER_LINEAR)[:,42:42+self.width]
        sky=self.clean.copy()
        region=sky[145:505]
        region[:]=region*(1-sprite[:,:,3:]/255)+sprite[:,:,:3]
        frame[:self.height,:self.width]=np.clip(sky,0,255).astype(np.uint8)
