// SPDX-License-Identifier: Apache-2.0
#include "include/app_game.h"

uint32_t sd_limit_ms(const sd_state_t *s) { return s->mission ? 60000u : 120000u; }
uint8_t sd_max_strikes(const sd_state_t *s) { return s->mission ? 2u : 3u; }

/* Horizontal simulator table, indexed by the agent's edge. Both boards read this table. */
snap_edge_t sd_target(uint8_t color, uint8_t strikes)
{
    bool left = (color != 1) != (strikes != 0);
    return left ? SNAP_EDGE_LEFT : SNAP_EDGE_RIGHT;
}

void sd_init(sd_game_t *game)
{
    sd_init_seeded(game, SD_EXAMPLE_SEED);
}

uint8_t sd_answer(uint8_t module)
{
    const sd_puzzle_t example = sd_deal(SD_EXAMPLE_SEED);
    return sd_choice(&example, module).number;
}

void sd_init_seeded(sd_game_t *game, uint32_t seed)
{
    *game = (sd_game_t){.state = {.round = 1, .phase = SD_PAIR, .seed = seed,
                                 .puzzle = sd_deal(seed)}};
}

static void note(sd_state_t *s, uint8_t kind, uint32_t duration)
{
    s->note = kind;
    s->note_ms = duration;
}

static void finish(sd_state_t *s, uint8_t result)
{
    s->phase = SD_RESULT;
    s->result = result;
    s->can_snap = false;
    note(s, SD_IDLE, result==SD_CLEAR?1100:0);
}

static void strike(sd_state_t *s, uint8_t reason)
{
    if (++s->strikes >= sd_max_strikes(s)) {
        finish(s, SD_STRIKES);
        if (reason==SD_WRONG_WIRE) s->note_ms=SD_FLASH_MS;
    } else note(s, reason, reason==SD_WRONG_WIRE ? SD_MISTAKE_MS : 1750);
}

static void solve(sd_state_t *s)
{
    unsigned idx = s->focus - 1;
    s->split[idx] = s->elapsed - s->split[1-idx];
    s->solved |= 1u << idx;
    if (s->solved != 3) {
        note(s, SD_SOLVED, SD_FLASH_MS);
        return;
    }
    /* Accept a real dock immediately, retaining the panel for the cut animation. */
    s->phase = SD_VENT;
    s->can_snap = s->apart_ms >= SD_SEPARATE_MS;
    if (s->remaining < SD_BUFFER_MS) s->remaining = SD_BUFFER_MS;
    note(s, SD_SOLVED, SD_FLASH_MS);
}

bool sd_apply(sd_game_t *game, sd_input_t input)
{
    sd_state_t *s = &game->state;
    if (input.source > 1 || input.round != s->round || input.sequence <= game->seen[input.source])
        return false;
    game->seen[input.source] = input.sequence;
    bool agent = input.source == s->agent;
    if (s->phase == SD_RESULT && (input.op == SD_HOME || input.op == SD_RETRY)) {
        const bool stay = s->docked;
        const uint32_t seed = sd_next_seed(s->seed);
        *s = (sd_state_t){.agent = s->agent, .round = s->round + 1,
            .mission = s->mission, .seed = seed, .puzzle = sd_deal(seed),
            .phase = stay ? SD_LOBBY : SD_PAIR, .docked = stay};
        game->seen[0] = game->seen[1] = 0;
        if (stay && input.op == SD_RETRY) {
            s->phase = SD_ARMED;
            s->ready = 3;
        }
        return true;
    }
    if (s->phase == SD_LOBBY || s->phase == SD_ARMED) {
        if (!s->docked) return false;
        if (input.op == SD_READY) {
            if (input.value) s->ready |= 1u << input.source;
            else s->ready &= ~(1u << input.source);
        } else if (input.op == SD_SWAP || (agent && input.op == SD_MISSION)) {
            if (input.op == SD_SWAP) s->agent ^= 1;
            else s->mission ^= 1;
            s->ready = 0;
        } else return false;
        s->phase = s->ready == 3 ? SD_ARMED : SD_LOBBY;
        return true;
    }
    if (s->phase != SD_PLAY || !agent || s->note == SD_SOLVED) return false;
    if (input.op == SD_BACK && s->focus) {
        s->focus = 0;
        if (s->note==SD_WRONG_WIRE) note(s,SD_IDLE,0);
    } else if (input.op == SD_OPEN && !s->focus && input.value >= 1 && input.value <= 2 &&
               !(s->solved & (1u << (input.value - 1)))) {
        s->focus = input.value;
        s->last_wire = 0;
        note(s, SD_IDLE, 0);
    } else if (input.op == SD_SWIPE && s->focus && input.value &&
               input.value <= s->focus + 2) {
        uint8_t bit=(uint8_t)(1u<<(input.value-1));
        if (s->cut[s->focus-1]&bit) return false;
        s->cut[s->focus-1]|=bit;
        s->last_wire = input.value;
        if (input.value == sd_choice(&s->puzzle, s->focus).number) solve(s);
        else strike(s, SD_WRONG_WIRE);
    } else return false;
    return true;
}

void sd_step(sd_game_t *game, sd_pose_t p, uint32_t dt)
{
    sd_state_t *s = &game->state;
    bool live = p.online && p.confirmed && p.session != 0;
    bool fresh = live && p.session != game->last_session;
    if (live) game->last_session = p.session;
    s->docked = live;
    if (s->note_ms <= dt) {
        if (s->note == SD_SOLVED) s->focus = 0;
        note(s, SD_IDLE, 0);
    } else s->note_ms -= dt;

    if (p.online && p.apart && !live) {
        if (s->apart_ms < SD_SEPARATE_MS) s->apart_ms += dt;
    } else s->apart_ms = 0;
    bool clear = s->apart_ms >= SD_SEPARATE_MS;

    if (s->phase == SD_PAIR && live) {
        if (s->round == 1) s->agent = p.edge[0] == SNAP_EDGE_LEFT ? 1 : 0;
        s->phase = SD_LOBBY;
        s->ready = 0;
    } else if (s->phase == SD_LOBBY && clear) {
        s->phase = SD_PAIR;
        s->ready = 0;
    } else if (s->phase == SD_ARMED && clear) {
        s->phase = SD_PLAY;
        s->remaining = sd_limit_ms(s);
        s->color = (uint8_t)((s->seed >> 8) % 3);
    } else if (s->phase == SD_PLAY || s->phase == SD_VENT) {
        if (dt >= s->remaining) {
            s->elapsed += s->remaining;
            s->remaining = 0;
            finish(s, SD_TIMEOUT);
            return;
        }
        s->elapsed += dt;
        s->remaining -= dt;
        if (s->phase == SD_PLAY) {
            if (fresh && s->note == SD_IDLE) note(s, SD_EARLY, 1500);
        } else if (clear) {
            s->can_snap = true;
            if (s->note==SD_WRONG_EDGE || s->note==SD_PULL_FIRST) note(s,SD_IDLE,0);
        } else if (fresh && s->can_snap) {
            s->focus = 0;
            const snap_edge_t target = sd_target(s->color, s->strikes);
            const snap_edge_t other = target == SNAP_EDGE_LEFT ? SNAP_EDGE_RIGHT : SNAP_EDGE_LEFT;
            s->can_snap = false;
            if (p.rotation == 0 && p.edge[s->agent] == target && p.edge[s->agent ^ 1] == other)
                finish(s, SD_CLEAR);
            else {
                s->retry_dock=true;
                strike(s, SD_WRONG_EDGE);
            }
        }
    }
}
