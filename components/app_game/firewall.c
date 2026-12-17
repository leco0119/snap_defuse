// SPDX-License-Identifier: Apache-2.0
#include "include/firewall.h"
#include "deal_rng.h"

/* Outer pockets separated by the two gates. Entrance and exit tiles are
   deliberately excluded so both players have time to get their bearings. */
fw_state_t fw_deal(uint32_t seed)
{
    static const uint8_t north[] = {0, 2, 3, 4, 5, 7, 8, 9};
    static const uint8_t south[] = {15, 20, 21};
    enum { PAIRS = sizeof north * sizeof south, WAYS = 2 * PAIRS };
    uint32_t n;
    do {
        n = draw(&seed);
    } while (n >= UINT32_MAX - UINT32_MAX % WAYS);
    n %= WAYS;
    bool reverse = n >= PAIRS;
    n %= PAIRS;
    uint8_t start = reverse ? south[n / sizeof north] : north[n / sizeof south];
    uint8_t goal = reverse ? north[n % sizeof north] : south[n % sizeof south];
    return (fw_state_t){.pos=start, .safe=start, .goal=goal};
}

/* Shared by hit testing and the expert blueprint. A set bit closes the
   right or lower edge of the corresponding cell. */
bool fw_wall(unsigned a, unsigned b)
{
    static const uint8_t right[] = {0, 0x03, 0, 0, 0x02};
    static const uint8_t below[] = {0, 0x1d, 0x17, 0x05, 0};
    if (a >= FW_CELLS || b >= FW_CELLS) return true;
    unsigned first = a < b ? a : b, last = a < b ? b : a;
    unsigned row = first / FW_SIDE, col = first % FW_SIDE;
    if (last == first + 1 && col + 1 < FW_SIDE) return (right[row] & (1u << col)) != 0;
    if (last == first + FW_SIDE) return (below[row] & (1u << col)) != 0;
    return true;
}

bool fw_safe(unsigned cell)
{
    return cell < FW_CELLS && cell != FW_A_CELL && cell != FW_B_CELL &&
           (cell < FW_LASER_FIRST || cell > FW_LASER_LAST);
}

unsigned fw_laser_cell(uint32_t elapsed)
{
    unsigned step = elapsed / FW_LASER_MS % 4;
    return FW_LASER_FIRST + (step == 3 ? 1 : step);
}

bool fw_laser_right(uint32_t elapsed)
{
    return elapsed / FW_LASER_MS % 4 < 2;
}

fw_event_t fw_move(fw_state_t *f, unsigned direction, uint32_t elapsed)
{
    static const int delta[] = {-FW_SIDE, 1, FW_SIDE, -1};
    if (direction > FW_LEFT) return FW_NONE;
    int to = f->pos + delta[direction];
    if (to < 0 || to >= FW_CELLS ||
        ((direction == FW_LEFT || direction == FW_RIGHT) && to / FW_SIDE != f->pos / FW_SIDE))
        return FW_NONE;
    if (fw_wall(f->pos, (unsigned)to)) return FW_WALL;
    if (to == FW_A_CELL && f->gate != FW_A) return FW_LOCKED_A;
    if (to == FW_B_CELL && f->gate != FW_B) return FW_LOCKED_B;
    if ((unsigned)to == fw_laser_cell(elapsed)) {
        f->pos = f->safe;
        return FW_LASER;
    }
    f->pos = (uint8_t)to;
    if (fw_safe(f->pos)) f->safe = f->pos;
    return f->pos == f->goal ? FW_GOAL : FW_MOVED;
}

fw_event_t fw_close(fw_state_t *f)
{
    if (!f->gate) return FW_NONE;
    unsigned cell = f->gate == FW_A ? FW_A_CELL : FW_B_CELL;
    f->cool_ms[f->gate - 1] = FW_COOL_MS;
    f->gate = FW_SHUT;
    f->left_ms = 0;
    if (f->pos != cell) return FW_NONE;
    f->pos = f->safe;
    return FW_BOUNCE;
}

void fw_leave(fw_state_t *f)
{
    fw_close(f);
    f->pos = f->safe;
    ++f->epoch;
}

fw_event_t fw_tick(fw_state_t *f, uint32_t elapsed, uint32_t dt, bool active)
{
    for (unsigned i = 0; i < 2; ++i)
        f->cool_ms[i] = dt >= f->cool_ms[i] ? 0 : (uint16_t)(f->cool_ms[i] - dt);
    if (!active) return FW_NONE;
    fw_event_t event = FW_NONE;
    if (f->gate) {
        if (dt >= f->left_ms) event = fw_close(f);
        else f->left_ms -= (uint16_t)dt;
    }
    if (f->pos >= FW_LASER_FIRST && f->pos <= FW_LASER_LAST) {
        uint32_t step = (elapsed - dt) / FW_LASER_MS;
        while (step < elapsed / FW_LASER_MS) {
            if (f->pos == fw_laser_cell(++step * FW_LASER_MS)) {
                f->pos = f->safe;
                return FW_LASER;
            }
        }
    }
    return event;
}
