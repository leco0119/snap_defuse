// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Identical map coordinates on both devices. Positions use hundredths of a pixel. */
enum {
    MZ_W=420, MZ_H=272, MZ_R=8, MZ_UNIT=100, MZ_RING=24, MZ_PERIOD=8000,
    MZ_ESCORT_TRAVEL=3000, MZ_ESCORT_PAUSE=750,
    MZ_ESCORT_PERIOD=2*(MZ_ESCORT_TRAVEL+2*MZ_ESCORT_PAUSE),
    MZ_START_X=44, MZ_START_Y=222, MZ_RELAY_X=190, MZ_RELAY_Y=164,
    MZ_END_X=374, MZ_END_Y=44, MZ_SCANS=2, MZ_SHUTTERS=2, MZ_BEAM_R=2,
    MZ_SWEEPER=MZ_SCANS+MZ_SHUTTERS, MZ_BEAMS=MZ_SWEEPER+1,
    MZ_LIMIT=20, MZ_DEAD=3, MZ_HOLD=350, MZ_LEASE=180, MZ_RETRY=950
};
typedef enum { MZ_CENTER, MZ_MOVING, MZ_HIT, MZ_DOCKED, MZ_DONE } mz_phase_t;
typedef enum { MZ_NONE, MZ_FRAME, MZ_INFRARED, MZ_SWEEP } mz_hit_t;
typedef enum { MZ_CROSS, MZ_PENDULUM, MZ_SNAKE, MZ_ROTOR, MZ_SCISSORS, MZ_ESCORT, MZ_MAPS } mz_map_t;
static inline unsigned mz_period(unsigned map)
{
    return map==MZ_ESCORT?MZ_ESCORT_PERIOD:MZ_PERIOD;
}
/* Pads use whole pixels. All live geometry uses MZ_UNIT per pixel. */
typedef struct { uint16_t x,y; } mz_pad_t;
typedef struct { mz_pad_t start,relay,end; uint8_t beams; } mz_course_t;
typedef struct { int x,y; } mz_point_t;
/* Active segments are a..b and c..d. Equal inner tips form a continuous ray. */
typedef struct { mz_point_t a,b,c,d; } mz_beam_t;
typedef struct {
    uint16_t x,y,clock,hold;
    int8_t horizontal,vertical; /* Expert roll and field pitch, in degrees. */
    uint8_t phase,hit,map;
    bool relay,practice;
} mz_state_t;

unsigned mz_window(unsigned clock,bool *open);
const mz_course_t *mz_course(unsigned map);
mz_beam_t mz_obstacle(const mz_state_t *m,unsigned index);
mz_point_t mz_escort_center(const mz_state_t *m);
mz_beam_t mz_beam(unsigned index,unsigned clock,bool relay);
mz_hit_t mz_contact(const mz_state_t *m);
void mz_start(mz_state_t *m,uint32_t seed,bool practice,unsigned map);
void mz_recenter(mz_state_t *m);
/* Tick only with fresh inputs from both players. After a hit, continue
   ticking for a checkpoint retry only if the game is still active. */
mz_hit_t mz_tick(mz_state_t *m,uint32_t ms);
