/*
 * logic_engine.c -- see logic_engine.h. Section numbers refer to logic_node_spec.md.
 *
 * Written from the RR-CirKits manuals by way of that specification. No code here comes from other
 * implementations of the same conditionals.
 */
#include "logic_engine.h"

#include <string.h>

#define NOBODY 0xFF                     /* no conditional */
#define UNKNOWN_SPEED 0xFF

/* In the saved states (8.3), what two bits can say beyond LOGIC_FALSE, LOGIC_TRUE and LOGIC_NONE. */
#define SAVED_AND_THEN 3                /* Variable 2: true, and V1 was true first */
#define SAVED_CHAINED 3                 /* outcome: true, from the Send then Send Next above */

/* LogicState.trigger */
enum { NOT_TRIGGERED, TRIGGERED, TRIGGERED_ALWAYS_SENDS };

/* ------------------------------------------------------------------ settings */

static uint64_t readEvent(const uint8_t *bytes)
{
    uint64_t event = 0;
    for (int i = 0; i < 8; i++) event = event << 8 | bytes[i];
    return event;
}

/* A value the setting does not have, such as 0xFF from an erased chip, reads as its default. */
static uint8_t readChoice(uint8_t value, uint8_t highest, uint8_t standard)
{
    return value <= highest ? value : standard;
}

static void readVariable(LogicVariable *variable, const uint8_t *bytes)
{
    const uint8_t source = bytes[1];
    const bool known = source < LOGIC_SOURCE_CIRCUIT_1 + 8
                       || (source >= LOGIC_SOURCE_LINE && source <= LOGIC_SOURCE_CIRCUIT);

    variable->trigger = readChoice(bytes[0], LOGIC_TRIGGER_NONE, LOGIC_TRIGGER_CHANGE);
    variable->source = known ? source : LOGIC_SOURCE_EVENTS;
    variable->speed = readChoice(bytes[2], 7, 0);
    variable->number = bytes[3];
    variable->trueEvent = readEvent(bytes + 4);
    variable->falseEvent = readEvent(bytes + 12);
}

/* The layout is 7.2. The description, bytes 0 to 31, means nothing here. */
static void readConditional(LogicConditional *conditional, const uint8_t *bytes)
{
    static const uint16_t unitMs[] = { 1, 1000, 60000 };
    const uint32_t delay = (uint32_t)bytes[76] << 8 | bytes[77];

    conditional->group = readChoice(bytes[32], LOGIC_GROUP_LAST, LOGIC_GROUP_BLOCKED);
    readVariable(&conditional->variable[0], bytes + 33);
    conditional->function = readChoice(bytes[53], LOGIC_NULL, LOGIC_AND);
    readVariable(&conditional->variable[1], bytes + 54);
    conditional->whenTrue = readChoice(bytes[74], LOGIC_SEND_NEXT, LOGIC_SEND_EXIT);
    conditional->whenFalse = readChoice(bytes[75], LOGIC_SEND_NEXT, LOGIC_EVALUATE);
    conditional->delayMs = (delay <= 60000 ? delay : 0) * unitMs[readChoice(bytes[78], LOGIC_MINUTES, 0)];
    conditional->retriggerable = bytes[79] == 1;
    for (int a = 0; a < 4; a++) {
        conditional->action[a].send = readChoice(bytes[80 + a * 9], LOGIC_DELAYED_IF_FALSE, LOGIC_DONT_SEND);
        conditional->action[a].event = readEvent(bytes + 81 + a * 9);
    }
}

/* --------------------------------------------------------- small questions */

static bool isBlocked(const LogicEngine *engine, uint8_t i)
{
    return engine->conditional[i].group == LOGIC_GROUP_BLOCKED;
}

static bool isChangeFunction(const LogicConditional *conditional)
{
    return conditional->function == LOGIC_AND_CHANGE || conditional->function == LOGIC_OR_CHANGE;
}

/* The function decides which variables matter (4.2). */
static bool usesVariable(const LogicConditional *conditional, int v)
{
    switch (conditional->function) {
    case LOGIC_V1_ONLY: return v == 0;
    case LOGIC_V2_ONLY: return v == 1;
    case LOGIC_NULL:    return false;
    default:            return true;
    }
}

/* What the variables give. "AND then" also needs to know which came first, so it is not here. */
static bool combine(uint8_t function, bool v1, bool v2)
{
    switch (function) {
    case LOGIC_AND: case LOGIC_AND_CHANGE: return v1 && v2;
    case LOGIC_OR:  case LOGIC_OR_CHANGE:  return v1 || v2;
    case LOGIC_XOR:     return v1 != v2;
    case LOGIC_V1_ONLY: return v1;
    case LOGIC_V2_ONLY: return v2;
    case LOGIC_NULL:    return true;
    default:            return false;
    }
}

/* The value now. A "=> change" function is true only for the event that triggered it (4.3). */
static bool valueNow(const LogicEngine *engine, uint8_t i)
{
    if (isChangeFunction(&engine->conditional[i]))
        return engine->state[i].trigger == TRIGGERED_ALWAYS_SENDS;
    return engine->state[i].value;
}

/* The value another conditional sees. A "=> change" function has none that lasts (5.1). */
static bool valueSeen(const LogicEngine *engine, uint8_t i)
{
    return i < engine->count && !isBlocked(engine, i) && !isChangeFunction(&engine->conditional[i])
           && engine->state[i].value;
}

static bool actionSends(uint8_t action)
{
    return action == LOGIC_SEND_EXIT || action == LOGIC_SEND_EVALUATE || action == LOGIC_SEND_NEXT;
}

static bool actionExits(uint8_t action)
{
    return action == LOGIC_SEND_EXIT || action == LOGIC_EXIT;
}

static bool isImmediate(uint8_t send, bool outcome)
{
    return send == LOGIC_IMMEDIATELY || send == (outcome ? LOGIC_IMMEDIATE_IF_TRUE : LOGIC_IMMEDIATE_IF_FALSE);
}

static bool isDelayed(uint8_t send, bool outcome)
{
    return send == LOGIC_AFTER_DELAY || send == (outcome ? LOGIC_DELAYED_IF_TRUE : LOGIC_DELAYED_IF_FALSE);
}

/* The next conditional of the group that is not Blocked. */
static uint8_t nextInGroup(const LogicEngine *engine, uint8_t i, uint8_t last)
{
    while (i++ < last)
        if (!isBlocked(engine, i)) return i;
    return NOBODY;
}

static void setOutcome(LogicEngine *engine, uint8_t i, uint8_t outcome, uint8_t owner)
{
    LogicState *state = &engine->state[i];
    if (state->outcome != outcome) engine->statesChanged = true;
    state->outcome = outcome;
    state->outcomeOwner = owner;
}

/* ------------------------------------------------------------------ queues */

static void countLost(LogicEngine *engine)
{
    if (engine->eventsLost < UINT16_MAX) engine->eventsLost++;
}

static void queueItem(LogicEngine *engine, LogicItem item)
{
    if (engine->queueCount == LOGIC_QUEUE_SIZE) {
        countLost(engine);
        return;
    }
    engine->queue[(engine->queueFirst + engine->queueCount++) % LOGIC_QUEUE_SIZE] = item;
}

/* Something conditional i caused goes back to the engine, unless the chain is too long (4.8, 4.9). */
static void returnItem(LogicEngine *engine, uint8_t i, LogicItem item)
{
    if (item.chain > LOGIC_CHAIN_LIMIT) engine->chainStopped = i + 1;
    else queueItem(engine, item);
}

static void emptyOutgoing(LogicEngine *engine)
{
    while (engine->outgoingCount && engine->sendEvent(engine->context, engine->outgoing[engine->outgoingFirst])) {
        engine->outgoingFirst = (uint16_t)((engine->outgoingFirst + 1) % LOGIC_OUTGOING_SIZE);
        engine->outgoingCount--;
    }
}

static void sendEvent(LogicEngine *engine, uint8_t i, uint64_t event, uint8_t chain)
{
    if (event == 0) return;
    if (engine->outgoingCount == LOGIC_OUTGOING_SIZE) emptyOutgoing(engine);
    if (engine->outgoingCount == LOGIC_OUTGOING_SIZE) countLost(engine);
    else engine->outgoing[(engine->outgoingFirst + engine->outgoingCount++) % LOGIC_OUTGOING_SIZE] = event;
    returnItem(engine, i, (LogicItem){ .event = event, .chain = chain + 1 });
}

/* ------------------------------------------------- sending one conditional */

/*
 * Sends a conditional's actions for an outcome and starts its delay (4.5, 4.6). owner is the
 * conditional whose value the outcome depends on. Returns false if the rate limit held it back.
 */
static bool sendActions(LogicEngine *engine, uint8_t i, bool outcome, uint8_t owner, uint8_t chain)
{
    const LogicConditional *conditional = &engine->conditional[i];
    LogicState *state = &engine->state[i];
    bool immediate = false, delayed = false;

    state->hasSent = true;
    for (int a = 0; a < 4; a++) {
        if (conditional->action[a].event == 0) continue;
        immediate |= isImmediate(conditional->action[a].send, outcome);
        delayed |= isDelayed(conditional->action[a].send, outcome);
    }
    if (!immediate && !delayed) return true;

    if (engine->time < state->pausedUntil) return false;
    if (state->sends == 0 || engine->time - state->rateStart >= 1000) {
        state->rateStart = engine->time;
        state->sends = 0;
    }
    if (state->sends == LOGIC_RATE_LIMIT) {
        state->pausedUntil = engine->time + LOGIC_RATE_PAUSE_MS;
        state->delayRunning = false;
        engine->ratePaused = i + 1;
        return false;
    }
    state->sends++;

    for (int a = 0; a < 4; a++)
        if (isImmediate(conditional->action[a].send, outcome))
            sendEvent(engine, i, conditional->action[a].event, chain);
    if (delayed && (!state->delayRunning || conditional->retriggerable)) {
        state->delayRunning = true;
        state->delayDue = engine->time + conditional->delayMs;
        state->delayOutcome = outcome;
        state->delayOwner = owner;
    }
    return true;
}

static void finishDelay(LogicEngine *engine, uint8_t i)
{
    const LogicConditional *conditional = &engine->conditional[i];
    LogicState *state = &engine->state[i];

    state->delayRunning = false;
    for (int a = 0; a < 4; a++)
        if (isDelayed(conditional->action[a].send, state->delayOutcome))
            sendEvent(engine, i, conditional->action[a].event, 0);
}

/* The delay that ends first, or NOBODY. */
static uint8_t firstDelay(const LogicEngine *engine)
{
    uint8_t first = NOBODY;
    for (uint8_t i = 0; i < engine->count; i++)
        if (engine->state[i].delayRunning
            && (first == NOBODY || engine->state[i].delayDue < engine->state[first].delayDue))
            first = i;
    return first;
}

static bool delayIsDue(const LogicEngine *engine)
{
    const uint8_t i = firstDelay(engine);
    return i != NOBODY && engine->state[i].delayDue <= engine->clock;
}

/* -------------------------------------------------------- evaluating (4.4) */

/* Whether conditional i, with this value, keeps the group from going further. */
static bool exitsGroup(const LogicEngine *engine, uint8_t i, uint8_t last, bool value)
{
    uint8_t action = value ? engine->conditional[i].whenTrue : engine->conditional[i].whenFalse;
    while (action == LOGIC_SEND_NEXT) {
        i = nextInGroup(engine, i, last);
        if (i == NOBODY) return true;
        action = engine->conditional[i].whenTrue;
    }
    return actionExits(action);
}

static void evaluateGroup(LogicEngine *engine, uint8_t first, uint8_t last, uint8_t chain)
{
    /* The entry is the first triggered conditional. One before it may keep the group from it. */
    uint8_t i = first;
    while (engine->state[i].trigger == NOT_TRIGGERED) {
        if (!isBlocked(engine, i) && !isChangeFunction(&engine->conditional[i])
            && exitsGroup(engine, i, last, engine->state[i].value)) return;
        if (i++ == last) return;
    }

    while (i != NOBODY) {
        const LogicConditional *conditional = &engine->conditional[i];
        const LogicState *state = &engine->state[i];
        const uint8_t owner = i;
        const bool outcome = valueNow(engine, i);
        const bool canStand = !isChangeFunction(conditional);
        uint8_t action = outcome ? conditional->whenTrue : conditional->whenFalse;
        bool stands = false, sent = false;

        if (actionSends(action)) {
            stands = state->outcome == (outcome ? LOGIC_TRUE : LOGIC_FALSE) && state->trigger != TRIGGERED_ALWAYS_SENDS;
            if (!stands) sent = sendActions(engine, i, outcome, owner, chain);
        }
        setOutcome(engine, i, canStand && (stands || sent) ? outcome : LOGIC_NONE, owner);

        while (action == LOGIC_SEND_NEXT) {                         /* 4.7 */
            i = nextInGroup(engine, i, last);
            if (i == NOBODY) return;
            action = engine->conditional[i].whenTrue;
            const bool follows = actionSends(action)
                                 && (stands || (sent && sendActions(engine, i, true, owner, chain)));
            setOutcome(engine, i, canStand && follows ? LOGIC_TRUE : LOGIC_NONE, owner);
        }

        if (actionExits(action)) {
            /* This one takes over: everything below loses its outcome and its delay. */
            while (i++ < last) {
                setOutcome(engine, i, LOGIC_NONE, i);
                engine->state[i].delayRunning = false;
            }
            return;
        }
        i = nextInGroup(engine, i, last);
    }
}

static void evaluateGroups(LogicEngine *engine, uint8_t chain)
{
    uint8_t first = 0;
    while (first < engine->count) {
        uint8_t last = first;
        while (last < engine->count - 1 && engine->conditional[last].group != LOGIC_GROUP_LAST) last++;
        evaluateGroup(engine, first, last, chain);
        first = last + 1;
    }
}

/* ------------------------------------------- handling one event (4.2, 4.3) */

/* What an item says about a variable: LOGIC_TRUE, LOGIC_FALSE, or LOGIC_NONE for nothing. */
/* A source that reports through LogicItems of its own (5.1). */
static bool reportsItself(uint8_t source)
{
    return source >= LOGIC_SOURCE_LINE && source <= LOGIC_SOURCE_STARTED;
}

/* Which received track circuit a variable watches, counting from 0, or -1 for none (5.3). */
static int circuitOf(const LogicEngine *engine, const LogicVariable *variable)
{
    int c = -1;
    if (variable->source >= LOGIC_SOURCE_CIRCUIT_1 && variable->source < LOGIC_SOURCE_CIRCUIT_1 + 8)
        c = variable->source - LOGIC_SOURCE_CIRCUIT_1;
    else if (variable->source == LOGIC_SOURCE_CIRCUIT)
        c = variable->number - 1;
    return c >= 0 && c < engine->circuits ? c : -1;
}

static uint8_t reportFor(const LogicEngine *engine, const LogicVariable *variable, const LogicItem *item)
{
    if (reportsItself(variable->source)) {
        if (item->source != variable->source) return LOGIC_NONE;
        if (item->source != LOGIC_SOURCE_STARTED && item->number != variable->number) return LOGIC_NONE;
        return item->on;
    }
    if (item->source != LOGIC_SOURCE_EVENTS) return LOGIC_NONE;
    if (variable->source == LOGIC_SOURCE_EVENTS) {
        if (item->event == variable->trueEvent) return LOGIC_TRUE;
        if (item->event == variable->falseEvent) return LOGIC_FALSE;
        return LOGIC_NONE;
    }
    const int c = circuitOf(engine, variable);
    if (c < 0) return LOGIC_NONE;
    const uint64_t link = engine->link[c];
    if (link == 0 || item->event - link >= 8) return LOGIC_NONE;
    return item->event - link == variable->speed;
}

static void updateConditional(LogicEngine *engine, uint8_t i, const LogicItem *item, bool silent)
{
    const LogicConditional *conditional = &engine->conditional[i];
    LogicState *state = &engine->state[i];
    const bool v1Before = state->on[0], v2Before = state->on[1], valueBefore = state->value;
    bool fired[2] = { false, false }, always = false;

    state->trigger = NOT_TRIGGERED;
    state->valueChanged = false;
    if (isBlocked(engine, i)) return;

    for (int v = 0; v < 2; v++) {
        const LogicVariable *variable = &conditional->variable[v];
        if (!usesVariable(conditional, v)) continue;
        const uint8_t report = reportFor(engine, variable, item);
        if (report == LOGIC_NONE) continue;
        const bool changed = !state->seen[v] || state->on[v] != (report == LOGIC_TRUE);
        if (changed) {
            state->on[v] = report == LOGIC_TRUE;
            state->seen[v] = true;
            engine->statesChanged = true;
        }
        if (variable->trigger == LOGIC_TRIGGER_MATCH && !silent) fired[v] = always = true;
        else fired[v] = changed && variable->trigger != LOGIC_TRIGGER_NONE;
    }

    const bool result = combine(conditional->function, state->on[0], state->on[1]);
    if (conditional->function == LOGIC_AND_THEN) {
        /* True from V2 becoming true, with V1 true before that, until either goes false. With On
           Matching Event, V2 reported true again counts too. */
        const bool both = state->on[0] && state->on[1];
        state->value = valueBefore && both;
        if (!silent && both && v1Before && fired[1]
            && (!v2Before || conditional->variable[1].trigger == LOGIC_TRIGGER_MATCH)) {
            state->value = true;
            state->trigger = TRIGGERED_ALWAYS_SENDS;
        }
        state->valueChanged = state->value != valueBefore;
    } else if (isChangeFunction(conditional)) {
        state->value = result;
        if (!silent && result != valueBefore && (fired[0] || fired[1])) state->trigger = TRIGGERED_ALWAYS_SENDS;
    } else {
        state->value = result;
        state->valueChanged = result != valueBefore;
        if (fired[0] || fired[1]) state->trigger = always ? TRIGGERED_ALWAYS_SENDS : TRIGGERED;
    }
}

static void handleItem(LogicEngine *engine, const LogicItem *item)
{
    const bool silent = item->quiet && engine->phase <= LOGIC_EVALUATING;
    bool any = false;

    if (item->source == LOGIC_SOURCE_EVENTS) {
        engine->lastEvent = item->event;
        for (int c = 0; c < engine->circuits; c++) {
            const uint64_t speed = item->event - engine->link[c];
            if (engine->link[c] == 0 || speed >= 8 || speed == engine->speed[c]) continue;
            engine->speed[c] = (uint8_t)speed;
            engine->statesChanged = true;
        }
    }

    for (uint8_t i = 0; i < engine->count; i++) {
        updateConditional(engine, i, item, silent);
        any |= engine->state[i].trigger != NOT_TRIGGERED;
    }

    /* An outcome stands, and its delay runs, only while the value behind it stays (4.5, 4.6). */
    for (uint8_t i = 0; i < engine->count; i++) {
        LogicState *state = &engine->state[i];
        if (state->outcome != LOGIC_NONE && engine->state[state->outcomeOwner].valueChanged)
            setOutcome(engine, i, LOGIC_NONE, i);
        if (state->delayRunning && engine->state[state->delayOwner].valueChanged) state->delayRunning = false;
        if (silent && state->trigger != NOT_TRIGGERED) state->startTrigger = true;
    }
    if (any && !silent) evaluateGroups(engine, item->chain);

    for (uint8_t i = 0; i < engine->count; i++) {
        const LogicState *state = &engine->state[i];
        if (state->valueChanged && state->watched)
            returnItem(engine, i, (LogicItem){ .source = LOGIC_SOURCE_CONDITIONAL, .number = i + 1,
                                               .on = state->value, .quiet = silent, .chain = item->chain + 1 });
    }
}

/* ------------------------------------------------------- loading settings */

/* Whether a variable's source is on now. One that watches events has to wait for an event. */
static bool sourceIsOn(const LogicEngine *engine, const LogicVariable *variable)
{
    const uint8_t n = variable->number - 1;
    switch (variable->source) {
    case LOGIC_SOURCE_EVENTS:      return false;
    case LOGIC_SOURCE_LINE:        return n < LOGIC_LINES && (engine->linesOn >> n & 1);
    case LOGIC_SOURCE_CONDITIONAL: return valueSeen(engine, n);
    case LOGIC_SOURCE_CLOCK_TIME:  return n < LOGIC_CLOCK_TIMES && (engine->clockTimesOn >> n & 1);
    case LOGIC_SOURCE_STARTED:     return engine->phase == LOGIC_RUNNING;
    default: {
        const int c = circuitOf(engine, variable);
        return c >= 0 && engine->speed[c] == variable->speed;
    }
    }
}

static void findWatched(LogicEngine *engine)
{
    for (uint8_t i = 0; i < engine->count; i++) engine->state[i].watched = false;
    for (uint8_t i = 0; i < engine->count; i++) {
        if (isBlocked(engine, i)) continue;
        for (int v = 0; v < 2; v++) {
            const LogicVariable *variable = &engine->conditional[i].variable[v];
            const uint8_t n = variable->number - 1;
            if (variable->source == LOGIC_SOURCE_CONDITIONAL && n < engine->count
                && usesVariable(&engine->conditional[i], v)) engine->state[n].watched = true;
        }
    }
}

/* Forgets a conditional's states. before is the value the others saw until now. */
static void resetConditional(LogicEngine *engine, uint8_t i, bool before)
{
    const LogicConditional *conditional = &engine->conditional[i];
    LogicState *state = &engine->state[i];
    const bool watched = state->watched;

    for (uint8_t j = 0; j < engine->count; j++) {
        LogicState *other = &engine->state[j];
        if (other->outcome != LOGIC_NONE && other->outcomeOwner == i) setOutcome(engine, j, LOGIC_NONE, j);
        if (other->delayRunning && other->delayOwner == i) other->delayRunning = false;
    }
    memset(state, 0, sizeof *state);
    state->watched = watched;
    state->outcome = LOGIC_NONE;
    state->outcomeOwner = i;
    engine->statesChanged = true;

    /* Until startup begins, the sources may not be loaded yet. leaveStarting() does this then. */
    const bool loading = engine->phase == LOGIC_STARTING;
    if (!isBlocked(engine, i)) {
        for (int v = 0; v < 2 && !loading; v++)
            state->on[v] = usesVariable(conditional, v) && sourceIsOn(engine, &conditional->variable[v]);
        state->value = combine(conditional->function, state->on[0], state->on[1]);
    }
    if (watched && !loading && valueSeen(engine, i) != before)
        queueItem(engine, (LogicItem){ .source = LOGIC_SOURCE_CONDITIONAL, .number = i + 1,
                                       .on = !before, .quiet = true });
}

void LogicEngine_init(LogicEngine *engine, uint8_t count, uint8_t circuits, LogicSendEvent send, void *context)
{
    memset(engine, 0, sizeof *engine);
    engine->count = count <= LOGIC_MAX_CONDITIONALS ? count : LOGIC_MAX_CONDITIONALS;
    engine->circuits = circuits <= LOGIC_MAX_TRACK_CIRCUITS ? circuits : LOGIC_MAX_TRACK_CIRCUITS;
    engine->sendEvent = send;
    engine->context = context;
    memset(engine->speed, UNKNOWN_SPEED, sizeof engine->speed);
    for (uint8_t i = 0; i < engine->count; i++) engine->state[i].outcome = LOGIC_NONE;
}

bool LogicEngine_loadConditional(LogicEngine *engine, uint8_t index, const uint8_t bytes[LOGIC_CONDITIONAL_BYTES])
{
    LogicConditional loaded;
    if (index >= engine->count) return false;
    memset(&loaded, 0, sizeof loaded);                              /* also the padding, for memcmp */
    readConditional(&loaded, bytes);
    if (memcmp(&loaded, &engine->conditional[index], sizeof loaded) == 0) return false;

    const bool before = valueSeen(engine, index);
    memcpy(&engine->conditional[index], &loaded, sizeof loaded);
    findWatched(engine);
    resetConditional(engine, index, before);
    return true;
}

bool LogicEngine_setTrackCircuit(LogicEngine *engine, uint8_t index, uint64_t link)
{
    if (index >= engine->circuits || engine->link[index] == link) return false;
    engine->link[index] = link;
    engine->speed[index] = UNKNOWN_SPEED;
    engine->statesChanged = true;
    for (uint8_t i = 0; i < engine->count; i++) {
        const LogicConditional *conditional = &engine->conditional[i];
        bool affected = false;
        for (int v = 0; v < 2; v++)
            affected |= usesVariable(conditional, v) && circuitOf(engine, &conditional->variable[v]) == index;
        if (affected) resetConditional(engine, i, valueSeen(engine, i));
    }
    return true;
}

/* ----------------------------------------------------------- states (8.3) */

/* Variables: bytes 0-63, two bits each. Outcomes: 64-95, two bits each. Speeds: 96 on, one byte each. */
static void putTwoBits(uint8_t *bytes, unsigned n, unsigned value)
{
    const unsigned shift = n % 4 * 2;
    bytes[n / 4] = (uint8_t)((bytes[n / 4] & ~(3u << shift)) | value << shift);
}

static uint8_t getTwoBits(const uint8_t *bytes, unsigned n)
{
    return bytes[n / 4] >> n % 4 * 2 & 3;
}

bool LogicEngine_idle(const LogicEngine *engine)
{
    return engine->queueCount == 0;
}

void LogicEngine_saveStates(const LogicEngine *engine, uint8_t *bytes)
{
    memset(bytes, 0xAA, 96);                                        /* LOGIC_NONE everywhere */
    for (uint8_t i = 0; i < engine->count; i++) {
        const LogicState *state = &engine->state[i];
        for (unsigned v = 0; v < 2; v++)
            if (state->on[v] || state->seen[v]) putTwoBits(bytes, i * 2u + v, state->on[v]);
        if (engine->conditional[i].function == LOGIC_AND_THEN && state->value)
            putTwoBits(bytes, i * 2u + 1, SAVED_AND_THEN);
        const bool chained = state->outcome != LOGIC_NONE && state->outcomeOwner != i;
        putTwoBits(bytes + 64, i, chained ? SAVED_CHAINED : state->outcome);
    }
    memcpy(bytes + 96, engine->speed, engine->circuits);
}

void LogicEngine_restoreStates(LogicEngine *engine, const uint8_t *bytes)
{
    for (int c = 0; c < engine->circuits; c++)
        engine->speed[c] = engine->link[c] && bytes[96 + c] < 8 ? bytes[96 + c] : UNKNOWN_SPEED;

    uint8_t above = NOBODY;                                         /* the one before, in the same group */
    for (uint8_t i = 0; i < engine->count; i++) {
        const LogicConditional *conditional = &engine->conditional[i];
        LogicState *state = &engine->state[i];
        if (isBlocked(engine, i)) continue;

        for (unsigned v = 0; v < 2; v++) {
            const uint8_t saved = getTwoBits(bytes, i * 2u + v);
            if (!usesVariable(conditional, v) || conditional->variable[v].source == LOGIC_SOURCE_STARTED) continue;
            state->on[v] = saved & 1;
            state->seen[v] = saved != LOGIC_NONE;
        }
        state->value = conditional->function == LOGIC_AND_THEN
                           ? state->on[0] && state->on[1] && getTwoBits(bytes, i * 2u + 1) == SAVED_AND_THEN
                           : combine(conditional->function, state->on[0], state->on[1]);

        /* An outcome comes back only if it still follows from a value: its own, or through a chain
           that of the conditional above. Settings may have changed since the states were saved. */
        const uint8_t outcome = getTwoBits(bytes + 64, i);
        const LogicState *aboveState = above == NOBODY ? NULL : &engine->state[above];
        const bool reached = aboveState && aboveState->outcome != LOGIC_NONE
                             && (aboveState->outcome == LOGIC_TRUE ? engine->conditional[above].whenTrue
                                                                   : engine->conditional[above].whenFalse) == LOGIC_SEND_NEXT;
        state->outcome = LOGIC_NONE;
        state->outcomeOwner = i;
        if (outcome == SAVED_CHAINED && reached) {
            state->outcome = LOGIC_TRUE;
            state->outcomeOwner = aboveState->outcomeOwner;
        } else if (outcome == state->value && !isChangeFunction(conditional)) {
            state->outcome = outcome;
        }
        above = conditional->group == LOGIC_GROUP_LAST ? NOBODY : i;
    }
}

/* ------------------------------------------------------------- startup (6) */

/*
 * Everything is loaded. A variable that watches a conditional may not agree with it yet: the two
 * were loaded one after the other, or the settings changed after the states were saved.
 */
static void leaveStarting(LogicEngine *engine)
{
    for (uint8_t i = 0; i < engine->count; i++) {
        if (isBlocked(engine, i)) continue;
        for (int v = 0; v < 2; v++) {
            const LogicVariable *variable = &engine->conditional[i].variable[v];
            if (!usesVariable(&engine->conditional[i], v) || variable->source != LOGIC_SOURCE_CONDITIONAL) continue;
            const bool on = sourceIsOn(engine, variable);
            if (on != engine->state[i].on[v])
                queueItem(engine, (LogicItem){ .source = LOGIC_SOURCE_CONDITIONAL, .number = variable->number,
                                               .on = on, .quiet = true });
        }
    }
}

void LogicEngine_ask(LogicEngine *engine)
{
    if (engine->phase != LOGIC_STARTING) return;
    leaveStarting(engine);
    engine->phase = LOGIC_ASKING;
}

void LogicEngine_answer(LogicEngine *engine, uint64_t event)
{
    if (engine->phase == LOGIC_ASKING && event != 0) queueItem(engine, (LogicItem){ .event = event, .quiet = true });
}

void LogicEngine_start(LogicEngine *engine, bool repeat)
{
    if (engine->phase > LOGIC_ASKING) return;
    if (engine->phase == LOGIC_STARTING) leaveStarting(engine);
    engine->phase = LOGIC_EVALUATING;
    engine->repeat = repeat;
}

/* One step of startup. Each waits until everything the step before it caused has been handled. */
static void continueStart(LogicEngine *engine)
{
    if (engine->phase == LOGIC_EVALUATING) {
        for (uint8_t i = 0; i < engine->count; i++)
            engine->state[i].trigger = engine->state[i].startTrigger ? TRIGGERED : NOT_TRIGGERED;
        engine->phase = LOGIC_REPEATING;
        evaluateGroups(engine, 0);
        return;
    }
    for (uint8_t i = 0; i < engine->count && engine->repeat; i++) {
        const LogicState *state = &engine->state[i];
        if (state->outcome != LOGIC_NONE && !state->hasSent)
            sendActions(engine, i, state->outcome == LOGIC_TRUE, state->outcomeOwner, 0);
    }
    engine->phase = LOGIC_RUNNING;
    queueItem(engine, (LogicItem){ .source = LOGIC_SOURCE_STARTED, .on = true });
}

/* ---------------------------------------------------------------- running */

void LogicEngine_event(LogicEngine *engine, uint64_t event)
{
    if (event != 0) queueItem(engine, (LogicItem){ .event = event });
}

void LogicEngine_input(LogicEngine *engine, uint8_t source, uint8_t number, bool on)
{
    const uint8_t n = number - 1;
    if (source == LOGIC_SOURCE_LINE && n < LOGIC_LINES)
        engine->linesOn = (uint16_t)((engine->linesOn & ~(1u << n)) | (unsigned)on << n);
    else if (source == LOGIC_SOURCE_CLOCK_TIME && n < LOGIC_CLOCK_TIMES)
        engine->clockTimesOn = (uint8_t)((engine->clockTimesOn & ~(1u << n)) | (unsigned)on << n);
    else
        return;
    queueItem(engine, (LogicItem){ .source = source, .number = number, .on = on, .quiet = true });
}

bool LogicEngine_run(LogicEngine *engine, uint32_t now, uint16_t most)
{
    bool worked = false;
    engine->clock += (uint32_t)(now - engine->lastNow);
    engine->lastNow = now;

    /* Delays that ended since the last call are handled in order, each at its own time. Until they
       are, what they cause happens at their time too, also when that takes more than one call. */
    if (!engine->behind && !delayIsDue(engine)) engine->time = engine->clock;

    emptyOutgoing(engine);
    for (;;) {
        const bool startStep = engine->phase == LOGIC_EVALUATING || engine->phase == LOGIC_REPEATING;
        engine->behind = engine->queueCount || startStep || delayIsDue(engine);
        if (!engine->behind) {
            engine->time = engine->clock;
            return worked;
        }
        if (most-- == 0) return worked;
        worked = true;

        if (engine->queueCount) {
            const LogicItem item = engine->queue[engine->queueFirst];
            engine->queueFirst = (uint16_t)((engine->queueFirst + 1) % LOGIC_QUEUE_SIZE);
            engine->queueCount--;
            handleItem(engine, &item);
        } else if (startStep) {
            continueStart(engine);
        } else {
            const uint8_t i = firstDelay(engine);
            if (engine->state[i].delayDue > engine->time) engine->time = engine->state[i].delayDue;
            finishDelay(engine, i);
        }
        emptyOutgoing(engine);
    }
}

LogicStatus LogicEngine_status(const LogicEngine *engine, uint8_t index)
{
    LogicStatus status = { LOGIC_NONE, LOGIC_NONE, LOGIC_NONE, LOGIC_NONE, 0 };
    if (index >= engine->count || isBlocked(engine, index)) return status;
    const LogicState *state = &engine->state[index];
    if (state->on[0] || state->seen[0]) status.variable1 = state->on[0];
    if (state->on[1] || state->seen[1]) status.variable2 = state->on[1];
    status.value = valueSeen(engine, index);
    status.outcome = state->outcome;
    if (state->delayRunning && state->delayDue > engine->clock)
        status.delayLeftMs = (uint32_t)(state->delayDue - engine->clock);
    return status;
}

bool LogicEngine_usesVariable(const LogicConditional *conditional, int v)
{
    return usesVariable(conditional, v);
}

bool LogicEngine_actionStands(const LogicEngine *engine, uint8_t index, uint8_t a)
{
    if (index >= engine->count || a >= 4) return false;
    const LogicState *state = &engine->state[index];
    const uint8_t send = engine->conditional[index].action[a].send;
    if (state->outcome == LOGIC_NONE) return false;
    const bool outcome = state->outcome == LOGIC_TRUE;
    return isImmediate(send, outcome) || (isDelayed(send, outcome) && !state->delayRunning);
}
