// SPDX-License-Identifier: Apache-2.0
#include "include/app_game.h"
#include "deal_rng.h"

static const struct {
    uint8_t seconds;
    sd_module_t slot[SD_MAX_SLOTS];
} missions[SD_MISSIONS] = {
    [SD_TRAINING] = {120, {MOD_THREE, MOD_FOUR}},
    [SD_RUSH]     = { 60, {MOD_THREE, MOD_FOUR}},
    [SD_FIREWALL] = {150, {MOD_FOUR, MOD_FIREWALL}},
    [SD_RUNES]    = {120, {MOD_FOUR, MOD_RUNES}},
    [SD_TACTILE]  = {135, {MOD_GRAVITY, MOD_PULSE}},
    [SD_TANDEM]   = {150, {MOD_RUNES, MOD_SYNC}},
    [SD_HYBRID]   = {.seconds=165},
    [SD_RELAY]    = {.seconds=165},
    [SD_CRISIS]   = {.seconds=180},
    [SD_CRITICAL] = {.seconds=165},
    [SD_FINAL]    = {.seconds=150},
};

static const uint8_t carousel[]={
    SD_TRAINING,SD_RUNES,SD_TACTILE,SD_FIREWALL,SD_TANDEM,
    SD_HYBRID,SD_RELAY,SD_CRISIS,SD_CRITICAL,SD_FINAL,
    SD_RUSH,SD_MISSIONS /* bonus, then maze practice */
};

unsigned sd_level(unsigned mission)
{
    for (unsigned i=0;i<SD_LEVELS;i++) if (carousel[i]==mission) return i+1;
    return 0;
}

unsigned sd_next_mission(const sd_state_t *s)
{
    unsigned level=sd_level(s->mission);
    if (s->phase==SD_RESULT && s->result==SD_CLEAR && !s->maze.practice && level && level<SD_LEVELS)
        return carousel[level];
    return SD_MISSIONS;
}

static void select_mission(sd_game_t *game,bool back)
{
    sd_state_t *s=&game->state;
    const unsigned count=sizeof carousel/sizeof carousel[0];
    unsigned i=0;
    if (s->mission==SD_FREE) {
        s->seed=sd_next_seed(s->seed);
        i=back?0:count-1;
    } else {
        unsigned current=s->maze.practice?SD_MISSIONS:s->mission;
        while (i+1<count && carousel[i]!=current) ++i;
    }
    do {
        i=(i+(back?count-1:1))%count;
    } while ((!game->tactile_enabled && carousel[i]>SD_RUNES) ||
             (!game->maze_enabled && carousel[i]>=SD_CRISIS));
    s->maze=(mz_state_t){.practice=carousel[i]==SD_MISSIONS};
    s->mission=s->maze.practice?SD_FINAL:carousel[i];
    s->puzzle=sd_random_mission(s->mission)?(sd_puzzle_t){0}:sd_mission_puzzle(s->seed,s->mission);
}

unsigned sd_maze_map(unsigned mission,uint32_t seed)
{
    /* Keep the module draw and other puzzles independent of this draw.
       Custom challenges can reproduce the same course from their code. */
    uint32_t stream=seed^0x4245414du; /* BEAM */
    unsigned count=mission==SD_CRISIS?3:mission==SD_CRITICAL?5:MZ_MAPS;
    return draw(&stream)%count;
}

sd_module_t sd_module(unsigned deck, unsigned slot)
{
    if (!slot || slot>SD_MAX_SLOTS) return MOD_NONE;
    if (deck&SD_POOL) return (sd_module_t)((deck>>(4*(slot-1)))&15u);
    if (deck>=SD_MISSIONS) return MOD_NONE;
    return missions[deck].slot[slot-1];
}

unsigned sd_slots(unsigned deck)
{
    if(sd_random_mission(deck)) return deck>=SD_CRISIS?4:3;
    for (unsigned i=SD_MAX_SLOTS;i>2;--i) if (sd_module(deck,i)) return i;
    return 2;
}

unsigned sd_slot(unsigned deck, sd_module_t module)
{
    if (module) for (unsigned i=1; i<=SD_MAX_SLOTS; ++i)
        if (sd_module(deck,i)==module) return i;
    return 0;
}

unsigned sd_full_mask(unsigned deck) { return (1u << sd_slots(deck)) - 1; }
bool sd_complete(const sd_state_t *s) { return s->solved == sd_full_mask(sd_deck(s)); }

bool sd_done(const sd_state_t *s, sd_module_t module)
{
    unsigned slot=sd_slot(sd_deck(s),module);
    return slot && (s->solved & (1u << (slot-1)));
}

uint32_t sd_limit_ms(const sd_state_t *s)
{
    return (s->mission==SD_FREE?sd_duration(s->seed):missions[s->mission].seconds)*1000u;
}
uint8_t sd_max_strikes(const sd_state_t *s)
{
    if (s->mission==SD_FREE) return (uint8_t)sd_faults(s->seed);
    if (s->mission==SD_FINAL) return 1;
    return s->mission==SD_RUSH || s->mission>=SD_CRISIS ? 2u : 3u;
}

bool sd_reverse(const sd_state_t *s)
{
    return sd_advanced(s) && (s->puzzle.batteries & 1u);
}

bool sd_in_map(const sd_state_t *s)
{
    return s->phase==SD_PLAY && sd_module(sd_deck(s),s->focus)==MOD_FIREWALL && !sd_done(s,MOD_FIREWALL);
}

bool sd_in_sync(const sd_state_t *s)
{
    return s->phase==SD_PLAY && sd_module(sd_deck(s),s->focus)==MOD_SYNC && !sd_done(s,MOD_SYNC);
}

unsigned sd_rune_slot(unsigned deck) { return sd_slot(deck,MOD_RUNES); }

unsigned sd_wire_panel(const sd_state_t *s, unsigned slot)
{
    sd_module_t kind=sd_module(sd_deck(s),slot);
    return kind>=MOD_THREE && kind<=MOD_FIVE ? (unsigned)kind : 0;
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
    return sd_contact_edge(puzzle,field,partner,strikes,false);
}

snap_edge_t sd_contact_edge(sd_vent_t puzzle, bool field, unsigned partner, unsigned strikes, bool reverse)
{
    unsigned mine = field ? puzzle.field : puzzle.expert;
    unsigned theirs = field ? puzzle.expert : puzzle.field;
    if (partner >= SD_CORES || partner == mine) return SNAP_EDGE_NONE;
    /* The expert faces the opposite edge. Either a different row or an
       odd strike count reverses that local answer. */
    bool flip = !field && !reverse;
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
    unsigned deck=sd_layout(mission,seed);
    if (sd_slot(deck,MOD_GRAVITY) || sd_slot(deck,MOD_PULSE)) p.serial[5]=tp_deal(seed).letter;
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
    if (sd_in_sync(s) || sd_in_maze(s)) sl_cancel(&s->sl);
    if (sd_in_map(s)) fw_leave(&s->fw);
    if (result==SD_TIMEOUT) s->rune_wrong=0;
    s->phase = SD_RESULT;
    s->result = result;
    s->can_snap = false;
    s->latch=0;
    if(s->manual) s->docked=true;
    note(s, SD_IDLE, result==SD_CLEAR?1100:0);
}

static void strike(sd_state_t *s, uint8_t reason)
{
    bool puzzle=reason==SD_WRONG_WIRE || reason==SD_WRONG_RUNE || reason==SD_TACTILE_MISS || reason==SD_OVERLOAD;
    if (sd_in_map(s)) s->fw.last_hit = (uint8_t)reason;
    if (++s->strikes >= sd_max_strikes(s)) {
        finish(s, SD_STRIKES);
        if (puzzle) s->note_ms=SD_FLASH_MS;
    } else note(s, reason, puzzle ? SD_MISTAKE_MS : 1750);
}

static void solve(sd_state_t *s)
{
    if (sd_in_map(s)) fw_leave(&s->fw);
    unsigned idx = s->focus - 1;
    s->solved |= 1u << idx;
    if (!sd_complete(s)) {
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
    if (!s->focus || s->focus!=sd_rune_slot(sd_deck(s)) || key>=RUNE_KEYS ||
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

bool sd_in_maze(const sd_state_t *s)
{
    return s->phase==SD_PLAY && sd_module(sd_deck(s),s->focus)==MOD_MAZE && !sd_done(s,MOD_MAZE);
}

static void pause_maze(sd_game_t *game)
{
    game->tilt_lease[0]=game->tilt_lease[1]=0;
    mz_recenter(&game->state.maze);
    sl_cancel(&game->state.sl);
}

static bool maze_input(sd_game_t *game,bool field,uint8_t op,uint8_t value)
{
    sd_state_t *s=&game->state;
    mz_state_t *m=&s->maze;
    if (op==SD_AXIS) {
        if (value>2*MZ_LIMIT || m->phase>=MZ_DOCKED) return false;
        int8_t angle=(int8_t)(value-MZ_LIMIT);
        if (field) m->vertical=angle;
        else m->horizontal=angle;
        game->tilt_lease[field?0:1]=MZ_LEASE;
        return true;
    }
    if (op!=SD_TRIGGER || value || m->phase!=MZ_DOCKED) return false;
    sl_result_t result=sl_pair(&s->sl,field,s->elapsed);
    if (result==SL_LATE) note(s,SD_LATE,1800);
    else {
        note(s,SD_IDLE,0);
        if (result==SL_MATCH) {
            m->phase=MZ_DONE;
            if (!m->practice) solve(s);
        }
    }
    return true;
}

static void maze_step(sd_game_t *game,uint32_t dt)
{
    sd_state_t *s=&game->state;
    mz_state_t *m=&s->maze;
    if (game->link_lost || m->phase>=MZ_DOCKED || !dt) return;
    unsigned live=game->tilt_lease[0]<game->tilt_lease[1]?game->tilt_lease[0]:game->tilt_lease[1];
    unsigned active=live<dt?live:dt;
    /* Each sensor expires on wall time, including time spent waiting for
       the other one. An old level reading cannot release the next start. */
    for (unsigned i=0;i<2;i++) {
        unsigned left=game->tilt_lease[i];
        game->tilt_lease[i]=(uint16_t)(left>dt?left-dt:0);
    }
    /* Practice and rounds with strikes left resume at a checkpoint. */
    if (mz_tick(m,active)) {
        sl_cancel(&s->sl);
        if (!m->practice) {
            strike(s,SD_OVERLOAD);
            s->note_ms=1100;
        }
    } else if (active<dt && m->phase==MZ_MOVING) pause_maze(game);
    else if (active<dt && m->phase==MZ_CENTER) m->hold=0;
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
    sd_module_t kind=sd_module(sd_deck(s),s->focus);
    if (kind==MOD_GRAVITY && op==SD_BUTTON) {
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
    } else if (kind==MOD_PULSE) {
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
    bool reverse=sd_reverse(s);
    snap_edge_t expert = sd_contact_edge(puzzle, false, puzzle.field, s->strikes, reverse);
    /* Consume the contact even on a miss. Only a verified release can rearm. */
    s->can_snap = false;
    s->focus = 0;
    s->retry_dock = pose->rotation != (reverse?180:0) || pose->edge[s->agent] != field ||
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
    if (!sd_in_map(s) || game->link_lost || !fw_matched(f) || gate > FW_B) return false;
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

static bool swipe_latch(sd_state_t *s,sd_input_t input)
{
    if (!s->manual || s->phase!=SD_VENT || !s->can_snap || s->note==SD_SOLVED) return false;
    unsigned offset=(s->vents*3u+s->strikes)*4;
    if (input.value<=offset || input.value>offset+4) return false;
    unsigned edge=input.value-offset;
    if (!s->latch) {
        s->latch=(uint8_t)(input.source*4+edge);
        note(s,SD_IDLE,SD_SWIPE_WINDOW);
        return true;
    }
    if ((s->latch-1)/4==input.source) return false;
    sd_pose_t pose={.rotation=sd_reverse(s)?180:0};
    pose.edge[input.source]=(snap_edge_t)edge;
    pose.edge[1-input.source]=(snap_edge_t)(1+(s->latch-1)%4);
    s->latch=0;
    s->apart_ms=0;
    discharge(s,&pose);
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
    if (input.op==SD_LATCH) return !game->link_lost && swipe_latch(s,input);
    if (input.op==SD_EXIT_DRILL && s->manual && s->maze.practice && sd_in_maze(s)) {
        *s=(sd_state_t){.round=s->round+1,.seed=s->seed,.puzzle=s->puzzle,
            .mission=SD_FINAL,.agent=s->agent,.phase=SD_LOBBY,.docked=true,
            .manual=true,.options=s->options,.unlocked=s->unlocked,.maze={.practice=true,.map=s->maze.map}};
        return true;
    }
    if (s->phase == SD_RESULT && (input.op==SD_HOME || input.op==SD_RETRY || input.op==SD_NEXT)) {
        const bool stay = s->docked;
        unsigned mission=input.op==SD_NEXT?sd_next_mission(s):s->mission;
        if (input.op==SD_NEXT && (!stay || s->note_ms || input.value || mission>=SD_MISSIONS ||
            (!game->tactile_enabled && mission>SD_RUNES) || (!game->maze_enabled && mission>=SD_CRISIS)))
            return false;
        bool pending=sd_random_mission(mission);
        const uint32_t seed=mission==SD_FREE || (pending && input.op!=SD_NEXT)?s->seed:sd_next_seed(s->seed);
        *s = (sd_state_t){.agent = s->agent, .round = s->round + 1,
            .mission = (uint8_t)mission, .seed = seed,
            .phase = stay ? SD_LOBBY : SD_PAIR, .docked = stay,
            .options=s->options,.manual=s->manual,.unlocked=s->unlocked};
        if (!pending) s->puzzle=sd_mission_puzzle(seed,mission);
        game->seen[0] = game->seen[1] = 0;
        if (stay && input.op != SD_HOME) {
            s->phase = SD_ARMED;
            s->ready = 3;
        }
        return true;
    }
    if (s->phase == SD_LOBBY || s->phase == SD_ARMED) {
        if (!s->docked) return false;
        if (s->menu || input.op==SD_MENU)
            return sd_menu_input(s,agent,input.op,input.value);
        if (input.op == SD_READY) {
            if (input.value) s->ready |= 1u << input.source;
            else s->ready &= ~(1u << input.source);
        } else if (input.op==SD_DRILL_MAP && agent && s->maze.practice && s->phase==SD_LOBBY &&
                   input.value<MZ_MAPS && input.value!=s->maze.map) {
            s->maze.map=input.value;
            s->ready=0;
        } else if (input.op == SD_SWAP || (agent && input.op == SD_MISSION)) {
            if (input.op == SD_SWAP) s->agent ^= 1;
            else {
                select_mission(game,input.value!=0);
            }
            s->ready = 0;
        } else return false;
        s->phase = s->ready == 3 ? SD_ARMED : SD_LOBBY;
        return true;
    }
    if (s->phase != SD_PLAY || s->note == SD_SOLVED || game->link_lost) return false;
    if (sd_in_maze(s)) return maze_input(game,agent,input.op,input.value);
    if (input.op==SD_AXIS || input.op==SD_TRIGGER) return sync_input(s,agent,input.op,input.value);
    if (!agent && input.op==SD_CHART) {
        if (!sd_in_map(s) || fw_matched(&s->fw) || !input.value ||
            input.value>FW_MAPS || s->note==SD_BAD_MAP) return false;
        s->fw.chart=input.value;
        if (!fw_matched(&s->fw)) note(s,SD_BAD_MAP,FW_MISMATCH_MS);
        else note(s,SD_IDLE,0);
        return true;
    }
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
    } else if (input.op == SD_OPEN && !s->focus && input.value >= 1 && input.value <= sd_slots(sd_deck(s)) &&
               !(s->solved & (1u << (input.value - 1)))) {
        if (sd_module(sd_deck(s),input.value)==MOD_MAZE && (!game->maze_enabled || s->solved!=(1u<<(input.value-1))-1)) return false;
        /* Book deck/transition time to the next card opened. An unfinished
           card keeps its own elapsed time, regardless of completion order. */
        uint32_t unassigned=s->elapsed;
        for (unsigned i=0;i<sd_slots(sd_deck(s));++i) unassigned-=s->split[i];
        s->split[input.value-1]+=unassigned;
        s->focus = input.value;
        if (sd_in_maze(s)) {
            /* A solved lock no longer owns the axes in the maze snapshot. */
            s->sl.x=s->sl.y=0;
            mz_start(&s->maze,s->seed,false,sd_maze_map(s->mission,s->seed));
            pause_maze(game);
        }
        if (sd_in_map(s)) ++s->fw.epoch;
        if (sd_in_sync(s)) sl_cancel(&s->sl);
        s->last_wire = 0;
        note(s, SD_IDLE, 0);
    } else if (sd_module(sd_deck(s),s->focus)==MOD_GRAVITY || sd_module(sd_deck(s),s->focus)==MOD_PULSE) {
        return tactile_input(s,input.op,input.value);
    } else if (input.op == SD_RUNE) {
        return press_rune(s,input.value);
    } else if (input.op == SD_MOVE && sd_in_map(s) && fw_matched(&s->fw) && input.value <= FW_LEFT) {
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
    if (s->phase==SD_PAIR && p.online && p.manual) s->manual=true;
    if (s->manual) {
        p.online=p.online && p.manual;
        p.confirmed=p.online && (s->phase==SD_PAIR || s->phase==SD_LOBBY || s->phase==SD_RESULT);
        p.apart=p.online && !p.confirmed;
        if (!p.online || s->note_ms<=dt) s->latch=0;
    }
    bool live = p.online && p.confirmed && p.session != 0;
    bool fresh = live && p.session != game->last_session;
    if (!p.online && !game->link_lost && sd_in_map(s)) {
        fw_leave(&s->fw);
        game->lease_ms = 0;
    }
    if (!p.online && !game->link_lost && sd_in_sync(s)) sl_cancel(&s->sl);
    if (!p.online && !game->link_lost && sd_in_maze(s)) pause_maze(game);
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
        if (s->apart_ms < SD_SEPARATE_MS)
            s->apart_ms += dt < SD_SEPARATE_MS-s->apart_ms ? dt : SD_SEPARATE_MS-s->apart_ms;
    } else s->apart_ms = 0;
    bool clear = s->apart_ms >= SD_SEPARATE_MS;

    if (s->phase == SD_PAIR && live) {
        if (s->round == 1) s->agent = p.edge[0] == SNAP_EDGE_LEFT ? 1 : 0;
        s->phase = SD_LOBBY;
        s->ready = 0;
    } else if (s->phase == SD_LOBBY && clear) {
        s->phase = SD_PAIR;
        s->menu=SD_MAIN;
        s->letters=0;
        s->draft=0;
        s->ready = 0;
    } else if (s->phase == SD_ARMED && clear) {
        /* The authority commits the deal only on the confirmed start edge.
           Until then the state contains the previous seed and no cards. */
        if (!s->maze.practice && sd_random_mission(s->mission)) {
            if (game->draw_sample || s->round>1) {
                uint32_t nonce=game->draw_sample?game->draw_sample(game->draw_context):s->round;
                s->seed=sd_redeal_seed(s->mission,s->seed,nonce);
            }
            s->puzzle=sd_mission_puzzle(s->seed,s->mission);
        }
        s->phase = SD_PLAY;
        if (s->maze.practice) {
            s->focus=(uint8_t)sd_slot(sd_deck(s),MOD_MAZE);
            mz_start(&s->maze,s->seed,true,s->maze.map);
            pause_maze(game);
            return;
        }
        s->remaining = sd_limit_ms(s);
        if (sd_slot(sd_deck(s),MOD_FIREWALL)) s->fw = fw_deal(s->seed);
        if (sd_slot(sd_deck(s),MOD_SYNC)) {
            sl_deal_t q=sl_deal(s->seed);
            s->sl=(sl_state_t){.x=q.start_x,.y=q.start_y};
        }
    } else if (s->phase == SD_PLAY || s->phase == SD_VENT) {
        if (s->maze.practice) {
            if (fresh) {
                /* Docking ends only the drill. Returning to the lobby also
                   fences off delayed tilt and trigger packets. */
                *s=(sd_state_t){.round=s->round+1,.seed=s->seed,.puzzle=s->puzzle,
                    .mission=SD_FINAL,.agent=s->agent,.phase=SD_LOBBY,
                    .docked=true,.options=s->options,.unlocked=s->unlocked,.maze={.practice=true,.map=s->maze.map}};
                game->tilt_lease[0]=game->tilt_lease[1]=0;
                game->seen[0]=game->seen[1]=0;
            } else if (s->maze.phase!=MZ_DONE) {
                s->elapsed+=dt;
                maze_step(game,dt);
            }
            return;
        }
        if (s->phase==SD_PLAY && s->focus && s->note!=SD_SOLVED)
            s->split[s->focus-1] += dt < s->remaining ? dt : s->remaining;
        if (dt >= s->remaining) {
            s->elapsed += s->remaining;
            s->remaining = 0;
            finish(s, SD_TIMEOUT);
            return;
        }
        s->elapsed += dt;
        s->remaining -= dt;
        if (sd_in_maze(s)) {
            maze_step(game,dt);
            return;
        }
        if (s->phase == SD_PLAY) {
            if (sd_slot(sd_deck(s),MOD_GRAVITY) || sd_slot(sd_deck(s),MOD_PULSE)) {
                tp_tick(&s->tp,dt);
                if (s->tp.pressed) tp_update_lock(&s->tp,tp_deal(s->seed).strip);
            }
            if (sd_slot(sd_deck(s),MOD_FIREWALL)) {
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
            if (s->manual) s->retry_dock=false;
            if (s->note==SD_WRONG_EDGE || s->note==SD_PULL_FIRST) note(s,SD_IDLE,0);
        } else if (fresh && s->can_snap) {
            discharge(s, &p);
        }
    }
}
