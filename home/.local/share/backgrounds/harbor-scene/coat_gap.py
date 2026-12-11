"""Rotoscoped negative space between the coat and the lowest loose hair strand."""
import cv2 as cv
import numpy as np

# In the source crop (330,410), traced clockwise from the root of the
# lower strand to the edge of the phone frame, then back along the coat.
# Ten poses cover one repetition of the source movement.
POSES = [
 [(47,75),(68,85),(94,102),(116,143),(149,145),(149,214),(114,208),(85,188),(93,165),(74,152),(45,140),(44,109)],
 [(49,65),(70,69),(94,78),(116,95),(149,102),(149,204),(116,200),(89,181),(96,162),(75,147),(48,135),(46,108)],
 [(48,59),(70,60),(94,62),(116,67),(149,82),(149,198),(119,194),(95,178),(99,160),(77,146),(48,134),(46,108)],
 [(48,59),(71,57),(94,56),(116,55),(149,65),(149,193),(119,193),(94,179),(96,159),(74,145),(46,135),(45,107)],
 [(45,68),(70,70),(94,69),(116,68),(149,64),(149,197),(116,197),(88,184),(92,164),(73,151),(43,141),(42,110)],
 [(42,87),(70,89),(94,89),(116,88),(149,89),(149,204),(113,203),(80,192),(85,175),(68,160),(37,146),(37,116)],
 [(40,97),(71,107),(94,110),(116,112),(149,112),(149,216),(107,211),(76,198),(80,180),(63,165),(33,150),(34,119)],
 [(38,106),(69,116),(96,130),(122,141),(149,139),(149,225),(103,216),(70,204),(76,183),(61,167),(32,150),(34,122)],
 [(40,103),(70,119),(96,144),(119,166),(149,167),(149,224),(104,218),(73,201),(79,182),(63,166),(35,149),(35,117)],
 [(44,91),(71,109),(96,143),(120,159),(149,158),(149,222),(108,215),(78,198),(85,179),(66,162),(39,146),(40,113)]
]
POSES=np.asarray(POSES,dtype=np.float32)

def clear_background(alpha, source, frame):
    crop=source[410:666,330:480]
    fraction=(frame%100)/10
    i=int(fraction)
    points=POSES[i]+(fraction-i)*(POSES[(i+1)%len(POSES)]-POSES[i])
    opening=np.zeros(crop.shape[:2],np.uint8)
    cv.fillPoly(opening,[np.int32(np.rint(points))],255)
    # Snap the rotoscope guide to the inked fabric contour. Pixels of the
    # open dock cannot become foreground on a later frame because of its hue.
    dilated=cv.dilate(opening,np.ones((9,9),np.uint8))
    eroded=cv.erode(opening,np.ones((9,9),np.uint8))
    labels=np.where(opening>0,cv.GC_PR_BGD,cv.GC_PR_FGD).astype('uint8')
    labels[dilated==0]=cv.GC_FGD
    labels[eroded!=0]=cv.GC_BGD
    cv.grabCut(crop,labels,None,np.zeros((1,65)),np.zeros((1,65)),1,cv.GC_INIT_WITH_MASK)
    opacity=cv.GaussianBlur(np.uint8(labels%2)*255,(3,3),.55)
    section=alpha[410:666,330:480]
    np.minimum(section,opacity,out=section)
