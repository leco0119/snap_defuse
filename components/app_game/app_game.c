// SPDX-License-Identifier: Apache-2.0
#include "include/app_game.h"
#include "deal_rng.h"

uint32_t sd_limit_ms(const sd_state_t *s)
{
    if (s->mission==SD_TACTILE) return 135000u;
    if (s->mission==SD_TANDEM) return 150000u;
    return s->mission == SD_FIREWALL ? 150000u : s->mission == SD_RUSH ? 60000u : 120000u;
}
uint8_t sd_max_strikes(const sd_state_t *s) { return s->mission == SD_RUSH ? 2u : 3u; }

bool sd_in_map(const sd_state_t *s)
{
    return s->mission == SD_FIREWALL && s->phase == SD_PLAY && s->focus == 2 && s->note != SD_SOLVED;
}

bool sd_in_sync(const sd_state_t *s)
{
    return s->mission==SD_TANDEM && s->phase==SD_PLAY && s->focus==2 && !(s->solved&2);
}

unsigned sd_rune_slot(unsigned mission)
{
    return mission==SD_TANDEM?1u:mission==SD_RUNES?2u:0u;
}

unsigned sd_wire_panel(const sd_state_t *s, unsigned slot)
{
    if (s->mission==SD_TACTILE || s->mission==SD_TANDEM) return 0;
    if (s->mission==SD_FIREWALL || s->mission==SD_RUNES) return slot==1 ? 2 : 0;
    return slot;
}

sd_vent_t sd_vent_deal(uint32_t seed, unsigned stage)
{
    /* Independent stream ("VENT"). Choose one of six ordered pairs, then
       one of the three pairs where neither player keeps their first core. */
    uint32_t stream = seed ^ 0x56454e54u;
    unsigned field = draw(&stream) % SD_CORES;
    unsigned expert = (field + ((draw(&stream) & 1u) ? 1 : 2)) % SD_CORES;
    unsigned next = draw(&stream) % 3;
    unsigned edges = draw(&stream);
    if (stage) {
        if (next == 2) {
            unsigned tmp = field;
            field = expert;
            expert = tmp;
        } else {
            field = (field + next + 1) % SD_CORES;
            expert = (expert + next + 1) % SD_CORES;
        }
    }
    bool horizontal = ((edges & 1u) != 0) != (stage != 0);
    bool reverse = (edges & (stage ? 4u : 2u)) != 0;
    snap_edge_t edge = horizontal ? (reverse ? SNAP_EDGE_LEFT : SNAP_EDGE_RIGHT)
                                  : (reverse ? SNAP_EDGE_BOTTOM : SNAP_EDGE_TOP);
    return (sd_vent_t){(uint8_t)field, (uint8_t)expert, edge};
}

snap_edge_t sd_vent_edge(sd_vent_t puzzle, bool field, unsigned partner, unsigned strikes)
{
    unsigned mine = field ? puzzle.field : puzzle.expert;
    unsigned theirs = field ? puzzle.expert : puzzle.field;
    if (partner >= SD_CORES || partner == mine) return SNAP_EDGE_NONE;
    /* The expert faces the opposite edge. Either a different row or an
       odd strike count reverses that local answer. */
    bool flip = !field;
    if (partner != theirs) flip = !flip;
    if (strikes & 1u) flip = !flip;
    if (!flip) return puzzle.field_edge;
    switch (puzzle.field_edge) {
    case SNAP_EDGE_TOP: return SNAP_EDGE_BOTTOM;
    case SNAP_EDGE_BOTTOM: return SNAP_EDGE_TOP;
    case SNAP_EDGE_LEFT: return SNAP_EDGE_RIGHT;
    case SNAP_EDGE_RIGHT: return SNAP_EDGE_LEFT;
    default: return SNAP_EDGE_NONE;
    }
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

sd_puzzle_t sd_mission_puzzle(uint32_t seed, unsigned mission)
{
    sd_puzzle_t p=sd_deal(seed);
    if (mission==SD_TACTILE) p.serial[5]=tp_deal(seed).letter;
    return p;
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
    tp_cancel(&s->tp);
    if (sd_in_sync(s)) sl_cancel(&s->sl);
    if (sd_in_map(s)) fw_leave(&s->fw);
    if (result==SD_TIMEOUT) s->rune_wrong=0;
    s->phase = SD_RESULT;
    s->result = result;
    s->can_snap = false;
    note(s, SD_IDLE, result==SD_CLEAR?1100:0);
}

static void strike(sd_state_t *s, uint8_t reason)
{
    bool puzzle=reason==SD_WRONG_WIRE || reason==SD_WRONG_RUNE || reason==SD_TACTILE_MISS || reason==SD_OVERLOAD;
    if (s->mission == SD_FIREWALL) s->fw.last_hit = (uint8_t)reason;
    if (++s->strikes >= sd_max_strikes(s)) {
        finish(s, SD_STRIKES);
        if (puzzle) s->note_ms=SD_FLASH_MS;
    } else note(s, reason, puzzle ? SD_MISTAKE_MS : 1750);
}

static void solve(sd_state_t *s)
{
    if (sd_in_map(s)) fw_leave(&s->fw);
    unsigned idx = s->focus - 1;
    s->split[idx] = s->elapsed - s->split[1-idx];
    s->solved |= 1u << idx;
    if (s->solved != 3) {
        note(s, SD_SOLVED, SD_FLASH_MS);
        return;
    }
    /* Accept a real dock immediately, retaining the solved panel briefly. */
    s->phase = SD_VENT;
    s->can_snap = s->apart_ms >= SD_SEPARATE_MS;
    if (s->remaining < SD_BUFFER_MS) s->remaining = SD_BUFFER_MS;
    note(s, SD_SOLVED, SD_FLASH_MS);
}

static bool press_rune(sd_state_t *s, unsigned key)
{
    if (!s->focus || s->focus!=sd_rune_slot(s->mission) || key>=RUNE_KEYS ||
        s->rune_step>=RUNE_KEYS || s->note==SD_WRONG_RUNE) return false;
    rune_deal_t q=rune_deal(s->seed);
    for (unsigned i=0;i<s->rune_step;i++) if (q.order[i]==key) return false;
    if (q.order[s->rune_step]!=key) {
        s->rune_wrong=(uint8_t)(key+1);
        strike(s,SD_WRONG_RUNE);
    } else {
        if (++s->rune_step==RUNE_KEYS) solve(s);
    }
    return true;
}

static bool sync_input(sd_state_t *s,bool field,uint8_t op,uint8_t value)
{
    if (!sd_in_sync(s) || s->note==SD_OVERLOAD) return false;
    sl_deal_t q=sl_deal(s->seed);
    if (op==SD_AXIS) {
        if (value>SL_MAX) return false;
        if (value==(field?s->sl.y:s->sl.x)) return true;
        if (!sl_move(&s->sl,&q,field,value)) strike(s,SD_OVERLOAD);
        else note(s,SD_IDLE,0);
    } else {
        if (value) return false;
        switch (sl_press(&s->sl,&q,field,s->elapsed)) {
        case SL_WAIT: note(s,SD_IDLE,0); break;
        case SL_LATE: note(s,SD_LATE,2500); break;
        case SL_OUTSIDE: note(s,SD_OUTSIDE,1800); break;
        case SL_MATCH: solve(s); break;
        }
    }
    return true;
}

/* Only the local field unit judges a release. No network timing in this path. */
static bool tactile_input(sd_state_t *s, uint8_t op, uint8_t value)
{
    tp_state_t *t=&s->tp;
    if (!s->focus || s->note==SD_TACTILE_MISS) return false;
    tp_deal_t q=tp_deal(s->seed);
    if (s->focus==1 && op==SD_BUTTON) {
        if (value==TP_DOWN && !t->pressed) {
            t->pressed=true;
            t->hold_ms=0;
            t->pose_locked=false;
            return true;
        }
        if (!t->pressed || (value!=TP_RELEASE && value!=TP_CANCEL)) return false;
        if (value==TP_CANCEL || (t->tilt_unavailable && t->hold_ms>=TP_HOLD_MS)) {
            tp_cancel(t);
            return true;
        }
        t->error=(uint8_t)tp_release(q,t,s->puzzle.batteries,s->remaining);
    } else if (s->focus==2) {
        if (op==SD_LISTEN && !t->play_ms) {
            ++t->playback;
            t->play_ms=TP_PLAY_MS; /* Uniform UI envelope, independent of the code. */
            return true;
        }
        if (op==SD_TUNE && value && value<=TP_BANDS) { t->band=value; return true; }
        if (op!=SD_LOCK || !t->band || t->play_ms) return false;
        t->error=t->band==tp_band(q.pattern,&s->puzzle)?TP_OK:TP_BAND;
    } else return false;
    tp_cancel(t);
    if (t->error) strike(s,SD_TACTILE_MISS);
    else solve(s);
    return true;
}

static void discharge(sd_state_t *s, const sd_pose_t *pose)
{
    sd_vent_t puzzle = sd_vent_deal(s->seed, s->vents);
    snap_edge_t field = sd_vent_edge(puzzle, true, puzzle.expert, s->strikes);
    snap_edge_t expert = sd_vent_edge(puzzle, false, puzzle.field, s->strikes);
    /* Consume the contact even on a miss. Only a verified release can rearm. */
    s->can_snap = false;
    s->focus = 0;
    s->retry_dock = pose->rotation != 0 || pose->edge[s->agent] != field ||
                    pose->edge[s->agent ^ 1] != expert;
    if (s->retry_dock) strike(s, SD_WRONG_EDGE);
    else if (++s->vents == SD_VENTS) finish(s, SD_CLEAR);
    else note(s, SD_IDLE, 0);
}

static void map_feedback(sd_state_t *s, fw_event_t event)
{
    switch (event) {
    case FW_WALL: strike(s, SD_HIT_WALL); break;
    case FW_LASER: strike(s, SD_HIT_LASER); break;
    case FW_LOCKED_A: note(s, SD_NEED_A, SD_MISTAKE_MS); break;
    case FW_LOCKED_B: note(s, SD_NEED_B, SD_MISTAKE_MS); break;
    case FW_BOUNCE: note(s, SD_PUSHED, SD_MISTAKE_MS); break;
    case FW_GOAL: solve(s); break;
    case FW_MOVED: note(s, SD_IDLE, 0); break;
    default: break;
    }
}

/* A held button repeats one sequence number. Only a new press can start
   a 3 s window. Repeats refresh the short link lease, never that window. */
static bool hold(sd_game_t *game, uint8_t gate, bool repeat)
{
    sd_state_t *s = &game->state;
    fw_state_t *f = &s->fw;
    if (!sd_in_map(s) || game->link_lost || gate > FW_B) return false;
    if (repeat && (!gate || gate != f->gate)) return false;
    if (f->gate != gate) {
        map_feedback(s, fw_close(f));
        if (gate) {
            if (f->cool_ms[gate-1]) return false;
            f->gate = gate;
            f->left_ms = FW_OPEN_MS;
            if ((gate == FW_A && s->note == SD_NEED_A) || (gate == FW_B && s->note == SD_NEED_B))
                note(s, SD_IDLE, 0);
        }
    }
    game->lease_ms = gate ? FW_LEASE_MS : 0;
    return true;
}

bool sd_apply(sd_game_t *game, sd_input_t input)
{
    sd_state_t *s = &game->state;
    if (input.source > 1 || input.round != s->round || !input.sequence || input.sequence < game->seen[input.source])
        return false;
    bool repeat = input.sequence == game->seen[input.source];
    bool agent = input.source == s->agent;
    game->seen[input.source] = input.sequence;
    if (!agent && input.op == SD_GATE) return hold(game, input.value, repeat);
    if (repeat) return false;
    if (s->phase == SD_RESULT && (input.op == SD_HOME || input.op == SD_RETRY)) {
        const bool stay = s->docked;
        const uint32_t seed = sd_next_seed(s->seed);
        *s = (sd_state_t){.agent = s->agent, .round = s->round + 1,
            .mission = s->mission, .seed = seed, .puzzle = sd_mission_puzzle(seed,s->mission),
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
            else {
                unsigned count=game->tactile_enabled?SD_MISSIONS:SD_RUNES+1;
                s->mission=(uint8_t)((s->mission+(input.value?count-1:1))%count);
                s->puzzle=sd_mission_puzzle(s->seed,s->mission);
            }
            s->ready = 0;
        } else return false;
        s->phase = s->ready == 3 ? SD_ARMED : SD_LOBBY;
        return true;
    }
    if (s->phase != SD_PLAY || s->note == SD_SOLVED || game->link_lost) return false;
    if (input.op==SD_AXIS || input.op==SD_TRIGGER) return sync_input(s,agent,input.op,input.value);
    if (!agent) return false;
    unsigned panel = sd_wire_panel(s, s->focus);
    if (input.op == SD_BACK && s->focus) {
        if (sd_in_sync(s)) {
            sl_cancel(&s->sl);
            note(s,SD_IDLE,0);
        }
        if (sd_in_map(s)) {
            fw_leave(&s->fw);
            note(s, SD_IDLE, 0);
        }
        tp_cancel(&s->tp);
        s->focus = 0;
        if (s->note==SD_WRONG_WIRE || s->note==SD_WRONG_RUNE || s->note==SD_TACTILE_MISS) note(s,SD_IDLE,0);
        s->rune_wrong=0;
    } else if (input.op == SD_OPEN && !s->focus && input.value >= 1 && input.value <= 2 &&
               !(s->solved & (1u << (input.value - 1)))) {
        s->focus = input.value;
        if (sd_in_map(s)) ++s->fw.epoch;
        if (sd_in_sync(s)) sl_cancel(&s->sl);
        s->last_wire = 0;
        note(s, SD_IDLE, 0);
    } else if (s->mission==SD_TACTILE) {
        return tactile_input(s,input.op,input.value);
    } else if (input.op == SD_RUNE) {
        return press_rune(s,input.value);
    } else if (input.op == SD_MOVE && sd_in_map(s) && input.value <= FW_LEFT) {
        map_feedback(s, fw_move(&s->fw, input.value, s->elapsed));
    } else if (input.op == SD_SWIPE && panel && input.value && input.value <= panel + 2) {
        uint8_t bit=(uint8_t)(1u<<(input.value-1));
        if (s->cut[s->focus-1]&bit) return false;
        s->cut[s->focus-1]|=bit;
        s->last_wire = input.value;
        if (input.value == sd_choice(&s->puzzle, panel).number) solve(s);
        else strike(s, SD_WRONG_WIRE);
    } else return false;
    return true;
}

void sd_step(sd_game_t *game, sd_pose_t p, uint32_t dt)
{
    sd_state_t *s = &game->state;
    bool live = p.online && p.confirmed && p.session != 0;
    bool fresh = live && p.session != game->last_session;
    if (!p.online && !game->link_lost && sd_in_map(s)) {
        fw_leave(&s->fw);
        game->lease_ms = 0;
    }
    if (!p.online && !game->link_lost && sd_in_sync(s)) sl_cancel(&s->sl);
    if (!p.online) tp_cancel(&s->tp);
    game->link_lost = !p.online;
    if (live) game->last_session = p.session;
    s->docked = live;
    if (s->note_ms <= dt) {
        if (s->note == SD_SOLVED) s->focus = 0;
        if (s->note == SD_WRONG_RUNE) s->rune_wrong=0;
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
        if (s->mission == SD_FIREWALL) s->fw = fw_deal(s->seed);
        if (s->mission == SD_TANDEM) {
            sl_deal_t q=sl_deal(s->seed);
            s->sl=(sl_state_t){.x=q.start_x,.y=q.start_y};
        }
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
            if (s->mission==SD_TACTILE) {
                tp_tick(&s->tp,dt);
                if (s->tp.pressed) tp_update_lock(&s->tp,tp_deal(s->seed).strip);
            }
            if (s->mission == SD_FIREWALL) {
                bool active = p.online && sd_in_map(s);
                map_feedback(s, fw_tick(&s->fw, s->elapsed, dt, active));
                if (s->fw.gate) {
                    if (game->lease_ms <= dt) map_feedback(s, fw_close(&s->fw));
                    else game->lease_ms -= (uint16_t)dt;
                }
            }
            if (fresh && s->note == SD_IDLE) note(s, SD_EARLY, 1500);
        } else if (clear) {
            s->can_snap = true;
            if (s->note==SD_WRONG_EDGE || s->note==SD_PULL_FIRST) note(s,SD_IDLE,0);
        } else if (fresh && s->can_snap) {
            discharge(s, &p);
        }
    }
}
