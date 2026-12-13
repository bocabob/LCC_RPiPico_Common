/*
 * test_logic_engine.c -- the test cases of logic_node_spec.md section 11, and checks of the parts
 * of the engine they do not reach. Run it with run_tests.py.
 *
 * Event IDs are short names packed into 64 bits: "Bocc" is the event 42 6F 63 63 00 00 00 00, and
 * "RX+5" is the fifth event after "RX", and "RX+0" is "RX" itself. Every conditional is loaded from its 116 stored bytes.
 *
 * play() takes a script of "input:output" pairs. An input is an event, or a time in milliseconds to
 * wait until. The output is what the engine must send, with commas between events; events sent while
 * waiting are written with the time they must go out. "Bocc:RED 3000:GRN@2500 Bclr:" means: Bocc
 * sends RED; by 3000 ms GRN goes out, at 2500 ms; Bclr sends nothing.
 */
#include "../logic_engine.h"

#include <string.h>

int putchar(int c);                     /* all the output there is; see rv32_start.c */

static LogicEngine engine;
static uint32_t now;                    /* millis() */
static uint64_t started;                /* the engine's time when now was 0 */
static bool busHasRoom = true;
static char sent[4000];                 /* what went out since the last check */
static unsigned sentLength, sentCount;
static bool showTimes;
static const char *testName;
static int checks, failures;

/* ---------------------------------------------------------------- printing */

static void print(const char *text)
{
    while (*text) putchar(*text++);
}

static void printNumber(unsigned long number)
{
    if (number > 9) printNumber(number / 10);
    putchar((int)('0' + number % 10));
}

static void append(char c)
{
    if (sentLength < sizeof sent - 1) sent[sentLength++] = c;
    sent[sentLength] = 0;
}

static void appendNumber(uint64_t number)
{
    if (number > 9) appendNumber(number / 10);
    append((char)('0' + number % 10));
}

static void fail(const char *what, const char *expected, const char *got)
{
    failures++;
    print("FAILED  "); print(testName); print("\n    at ");
    print(what); print("\n    expected  "); print(*expected ? expected : "nothing");
    print("\n    got       "); print(*got ? got : "nothing"); putchar('\n');
}

/* ------------------------------------------------------------------ events */

static uint64_t eventId(const char *name)
{
    uint64_t event = 0;
    int shift = 56;
    for (; name && *name && *name != '+' && *name != ':'; name++, shift -= 8) event |= (uint64_t)(uint8_t)*name << shift;
    if (name && *name == '+') event += (uint64_t)(name[1] - '0');
    return event;
}

static bool sendToBus(void *context, uint64_t event)
{
    (void)context;
    if (!busHasRoom) return false;
    if (sentLength) append(',');
    for (int shift = 56; shift >= 0; shift -= 8) {
        const uint8_t c = (uint8_t)(event >> shift);
        if (c >= ' ') append((char)c);
        else if (c) { append('+'); append((char)('0' + c)); }
    }
    if (showTimes) { append('@'); appendNumber(engine.time - started); }
    sentCount++;
    return true;
}

static void check(const char *what, const char *expected)
{
    checks++;
    if (strcmp(sent, expected) != 0) fail(what, expected, sent);
    sentLength = 0;
    sent[0] = 0;
}

static void checkThat(const char *what, bool right)
{
    checks++;
    if (!right) fail(what, "true", "false");
}

/* ---------------------------------------------------------------- settings */

typedef struct { const char *yes, *no; int trigger, source, speed, number; } Variable;
typedef struct { int send; const char *event; } Action;
typedef struct {
    int group, function, whenTrue, whenFalse, delay, units, retrigger;
    Variable v1, v2;
    Action actions[4];
} Settings;

static uint8_t stored[LOGIC_MAX_CONDITIONALS][LOGIC_CONDITIONAL_BYTES];
static uint8_t used;
static uint8_t circuits;                /* received track circuits */

static void putEvent(uint8_t *bytes, const char *name)
{
    const uint64_t event = eventId(name);
    for (int i = 0; i < 8; i++) bytes[i] = (uint8_t)(event >> (56 - 8 * i));
}

static void putVariable(uint8_t *bytes, const Variable *variable)
{
    bytes[0] = (uint8_t)variable->trigger;
    bytes[1] = (uint8_t)variable->source;
    bytes[2] = (uint8_t)variable->speed;
    bytes[3] = (uint8_t)variable->number;
    putEvent(bytes + 4, variable->yes);
    putEvent(bytes + 12, variable->no);
}

/* Stores one conditional as JMRI would: the layout of 7.2. */
static void store(uint8_t index, const Settings *s)
{
    uint8_t *bytes = stored[index];
    memset(bytes, 0, LOGIC_CONDITIONAL_BYTES);
    bytes[32] = (uint8_t)s->group;
    putVariable(bytes + 33, &s->v1);
    bytes[53] = (uint8_t)s->function;
    putVariable(bytes + 54, &s->v2);
    bytes[74] = (uint8_t)s->whenTrue;
    bytes[75] = (uint8_t)s->whenFalse;
    bytes[76] = (uint8_t)(s->delay >> 8);
    bytes[77] = (uint8_t)s->delay;
    bytes[78] = (uint8_t)s->units;
    bytes[79] = (uint8_t)s->retrigger;
    for (int a = 0; a < 4; a++) {
        bytes[80 + a * 9] = (uint8_t)s->actions[a].send;
        putEvent(bytes + 81 + a * 9, s->actions[a].event);
    }
}

#define SETTINGS(...) (&(Settings){ .group = LOGIC_GROUP_LAST, .function = LOGIC_V1_ONLY, .whenFalse = LOGIC_EVALUATE, __VA_ARGS__ })
#define ADD(...) store(used++, SETTINGS(__VA_ARGS__))
#define GROUP .group = LOGIC_GROUP_GROUP
#define SEND(...) .actions = { __VA_ARGS__ }
#define NOW(name) { LOGIC_IMMEDIATELY, name }
#define LATER(name) { LOGIC_AFTER_DELAY, name }

/* ------------------------------------------------------------- the engine */

static void wait(uint32_t until)
{
    now = until;
    LogicEngine_run(&engine, now, 10000);
}

static void newTest(const char *name)
{
    testName = name;
    used = 0;
    circuits = 8;
    now = 0;
    showTimes = false;
    memset(stored, 0, sizeof stored);
}

static void load(void)
{
    LogicEngine_init(&engine, used, circuits, sendToBus, 0);
    for (uint8_t i = 0; i < used; i++) LogicEngine_loadConditional(&engine, i, stored[i]);
}

static void begin(void)
{
    load();
    LogicEngine_start(&engine, false);
    LogicEngine_run(&engine, now, 10000);
    started = engine.time - now;
}

static void play(const char *script)
{
    char expected[400];
    while (*script) {
        const char *input = script;
        unsigned n = 0;
        uint32_t until = 0;
        while (*script != ':') {
            until = until * 10 + (uint32_t)(*script - '0');
            script++;
        }
        for (script++; *script && *script != ' '; script++) expected[n++] = *script;
        expected[n] = 0;
        while (*script == ' ') script++;

        if (*input >= '0' && *input <= '9') {
            showTimes = true;
            wait(until);
        } else {
            showTimes = false;
            LogicEngine_event(&engine, eventId(input));
            LogicEngine_run(&engine, now, 10000);
        }
        check(input, expected);
    }
}

/* A power cut: the states are saved, and a new engine starts from them. */
static void powerCut(void)
{
    uint8_t states[LOGIC_MAX_STATES_BYTES + 1];
    uint64_t link[LOGIC_MAX_TRACK_CIRCUITS];
    states[LOGIC_STATES_BYTES(circuits)] = 0x5A;
    LogicEngine_saveStates(&engine, states);
    checkThat("the saved states take LOGIC_STATES_BYTES", states[LOGIC_STATES_BYTES(circuits)] == 0x5A);
    for (uint8_t c = 0; c < circuits; c++) link[c] = engine.link[c];
    load();
    for (uint8_t c = 0; c < circuits; c++) LogicEngine_setTrackCircuit(&engine, c, link[c]);
    LogicEngine_restoreStates(&engine, states);
}

static void answer(const char *name)
{
    LogicEngine_answer(&engine, eventId(name));
    LogicEngine_run(&engine, now, 10000);
    check(name, "");                    /* an answer by itself never sends */
}

static void start(bool repeat)
{
    LogicEngine_start(&engine, repeat);
    LogicEngine_run(&engine, now, 10000);
    started = engine.time - now;
}

/* --------------------------------------- the test cases of the spec's §11 */

static void addMast(int trigger)
{
    ADD(GROUP, .v1 = { "Bocc", "Bclr", trigger }, SEND(NOW("RED")));
    ADD(GROUP, .v1 = { "Cocc", "Cclr", trigger }, SEND(NOW("YEL")));
    ADD(.function = LOGIC_NULL, SEND(NOW("GRN")));
}

static void addSingle(int function, const char *event)
{
    ADD(.v1 = { "A", "a" }, .function = function, .v2 = { "B", "b" }, SEND(NOW(event)));
}

static void tests1to8(void)
{
    newTest("1 Three-aspect mast");
    addMast(LOGIC_TRIGGER_CHANGE);
    begin();
    play("Bclr:GRN Cocc:YEL Bocc:RED Cclr: Cocc: Bclr:YEL Cclr:GRN Cclr: other:");

    newTest("2 Mast, On Matching Event");
    addMast(LOGIC_TRIGGER_MATCH);
    begin();
    play("Bocc:RED Bocc:RED Cocc: Bclr:YEL Bclr:");

    newTest("3 AND");
    addSingle(LOGIC_AND, "X");
    begin();
    play("A: B:X B: b: B:X");

    newTest("4 OR");
    addSingle(LOGIC_OR, "X");
    begin();
    play("A:X B: a: b: B:X");

    newTest("5 XOR, with actions for true and false");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_XOR, .v2 = { "B", "b" }, .whenFalse = LOGIC_SEND_EXIT,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "X1" }, { LOGIC_IMMEDIATE_IF_FALSE, "X0" }));
    begin();
    play("A:X1 B:X0 a:X1 b:X0");

    newTest("6 AND => change");
    addSingle(LOGIC_AND_CHANGE, "X");
    begin();
    play("A: B:X B: a:X b:");

    newTest("6b OR => change");
    addSingle(LOGIC_OR_CHANGE, "X");
    begin();
    play("A:X B: a: b:X b:");

    newTest("6c => change, with a variable that does not trigger");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND_CHANGE, .v2 = { "EN", "en", LOGIC_TRIGGER_NONE }, SEND(NOW("X")));
    begin();
    play("A: EN: en: a: EN: A:X");

    newTest("7 Direction, with AND then");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND_THEN, .v2 = { "B", "b" }, SEND(NOW("EAST")));
    ADD(.v1 = { "B", "b" }, .function = LOGIC_AND_THEN, .v2 = { "A", "a" }, SEND(NOW("WEST")));
    begin();
    play("A: B:EAST a: b: B: A:WEST b: B:EAST b: a:");

    newTest("7b AND then, one event for both");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND_THEN, .v2 = { "A", "b" }, SEND(NOW("X")));
    begin();
    play("A: b: A:X");

    newTest("8 Trigger None");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND, .v2 = { "EN", "en", LOGIC_TRIGGER_NONE }, SEND(NOW("X")));
    begin();
    play("A: EN: a: A:X en: a: A:");
}

static void addGate(void)
{
    ADD(.v1 = { "APP", "CLR" }, .whenFalse = LOGIC_SEND_EXIT, .delay = 3000,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "FLASH_ON" }, { LOGIC_DELAYED_IF_TRUE, "GATE_DN" },
             { LOGIC_IMMEDIATE_IF_FALSE, "GATE_UP" }));
    ADD(.v1 = { "APP", "CLR" }, .whenFalse = LOGIC_SEND_EXIT, .delay = 4, .units = LOGIC_SECONDS,
        SEND({ LOGIC_DELAYED_IF_FALSE, "FLASHOFF" }));
    ADD(.v1 = { "APP", "CLR", LOGIC_TRIGGER_MATCH }, .delay = 30, .units = LOGIC_SECONDS, .retrigger = 1,
        SEND({ LOGIC_DELAYED_IF_TRUE, "CLR" }));
}

static void tests9and10(void)
{
    for (int retrigger = 1; retrigger >= 0; retrigger--) {
        newTest(retrigger ? "9 Delay, retriggerable" : "9 Delay, not retriggerable");
        ADD(.v1 = { "A", "a", LOGIC_TRIGGER_MATCH }, .delay = 1000, .retrigger = retrigger, SEND(LATER("X")));
        begin();
        play(retrigger ? "A: 600: A: 1599: 1600:X@1600" : "A: 600: A: 999: 1600:X@1000");
        play("3000: A: 3500: a: 9000:");
    }

    newTest("10a Crossing gate, normal train");
    addGate();
    begin();
    play("APP:FLASH_ON 10000:GATE_DN@3000 CLR:GATE_UP 99000:FLASHOFF@14000");

    newTest("10b Crossing gate, train backs out");
    addGate();
    begin();
    play("APP:FLASH_ON 99000:GATE_DN@3000,CLR@30000,GATE_UP@30000,FLASHOFF@34000");

    newTest("10c Crossing gate, short approach");
    addGate();
    begin();
    play("APP:FLASH_ON 1000: CLR:GATE_UP 3000: APP:FLASH_ON 8000:GATE_DN@6000 CLR:GATE_UP 99000:FLASHOFF@12000");
}

static void tests11to18(void)
{
    newTest("11 Six-turnout route");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1"), NOW("T2"), NOW("T3"), NOW("T4")));
    ADD(SEND(NOW("T5"), NOW("T6")));
    begin();
    play("R:T1,T2,T3,T4,T5,T6 R: r: R:T1,T2,T3,T4,T5,T6");

    newTest("11b Route ending in null, a mistake");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(.function = LOGIC_NULL, SEND(NOW("T5"), NOW("T6")));
    begin();
    play("R:T1,T5,T6 r:T5,T6");

    newTest("12 Ladder");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_EVALUATE, SEND(NOW("a"), NOW("b")));
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_EVALUATE, SEND(NOW("c")));
    ADD(.v1 = { "S", "s" }, .whenTrue = LOGIC_SEND_EVALUATE, SEND(NOW("d")));
    begin();
    play("R:a,b,c S:d r: R:a,b,c");

    newTest("13 Track circuit");
    ADD(GROUP, .v1 = { "Bocc", "Bclr" }, SEND(NOW("STOP"), NOW("TX+0")));
    ADD(GROUP, .v1 = { .source = LOGIC_SOURCE_CIRCUIT_1 }, SEND(NOW("APPROACH"), NOW("TX+5")));
    ADD(.function = LOGIC_NULL, SEND(NOW("CLEAR"), NOW("TX+7")));
    begin();
    LogicEngine_setTrackCircuit(&engine, 0, eventId("RX"));
    play("RX+7:CLEAR,TX+7 RX+7: RX+0:APPROACH,TX+5 Bocc:STOP,TX RX+7: Bclr:CLEAR,TX+7");

    newTest("14 Loop");
    ADD(.v1 = { "P", "Q" }, SEND(NOW("Q")));
    ADD(.v1 = { "Q", "P" }, SEND(NOW("P")));
    begin();
    sentCount = 0;
    LogicEngine_event(&engine, eventId("P"));
    wait(1);
    checkThat("65 events sent", sentCount == 65);
    checkThat("the conditional is named", engine.chainStopped == 1);
    checkThat("nothing more to do", LogicEngine_idle(&engine));
    sentLength = 0;

    newTest("15 Three inputs");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND, .v2 = { "B", "b" });
    ADD(.v1 = { .source = LOGIC_SOURCE_CONDITIONAL, .number = 1 }, .function = LOGIC_AND, .v2 = { "C", "c" },
        SEND(NOW("ALL")));
    begin();
    sent[0] = 0;
    play("C: A: B:ALL b: B:ALL");

    newTest("16 Enable gate");
    ADD(GROUP, .v1 = { "ON", "off" }, .whenTrue = LOGIC_EVALUATE, .whenFalse = LOGIC_EXIT);
    addMast(LOGIC_TRIGGER_CHANGE);
    begin();
    play("Bocc: ON:RED off: Bclr: ON:GRN");

    newTest("17 Turnout request");
    ADD(.v1 = { "REQ", 0, LOGIC_TRIGGER_MATCH }, .function = LOGIC_AND, .v2 = { "CLEAR", "OCC", LOGIC_TRIGGER_NONE },
        .whenFalse = LOGIC_SEND_EXIT, SEND({ LOGIC_IMMEDIATE_IF_TRUE, "THROW" }, { LOGIC_IMMEDIATE_IF_FALSE, "DENY" }));
    begin();
    play("CLEAR: REQ:THROW REQ:THROW OCC: REQ:DENY REQ:DENY CLEAR: REQ:THROW");

    newTest("18 A delay lost to a takeover");
    ADD(GROUP, .v1 = { "Bocc", "Bclr" }, SEND(NOW("RED")));
    ADD(.function = LOGIC_NULL, .delay = 2000, SEND(LATER("GRN")));
    begin();
    play("Bclr: 1000: Bocc:RED 5000: Bclr: 9000:GRN@7000");
}

static void test19(void)
{
    static const struct { const char *name, *first, *second; bool repeat; const char *sent; } cases[] = {
        { "19 Startup 1, nothing moved",    "Bclr", "Cocc", false, "" },
        { "19 Startup 2, nothing moved",    "Bclr", "Cocc", true,  "YEL" },
        { "19 Startup 1, a train moved",    "Bocc", "Cclr", false, "RED" },
        { "19 Startup 2, a train moved",    "Bocc", "Cclr", true,  "RED" },
    };
    for (unsigned c = 0; c < sizeof cases / sizeof *cases; c++) {
        newTest(cases[c].name);
        addMast(LOGIC_TRIGGER_CHANGE);
        begin();
        play("Bclr:GRN Cocc:YEL");
        powerCut();
        LogicEngine_ask(&engine);
        answer(cases[c].first);
        answer(cases[c].second);
        start(cases[c].repeat);
        check("start", cases[c].sent);
    }

    newTest("19 Startup, new node, no answers");
    addMast(LOGIC_TRIGGER_CHANGE);
    load();
    LogicEngine_ask(&engine);
    start(true);
    check("start", "");
}

static void test20(void)
{
    newTest("20 Rate limit, loop through a delay");
    ADD(.v1 = { "P", "p", LOGIC_TRIGGER_MATCH }, .delay = 10, SEND(LATER("P")));
    begin();
    sentCount = 0;
    LogicEngine_event(&engine, eventId("P"));
    for (uint32_t t = 0; t <= 4000; t += 5) wait(t);
    checkThat("50 events sent, then no more", sentCount == 50);
    checkThat("the conditional is named", engine.ratePaused == 1);
    sentLength = 0;
    sent[0] = 0;
    play("P: 5000: 5600: P: 5700:P@5610,P@5620,P@5630,P@5640,P@5650,P@5660,P@5670,P@5680,P@5690,P@5700");

    newTest("20 Rate limit, loop through another node");
    ADD(.v1 = { "IN", "off", LOGIC_TRIGGER_MATCH }, SEND(NOW("OUT")));
    ADD(.v1 = { "A", "a" }, SEND(NOW("X")));
    begin();
    sentCount = 0;
    for (uint32_t t = 0; t < 900; t += 5) {
        LogicEngine_event(&engine, eventId("IN"));
        wait(t);
    }
    checkThat("50 events sent in the first second", sentCount == 50);
    sentLength = 0;
    sent[0] = 0;
    play("A:X 5200: IN: 5300: IN:OUT");
}

static void testRateWindow(void)
{
    newTest("20 The second starts at the first send");
    ADD(.v1 = { "IN", "off", LOGIC_TRIGGER_MATCH }, SEND(NOW("OUT")));
    begin();
    wait(900);
    sentCount = 0;
    for (uint32_t t = 900; t < 1900; t += 10) {
        wait(t);
        LogicEngine_event(&engine, eventId("IN"));
    }
    wait(1899);
    checkThat("50 events sent", sentCount == 50);
    sentLength = 0;
    sent[0] = 0;
}

static void test23(void)
{
    newTest("23 Editing one while another's delay runs");
    ADD(.v1 = { "A", "a" }, .delay = 2000, SEND(LATER("X")));
    ADD(.v1 = { "B", "b" }, SEND(NOW("Y")));
    ADD(.v1 = { "C", "c" }, .delay = 2000, SEND(LATER("Z")));
    begin();
    play("A: B:Y C: 1000:");

    stored[0][0] = 'n';                                             /* only the description */
    checkThat("a new description changes nothing", !LogicEngine_loadConditional(&engine, 0, stored[0]));
    store(1, SETTINGS(.v1 = { "B", "b" }, SEND(NOW("YY"))));
    checkThat("the edited one is taken", LogicEngine_loadConditional(&engine, 1, stored[1]));
    store(2, SETTINGS(.v1 = { "C", "c" }, .delay = 2000, SEND(LATER("ZZ"))));
    LogicEngine_loadConditional(&engine, 2, stored[2]);
    play("3000:X@2000 A: B:YY C: 9000:ZZ@5000");

    newTest("23 Editing the first of a chain");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(.delay = 1000, SEND(NOW("T5"), LATER("T6")));
    begin();
    play("R:T1,T5 500:");
    store(0, SETTINGS(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T2"))));
    LogicEngine_loadConditional(&engine, 0, stored[0]);
    play("5000: R:T2,T5 9000:T6@6000");
}

/* ------------------------------------------------------------- the details */

static void testSettings(void)
{
    newTest("An erased chip");
    used = 4;
    memset(stored, 0xFF, sizeof stored);
    begin();
    LogicEngine_event(&engine, UINT64_MAX);
    wait(1);
    check("event FF FF", "");
    checkThat("Blocked", LogicEngine_status(&engine, 0).value == LOGIC_NONE);

    newTest("Settings that do not exist read as the default");
    ADD(.function = 200, .v1 = { "A", "a", 77, 20, 99 }, .v2 = { "B", "b", 3, 9 }, .whenTrue = 9, .whenFalse = 9,
        .delay = 60001, .units = 8, SEND({ 7, "no" }, LATER("X")));
    begin();
    play("A: B:X");

    newTest("Delay units");
    ADD(.v1 = { "A", "a" }, .delay = 60000, .units = LOGIC_MINUTES, SEND(LATER("X")));
    ADD(.v1 = { "B", "b" }, .delay = 2, .units = LOGIC_MINUTES, SEND(LATER("Y")));
    begin();
    play("A: B: 119999: 3599999999:Y@120000 3600000000:X@3600000000");

    newTest("Blank events");
    ADD(.v1 = { 0, 0, LOGIC_TRIGGER_MATCH }, SEND(NOW("X")));
    ADD(.v1 = { "A", "a" }, SEND(NOW(0), NOW("Y")));
    begin();
    LogicEngine_event(&engine, 0);
    wait(1);
    check("event 0", "");
    play("A:Y");

    newTest("The same event for true and false");
    ADD(.v1 = { "A", "A" }, SEND(NOW("X")));
    begin();
    play("A:X A:");

    newTest("Variables the function ignores");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_V2_ONLY, .v2 = { "B", "b" }, SEND(NOW("X")));
    begin();
    play("A: B:X a: B:");
    checkThat("V1 stays unknown", LogicEngine_status(&engine, 0).variable1 == LOGIC_NONE);
}

static void testGroups(void)
{
    newTest("Blocked inside a group");
    ADD(GROUP, .v1 = { "Bocc", "Bclr" }, SEND(NOW("RED")));
    ADD(.group = LOGIC_GROUP_BLOCKED, .v1 = { "Cocc", "Cclr" }, SEND(NOW("YEL")));
    ADD(.function = LOGIC_NULL, SEND(NOW("GRN")));
    begin();
    play("Cocc: Bocc:RED Bclr:GRN");

    newTest("A group from 64 into 65, and one with no Last");
    for (int i = 0; i < 63; i++) ADD(.group = LOGIC_GROUP_BLOCKED);
    addMast(LOGIC_TRIGGER_CHANGE);
    while (used < 126) ADD(.group = LOGIC_GROUP_BLOCKED);
    ADD(GROUP, .v1 = { "A", "a" }, SEND(NOW("X")));
    ADD(GROUP, .function = LOGIC_NULL, SEND(NOW("Y")));
    begin();
    play("Bclr:GRN Cocc:YEL Bocc:RED A:X a:Y");

    newTest("A chain's delays end with the first one's value");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(.delay = 1000, SEND(NOW("T5"), LATER("T6")));
    begin();
    play("R:T1,T5 500: r: 2000: R:T1,T5 9000:T6@3000");

    newTest("A chain to the end of the group takes it over");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(.v1 = { "S", "s" }, .whenTrue = LOGIC_SEND_NEXT, .whenFalse = LOGIC_SEND_EXIT, SEND(NOW("T5")));
    begin();
    play("R:T1,T5 s: S: s: r:T5 S:T5");

    newTest("A delay from => change is not cancelled");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND_CHANGE, .v2 = { "B", "b" }, .delay = 1000, SEND(LATER("X")));
    begin();
    play("A: B: 500: other: 9000:X@1000");

    newTest("Send then Evaluate Next when false");
    ADD(GROUP, .v1 = { "A", "a" }, .whenFalse = LOGIC_SEND_EVALUATE,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "X1" }, { LOGIC_IMMEDIATE_IF_FALSE, "X0" }));
    ADD(.function = LOGIC_NULL, SEND(NOW("Y")));
    begin();
    play("a:X0,Y A:X1 a:X0,Y a:");
}

static void testSources(void)
{
    newTest("Lines, clock times and Started");
    ADD(.v1 = { .source = LOGIC_SOURCE_LINE, .number = 3 }, .whenFalse = LOGIC_SEND_EXIT,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "L1" }, { LOGIC_IMMEDIATE_IF_FALSE, "L0" }));
    ADD(.v1 = { .source = LOGIC_SOURCE_CLOCK_TIME, .number = 8 }, SEND(NOW("NIGHT")));
    ADD(.v1 = { .source = LOGIC_SOURCE_STARTED }, SEND(NOW("HELLO")));
    load();
    LogicEngine_input(&engine, LOGIC_SOURCE_LINE, 3, true);
    LogicEngine_input(&engine, LOGIC_SOURCE_CLOCK_TIME, 8, false);
    LogicEngine_run(&engine, now, 10000);
    check("before startup", "");
    start(false);
    check("startup", "L1,HELLO");
    LogicEngine_input(&engine, LOGIC_SOURCE_LINE, 3, false);
    LogicEngine_input(&engine, LOGIC_SOURCE_LINE, 4, true);
    LogicEngine_input(&engine, LOGIC_SOURCE_LINE, 17, true);
    LogicEngine_input(&engine, LOGIC_SOURCE_CLOCK_TIME, 8, true);
    LogicEngine_run(&engine, now, 10000);
    check("inputs", "L0,NIGHT");
    powerCut();
    start(false);
    check("second startup", "HELLO");

    newTest("A new conditional takes the state of its source");
    ADD(.group = LOGIC_GROUP_BLOCKED);
    ADD(.v1 = { "A", "a" });
    begin();
    LogicEngine_setTrackCircuit(&engine, 1, eventId("RX"));
    play("A: RX+3:");
    store(0, SETTINGS(.v1 = { .source = LOGIC_SOURCE_CONDITIONAL, .number = 2 }, .function = LOGIC_AND,
                      .v2 = { .source = LOGIC_SOURCE_CIRCUIT_1 + 1, .speed = 3 }, SEND(NOW("X"))));
    LogicEngine_loadConditional(&engine, 0, stored[0]);
    checkThat("its value is true", LogicEngine_status(&engine, 0).value == LOGIC_TRUE);
    play("other: RX+3:X RX+3:");

    newTest("Track circuits by Number");
    circuits = 64;
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 40, .speed = 5 }, SEND(NOW("C40")));
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 1 }, .function = LOGIC_AND,
        .v2 = { .source = LOGIC_SOURCE_CIRCUIT_1 }, SEND(NOW("C1")));
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 64, .speed = 7 }, SEND(NOW("C64")));
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 65 }, .function = LOGIC_OR,
        .v2 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 0 }, SEND(NOW("NEVER")));
    begin();
    checkThat("circuit 64 is there", LogicEngine_setTrackCircuit(&engine, 63, eventId("RZ")));
    checkThat("circuit 65 is not", !LogicEngine_setTrackCircuit(&engine, 64, eventId("RY")));
    LogicEngine_setTrackCircuit(&engine, 39, eventId("RX"));
    LogicEngine_setTrackCircuit(&engine, 0, eventId("RA"));
    play("RX+5:C40 RX+5: RA+0:C1 RZ+7:C64 RY+0: RX+0: RX+5:C40");
    powerCut();
    start(false);
    check("start", "");
    checkThat("circuit 40 is remembered", LogicEngine_status(&engine, 0).variable1 == LOGIC_TRUE);
    checkThat("circuit 64 is remembered", LogicEngine_status(&engine, 2).variable1 == LOGIC_TRUE);
    play("RZ+6: RZ+7:C64");

    newTest("With 8 track circuits, Number 9 is none");
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 9 }, .function = LOGIC_OR,
        .v2 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 8, .speed = 2 }, SEND(NOW("X")));
    begin();
    checkThat("circuit 9 is not there", !LogicEngine_setTrackCircuit(&engine, 8, eventId("RY")));
    LogicEngine_setTrackCircuit(&engine, 7, eventId("RX"));
    play("RY+0: RX+2:X RX+3:");
    powerCut();
    start(false);
    check("start", "");

    newTest("A new conditional takes the state of a circuit by Number");
    circuits = 64;
    ADD(.group = LOGIC_GROUP_BLOCKED);
    begin();
    LogicEngine_setTrackCircuit(&engine, 49, eventId("RX"));
    play("RX+3:");
    store(0, SETTINGS(.v1 = { .source = LOGIC_SOURCE_CIRCUIT, .number = 50, .speed = 3 }, SEND(NOW("X"))));
    LogicEngine_loadConditional(&engine, 0, stored[0]);
    checkThat("its value is true", LogicEngine_status(&engine, 0).value == LOGIC_TRUE);
    play("RX+3:X RX+4: RX+3:X");

    newTest("Others see an edited conditional go false");
    ADD(.v1 = { "A", "a" });
    ADD(.v1 = { .source = LOGIC_SOURCE_CONDITIONAL, .number = 1 }, .whenFalse = LOGIC_SEND_EXIT,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "X1" }, { LOGIC_IMMEDIATE_IF_FALSE, "X0" }));
    begin();
    play("A:X1");
    store(0, SETTINGS(.v1 = { "B", "b" }));
    LogicEngine_loadConditional(&engine, 0, stored[0]);
    wait(1);
    check("edit", "X0");
    play("A: B:X1");

    newTest("A loop of conditionals that watch each other");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_XOR, .v2 = { .source = LOGIC_SOURCE_CONDITIONAL, .number = 1 });
    begin();
    LogicEngine_event(&engine, eventId("A"));
    wait(1);
    checkThat("it stops, and is named", LogicEngine_idle(&engine) && engine.chainStopped == 1);
}

static void testStartup(void)
{
    newTest("Events while asking are handled, answers afterwards are not");
    addMast(LOGIC_TRIGGER_CHANGE);
    load();
    LogicEngine_answer(&engine, eventId("Bocc"));                   /* too early */
    LogicEngine_ask(&engine);
    play("Cocc:YEL");
    answer("Bclr");
    start(false);
    check("start", "");
    answer("Bocc");
    play("Bclr: Bocc:RED");

    newTest("Startup 2 does not repeat what was sent while asking");
    addMast(LOGIC_TRIGGER_CHANGE);
    ADD(.v1 = { "A", "a" }, SEND(NOW("X")));
    begin();
    play("Bclr:GRN A:X");
    powerCut();
    LogicEngine_ask(&engine);
    play("Bocc:RED");
    start(true);
    check("start", "X");

    newTest("On Matching Event and None at startup");
    ADD(.v1 = { "REQ", 0, LOGIC_TRIGGER_MATCH }, .function = LOGIC_AND, .v2 = { "CLEAR", "OCC", LOGIC_TRIGGER_NONE },
        .whenFalse = LOGIC_SEND_EXIT, SEND({ LOGIC_IMMEDIATE_IF_TRUE, "THROW" }, { LOGIC_IMMEDIATE_IF_FALSE, "DENY" }));
    begin();
    play("CLEAR: REQ:THROW");
    powerCut();
    LogicEngine_ask(&engine);
    answer("REQ");
    answer("OCC");
    start(false);
    check("start", "");

    newTest("AND then across a power cut");
    ADD(GROUP, .v1 = { "A", "a" }, .function = LOGIC_AND_THEN, .v2 = { "B", "b" }, SEND(NOW("EAST")));
    ADD(.v1 = { "C", "c" }, SEND(NOW("X")));
    begin();
    play("A: B:EAST C:");
    powerCut();
    start(false);
    checkThat("still true", LogicEngine_status(&engine, 0).value == LOGIC_TRUE);
    play("c: C: b: c: C:X B:EAST");
    newTest("AND then across a power cut, wrong order");
    ADD(GROUP, .v1 = { "A", "a" }, .function = LOGIC_AND_THEN, .v2 = { "B", "b" }, SEND(NOW("EAST")));
    ADD(.v1 = { "C", "c" }, SEND(NOW("X")));
    begin();
    play("B: A:");
    powerCut();
    start(false);
    checkThat("still false", LogicEngine_status(&engine, 0).value == LOGIC_FALSE);
    play("C:X");

    newTest("AND then Started, again at each startup");
    ADD(.v1 = { "A", "a" }, .function = LOGIC_AND_THEN, .v2 = { .source = LOGIC_SOURCE_STARTED }, SEND(NOW("X")));
    begin();
    play("A:");
    powerCut();
    start(true);
    check("second startup", "X");
    powerCut();
    start(true);
    check("third startup", "X");

    newTest("A chain's outcomes across a power cut");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(GROUP, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T5")));
    ADD(SEND(NOW("T9")));
    begin();
    play("R:T1,T5,T9");
    powerCut();
    start(true);
    check("repeat", "T1,T5,T9");
    play("R: r: R:T1,T5,T9");

    newTest("A chained conditional's own outcome across a power cut");
    ADD(GROUP, .v1 = { "R", "r" }, .whenTrue = LOGIC_SEND_NEXT, SEND(NOW("T1")));
    ADD(.v1 = { .source = LOGIC_SOURCE_STARTED }, .whenTrue = LOGIC_SEND_EVALUATE, SEND(NOW("T5")));
    load();
    play("R:T1,T5");
    start(false);
    check("startup", "");
    powerCut();
    start(false);
    check("second startup", "T5");

    newTest("Track circuits across a power cut");
    ADD(.v1 = { .source = LOGIC_SOURCE_CIRCUIT_1 + 7, .speed = 2 }, SEND(NOW("SLOW")));
    begin();
    LogicEngine_setTrackCircuit(&engine, 7, eventId("RX"));
    play("RX+2:SLOW");
    powerCut();
    start(false);
    check("start", "");
    checkThat("still true", LogicEngine_status(&engine, 0).variable1 == LOGIC_TRUE);
    play("RX+2: RX+4: RX+2:SLOW");
}

static void testQueues(void)
{
    newTest("No room on the bus");
    ADD(.v1 = { "IN", "x", LOGIC_TRIGGER_MATCH }, SEND(NOW("A"), NOW("B"), NOW("C"), NOW("D")));
    begin();
    busHasRoom = false;
    for (int i = 0; i < 2; i++) LogicEngine_event(&engine, eventId("IN"));
    wait(1);
    check("busy bus", "");
    busHasRoom = true;
    wait(2);
    check("room again", "A,B,C,D,A,B,C,D");
    busHasRoom = false;
    for (int i = 0; i < 33; i++) LogicEngine_event(&engine, eventId("IN"));
    wait(3);
    checkThat("four events too many", engine.eventsLost == 4);
    busHasRoom = true;
    sentCount = 0;
    wait(4);
    checkThat("the other 128 go out", sentCount == LOGIC_OUTGOING_SIZE);
    sentLength = 0;
    sent[0] = 0;

    newTest("Too many events at once");
    ADD(.v1 = { "A", "a" }, SEND(NOW("X")));
    begin();
    for (int i = 0; i < LOGIC_QUEUE_SIZE + 3; i++) LogicEngine_event(&engine, eventId("A"));
    checkThat("three are lost and counted", engine.eventsLost == 3);
    LogicEngine_run(&engine, now, 10);
    checkThat("it stops after ten; its own X came back", engine.queueCount == LOGIC_QUEUE_SIZE - 10 + 1);
    wait(1);
    check("all handled", "X");

    newTest("Delays keep their time when there is too much to do");
    ADD(.v1 = { "A", "a", LOGIC_TRIGGER_MATCH }, .delay = 100, SEND(LATER("A")));
    begin();
    play("A:");
    showTimes = true;
    for (int i = 0; i < 12; i++) LogicEngine_run(&engine, 450, 1);
    check("A, one step at a time", "A@100,A@200,A@300,A@400");

    newTest("millis() wraps around");
    ADD(.v1 = { "A", "a" }, .delay = 1000, SEND(LATER("X")));
    now = UINT32_MAX - 400;
    begin();
    LogicEngine_event(&engine, eventId("A"));
    LogicEngine_run(&engine, now, 10);
    checkThat("the delay left", LogicEngine_status(&engine, 0).delayLeftMs == 1000);
    wait(500);
    check("99 ms early", "");
    checkThat("the delay left", LogicEngine_status(&engine, 0).delayLeftMs == 99);
    showTimes = false;
    wait(599);
    check("on time", "X");
}

static void testForTheNode(void)
{
    newTest("Which variables a function uses");
    static const uint8_t uses[] = { 3, 3, 3, 3, 3, 3, 1, 2, 0 };    /* 1: V1, 2: V2 */
    for (uint8_t f = LOGIC_AND; f <= LOGIC_NULL; f++)
        for (int v = 0; v < 2; v++)
            checkThat("uses", LogicEngine_usesVariable(&(LogicConditional){ .function = f }, v) == (uses[f] >> v & 1));

    newTest("Actions that stand");
    ADD(GROUP, .v1 = { "A", "a" }, .whenFalse = LOGIC_SEND_EVALUATE, .delay = 100,
        SEND({ LOGIC_IMMEDIATE_IF_TRUE, "X" }, { LOGIC_DELAYED_IF_TRUE, "Y" }, { LOGIC_IMMEDIATE_IF_FALSE, "Z" },
             { LOGIC_DONT_SEND, "W" }));
    ADD(.v1 = { "B", "b" }, SEND(NOW("V")));
    begin();
    #define STANDING(a1, a2, a3, b1)                                                                          \
        checkThat("standing", LogicEngine_actionStands(&engine, 0, 0) == a1 && LogicEngine_actionStands(&engine, 0, 1) == a2 \
                                  && LogicEngine_actionStands(&engine, 0, 2) == a3 && !LogicEngine_actionStands(&engine, 0, 3) \
                                  && LogicEngine_actionStands(&engine, 1, 0) == b1)
    STANDING(false, false, false, false);
    play("a:Z B:V");
    STANDING(false, false, true, true);
    play("A:X");                        /* it exits, so the second one's outcome ends */
    STANDING(true, false, false, false);
    play("100:Y@100");                  /* a delayed action counts once it has gone out */
    STANDING(true, true, false, false);
    checkThat("out of range", !LogicEngine_actionStands(&engine, 2, 0) && !LogicEngine_actionStands(&engine, 0, 4));

    newTest("Whether a run did anything");
    ADD(.v1 = { "A", "a" }, .delay = 100, SEND(LATER("X")));
    begin();
    checkThat("nothing to do", !LogicEngine_run(&engine, 1, 10));
    LogicEngine_event(&engine, eventId("A"));
    checkThat("no work allowed", !LogicEngine_run(&engine, 1, 0));
    checkThat("an event", LogicEngine_run(&engine, 1, 10));
    checkThat("the delay runs", !LogicEngine_run(&engine, 50, 10));
    checkThat("the delay ends", LogicEngine_run(&engine, 101, 10));
    check("the delay", "X");
}

int main(void)
{
    tests1to8();
    tests9and10();
    tests11to18();
    test19();
    test20();
    testRateWindow();
    test23();
    testSettings();
    testGroups();
    testSources();
    testStartup();
    testQueues();
    testForTheNode();

    printNumber((unsigned long)checks);
    print(" checks, ");
    printNumber((unsigned long)failures);
    print(" failed. The engine uses ");
    printNumber((unsigned long)sizeof engine);
    print(" bytes of memory.\n");
    return failures != 0;
}
