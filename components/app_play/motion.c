// SPDX-License-Identifier: Apache-2.0
#include "motion.h"
#include <math.h>

enum { STALE_MS=150, QUIET_DEGREES=3 };

static int8_t angle(float component, float z)
{
    int degrees=(int)lroundf(atan2f(component,z)*57.29577951f);
    return (int8_t)(degrees>=-QUIET_DEGREES && degrees<=QUIET_DEGREES?0:degrees);
}

static void project(motion_t *m)
{
    float x=m->gravity.x,y=m->gravity.y,z=m->gravity.z;
    float side,forward;
    switch (m->right_axis) {
    case -1: side=-x; forward=-y; break;
    case  2: side= y; forward=-x; break;
    case -2: side=-y; forward= x; break;
    default: side= x; forward= y; break;
    }
    m->roll=angle(side,hypotf(forward,z));
    m->pitch=angle(forward,hypotf(side,z));
}

bool motion_fresh(const motion_t *m, uint32_t now)
{
    return m->valid && now-m->gravity.ms<=STALE_MS;
}

bool motion_feed(motion_t *m, motion_sample_t s)
{
    float norm=s.x*s.x+s.y*s.y+s.z*s.z;
    if (!(norm>=0.64f && norm<=1.44f && s.z>=-0.05f)) {
        if (s.z< -0.05f) m->valid=false;
        return false;
    }
    /* Reject dynamic acceleration and use a 45 ms low-pass time constant.
       First sample after a gap must not inherit a previous grip. */
    if (motion_fresh(m,s.ms)) {
        float dt=(float)(s.ms-m->gravity.ms);
        float alpha=dt/(45.0f+dt);
        s.x=m->gravity.x+alpha*(s.x-m->gravity.x);
        s.y=m->gravity.y+alpha*(s.y-m->gravity.y);
        s.z=m->gravity.z+alpha*(s.z-m->gravity.z);
    }
    if (!m->right_axis) m->right_axis=1;
    m->valid=true;
    m->gravity=s;
    project(m);
    return true;
}

bool motion_align_right(motion_t *m, uint32_t now)
{
    if (!motion_fresh(m,now)) return false;
    float x=m->gravity.x,y=m->gravity.y;
    if (fabsf(x)>=0.45f && fabsf(y)<0.24f) m->right_axis=x<0?-1:1;
    else if (fabsf(y)>=0.45f && fabsf(x)<0.24f) m->right_axis=y<0?-2:2;
    else return false;
    m->aligned=true;
    project(m);
    return true;
}

int motion_maze_angle(const motion_t *m, bool field)
{
    /* With the stock S31 mounting, lowering the top gives -Y and lowering
       the right gives -X. An explicit right-down calibration already maps
       both axes to the screen. Keep the gravity-button projection intact. */
    int angle=field?m->pitch:m->roll;
    return m->aligned?angle:-angle;
}
