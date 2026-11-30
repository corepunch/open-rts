/* The cut starts with the cast in place. Every later arrival follows a
 * gameplay move and all casualties are resolved by native weapons. */
enum { REVISED_SECONDS = 145, REVISED_LINES = 10 };
static const struct { int role, type; ivec2_t cell; } revised_taar[] = {
    {SCOUT, MT_GREY, {38,14}}, {FLANK, MT_GREY, {43,18}},
    {EAST_A, MT_GREY, {32,22}}, {EAST_B, MT_GREY, {30,10}},
    {EAST_C, MT_REAPER, {34,22}}, {EAST_D, MT_GREY, {35,21}},
    {WEST_A, MT_GREY, {13,14}}, {WEST_B, MT_REAPER, {14,17}},
    {WEST_C, MT_GREY, {14,11}}, {WEST_D, MT_REAPER, {32,19}},
};

static const struct { int time, role; ivec2_t cell; } revised_orders[] = {
    {2, ELI, {39,14}},
    {7, FLANK, {40,16}}, {10, ELI, {36,12}},
    {13, FLANK, {34,13}}, {14, ELI, {32,12}}, {18, ELI, {28,13}},
    {19, FLANK, {27,14}}, {20, WARDEN, {25,12}}, {24, ELI, {26,12}},
    {28, GUARD, {24,13}}, {30, TRUCK, {23,11}},
    {34, EAST_C, {29,13}}, {35, ELI, {25,14}},
    {40, WARDEN, {26,13}}, {46, TRUCK, {24,12}},
    {51, ELI, {27,15}}, {53, TRUCK, {24,13}},
    {55, WEST_A, {21,11}}, {56, WEST_B, {21,14}}, {57, WEST_C, {21,15}},
    {58, EAST_A, {29,15}}, {62, EAST_B, {28,13}},
    {64, EAST_D, {28,16}}, {65, GUARD, {26,14}},
    {71, GUARD, {25,15}}, {72, TRUCK, {25,14}}, {73, WEST_A, {23,11}},
    {75, WEST_B, {23,13}}, {76, ELI, {28,17}}, {77, TRUCK, {26,16}},
    {78, EAST_C, {27,13}}, {79, WARDEN, {27,16}}, {81, TRUCK, {29,17}},
    {83, WEST_C, {24,14}}, {84, ELI, {30,17}}, {86, TRUCK, {31,18}},
    {87, GUARD, {25,14}}, {89, WARDEN, {30,18}}, {90, WEST_D, {27,14}},
    {92, ELI, {28,17}}, {94, ELI, {27,16}}, {95, GUARD, {26,15}},
    {96, TRUCK, {34,18}}, {97, WARDEN, {33,18}}, {100, GUARD, {27,16}},
    {103, ELI, {29,17}}, {105, GUARD, {30,17}}, {108, WEST_D, {25,14}},
    {109, ELI, {32,17}}, {111, GUARD, {32,18}}, {116, ELI, {33,19}},
    {116, EAST_A, {24,13}}, {116, EAST_B, {23,13}}, {117, EAST_C, {24,12}},
    {117, EAST_D, {25,13}}, {118, GUARD, {33,17}}, {118, WEST_A, {23,12}},
    {119, WEST_B, {25,12}}, {119, WEST_C, {25,13}}, {119, WEST_D, {24,14}},
    {121, WARDEN, {34,17}}, {136, TRUCK, {38,19}},
    {137, GUARD, {37,19}}, {138, ELI, {37,18}}, {139, WARDEN, {38,18}},
};

static bool revised_cast(void) {
    DC_SetAlliance(0, 7, 0, false);
    for (size_t i = 0; i < sizeof revised_taar / sizeof *revised_taar; ++i)
        if (!cast_unit(revised_taar[i].role, revised_taar[i].type, revised_taar[i].cell, 7))
            return false;
    /* The scout survived the patrol's earlier fight. */
    actor(SCOUT)->hp = actor(SCOUT)->max_hp / 4;
    return true;
}

static bool revised_move(int role, ivec2_t cell) {
    mobj_t *mo = actor(role);
    if (!alive(mo)) return role >= SCOUT;
    mo->attack.target = NULL;
    mo->move_only = true;
    return move_cast(role, cell);
}

static bool revised_attack(int from, int to) {
    mobj_t *a = actor(from), *b = actor(to);
    if (!alive(a) || !alive(b) || !P_CanTarget(a, b) || !P_InAttackRange(a, b) ||
        !P_VisibleTo(a, b) || gameinfo->states[a->core.state_id].group == 3 ||
        a->attack.cooldown_left_ms > 0) return false;
    a->move_only = false;
    return fire_at(from, to);
}

static bool revised_stage(int frame, int *opening, int *siege) {
    const int sec = frame / FILM_FPS;
    const bool eli_fires = sec < 7 || (sec >= 97 && sec < 102);
    if (!eli_fires && alive(actor(ELI))) actor(ELI)->attack.target = NULL;
    if (sec >= 2 && alive(actor(SCOUT))) actor(SCOUT)->attack.target = NULL;
    if ((sec < 9 || sec >= 10) && alive(actor(FLANK))) actor(FLANK)->attack.target = NULL;
    const bool reaper_probe = sec >= 35 && sec < 38;
    const bool guard_contact = (sec >= 70 && sec < 72) || (sec >= 88 && sec < 90);
    const bool west_volley = (sec >= 67 && sec < 70) || (sec >= 81 && sec < 84);
    const bool final_assault = sec >= 105 && sec < 116;
    for (int role = EAST_A; role <= WEST_D; ++role) {
        bool fires = (role == EAST_C && reaper_probe) || (role == EAST_D && guard_contact) ||
            (role == WEST_A && west_volley) || (role >= WEST_B && final_assault);
        if (!fires && alive(actor(role))) actor(role)->attack.target = NULL;
    }
    if (alive(actor(GUARD)) && !(sec >= 68 && sec < 73)) actor(GUARD)->attack.target = NULL;
    if (frame % FILM_FPS == 0) {
        for (size_t i = 0; i < sizeof revised_orders / sizeof *revised_orders; ++i)
            if (revised_orders[i].time == sec && !revised_move(revised_orders[i].role, revised_orders[i].cell))
                return false;
        if ((sec == 16 && alive(actor(SCOUT))) ||
            (sec == 105 && !alive(actor(POST))) ||
            (sec == 126 && (alive(actor(POST)) ||
                !close_to(actor(ELI), actor(TRUCK), 5) || !close_to(actor(GUARD), actor(TRUCK), 5)))) {
            fprintf(stderr, "Combat or evacuation checkpoint failed at %ds\n", sec);
            return false;
        }
    }
    if (frame % 5) return true;
    if (sec < 8) {
        if (sec < 2) *opening += revised_attack(SCOUT, ELI);
        if (sec >= 2 && sec < 7) *opening += revised_attack(ELI, SCOUT);
    }
    if (sec == 9) revised_attack(FLANK, ELI);
    if (sec >= 18 && sec < 31 && revised_attack(POST, FLANK)) ++*siege;
    if (reaper_probe) revised_attack(EAST_C, POST);
    if (sec >= 58 && sec < 105) {
        for (int role = EAST_A; role <= WEST_D; ++role) {
            if (revised_attack(POST, role)) ++*siege;
            if (role == EAST_D && guard_contact) revised_attack(role, GUARD);
            else if (role == WEST_A && west_volley) revised_attack(role, POST);
        }
        if (sec >= 68 && sec < 74) {
            revised_attack(GUARD, EAST_D);
            revised_attack(GUARD, EAST_A);
        }
        if (sec >= 97 && sec < 102)
            for (int role = EAST_A; role <= WEST_D; ++role)
                if (revised_attack(ELI, role)) break;
    }
    if (final_assault)
        for (int role = WEST_B; role <= WEST_D; ++role) revised_attack(role, POST);
    return true;
}
