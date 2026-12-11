"""Two-dimensional moist-air transport for the looping harbor cloud sprite."""
from pathlib import Path
import cv2 as cv
import numpy as np

COUNT = 200
FOLDER = Path(__file__).parent / "layers"


def simulate():
    cel = cv.imread(str(FOLDER/"cloud-atlas.png"), cv.IMREAD_UNCHANGED)[:512,:512]
    cel = cv.resize(cel[140:375], (448,206), interpolation=cv.INTER_AREA)
    coverage = np.clip((cel[:,:,3].astype('float32')-5)/248,0,1)
    y,x = np.indices(coverage.shape,dtype='float32')
    # The painting locates the humid bank and supplies its lighting palette.
    # Only scalar vapor and condensate are stepped through time.
    envelope = cv.GaussianBlur(coverage,(0,0),4)
    source = -.24 + .63*envelope + .16*coverage
    luma=cv.cvtColor(cel[:,:,:3],cv.COLOR_BGR2GRAY).astype('float32')/255
    shade_reference=cv.GaussianBlur(luma*coverage,(0,0),2)/np.maximum(cv.GaussianBlur(coverage,(0,0),2),.01)
    texture=cv.GaussianBlur(luma,(0,0),.55)-cv.GaussianBlur(luma,(0,0),4)
    source+=.15*texture*coverage
    colors=cel[:,:,:3][coverage>.88]
    levels=cv.cvtColor(colors.reshape(-1,1,3),cv.COLOR_BGR2GRAY).ravel()
    palette=np.stack([np.median(colors[np.argsort(levels)[s]],axis=0)
                      for s in np.array_split(np.arange(len(colors)),128)]).astype('float32')
    # Wind shear and local convection are prescribed by a streamfunction;
    # its perpendicular gradient gives a divergence-free velocity field.
    rng=np.random.default_rng(912)
    thermals=[]
    for cy,cx in zip(*np.nonzero((envelope[::15,::19]>.25))):
        thermals.append((cx*19+rng.uniform(-5,5),cy*15,rng.uniform(7,17),
                         rng.uniform(0,2*np.pi),rng.choice([1,2]),rng.uniform(.65,1.25)))
    winds=[]
    for n in range(COUNT):
        phase=2*np.pi*n/COUNT
        stream=np.zeros_like(x)
        for cx,cy,r,p,frequency,strength in thermals:
            t=phase*frequency+p
            # A rising plume is accompanied by counter-rotating entrainment rolls.
            dx=(x-cx-5*np.sin(t))/r
            dy=(y-cy+4*np.cos(t))/r
            stream+=strength*r*dx*np.exp(-.5*dx*dx-.75*dy*dy)*(.65+.35*np.sin(t))
        ddy,ddx=np.gradient(stream)
        vx=.33+.12*(1-y/y.max())+ddy*.75
        vy=-ddx*.75
        winds.append(cv.convertMaps(x-vx,y-vy,cv.CV_16SC2))
    vapor=source.copy()
    liquid=np.zeros_like(source)
    tracer=shade_reference.copy()
    target=1.04+source
    # Mixing with environmental air and a height-dependent saturation threshold.
    saturation=1.02+.00065*(y-100)
    def advance(n):
        nonlocal vapor,liquid,tracer
        maps=winds[n]
        vapor=cv.remap(vapor,*maps,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
        liquid=cv.remap(liquid,*maps,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
        tracer=cv.remap(tracer,*maps,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
        tracer+=.24*(shade_reference-tracer)
        vapor+=(target-vapor)*.047
        exchange=np.maximum(-liquid,np.clip(vapor-saturation,-.09,.09)*.32)
        vapor-=exchange
        liquid=(liquid+exchange)*.955
    # Settle to the periodic solution before recording. The last-to-first step
    # is the same integration step as every other frame in the loop.
    for _ in range(3):
        for n in range(COUNT):
            advance(n)
    beginning=liquid.copy()
    frames=[]
    for n in range(COUNT):
        advance(n)
        # Optical depth and directional shading. Thin edges inherit the local
        # cloud color with a straight alpha channel, avoiding a dark matte.
        density=np.maximum(liquid-.052,0)
        alpha=1-np.exp(-density*7.8)
        upwind=cv.warpAffine(density,np.float32([[1,0,4],[0,1,4]]),(density.shape[1],density.shape[0]))
        light=np.clip(.55+1.12*(density-upwind)+2.65*(tracer-.78)+.43*texture,0,1)
        idx=np.uint8(light*127)
        color=palette[idx].copy()
        frames.append(np.dstack((color,255*alpha)).astype('uint8'))
    print("Periodic liquid residual:",float(np.abs(liquid-beginning).max()), flush=True)
    np.savez_compressed(FOLDER/"cloud-cycle.npz",frames=np.stack(frames))


if __name__ == "__main__":
    simulate()
