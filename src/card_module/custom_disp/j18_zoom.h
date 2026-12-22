#ifndef J18_ZOOM
#define J18_ZOOM
/* J18: distance between calibrated focal lengths of one lens. Every map of the
 * lens is read at the same 64 codes; the positions are blended by focal length. */
#define J18_POINTS 64u
typedef struct { u32 n,hash,q0,dq,neg,band,focal[4]; int x[4][J18_POINTS]; u16 step[J18_POINTS]; } j18_zoom;
#endif
