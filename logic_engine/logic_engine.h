/*
 * logic_engine.h -- the conditionals of the LCC Logic node. logic_node_spec.md says what they do;
 * the section numbers here and in logic_engine.c refer to it.
 *
 * Plain C with no Arduino or LCC includes, so it can be tested without a board (see test/). It uses
 * no heap and never waits. Call everything from one core and never from an interrupt: events are
 * queued by LogicEngine_event() and handled in LogicEngine_run().
 *
 * Order of calls:
 *   LogicEngine_init()
 *   LogicEngine_loadConditional() for each one, LogicEngine_setTrackCircuit() for each circuit in use
 *   LogicEngine_restoreStates(), if there are saved states
 *   LogicEngine_input() for each line and clock time in use
 *   LogicEngine_ask(), then LogicEngine_answer() for each answer, unless At Startup is "Remember only"
 *   LogicEngine_start()
 * LogicEngine_run() is called from loop() all along, also before LogicEngine_start().
 */
#ifndef LOGIC_ENGINE_H
#define LOGIC_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef LOGIC_MAX_CONDITIONALS
#define LOGIC_MAX_CONDITIONALS 128      /* at most 128: the saved states have room for no more */
#endif
#ifndef LOGIC_QUEUE_SIZE
#define LOGIC_QUEUE_SIZE 512            /* events waiting to be handled */
#endif
#ifndef LOGIC_OUTGOING_SIZE
#define LOGIC_OUTGOING_SIZE 128         /* events waiting for room on the bus */
#endif

#define LOGIC_MAX_TRACK_CIRCUITS 64     /* received; a node has 32, or 64 on a 64 KB chip (5.3) */
#define LOGIC_LINES 16
#define LOGIC_CLOCK_TIMES 8

#define LOGIC_CHAIN_LIMIT 64            /* events returned from one starting event (4.9) */
#define LOGIC_RATE_LIMIT 50             /* sends by one conditional in one second (4.9) */
#define LOGIC_RATE_PAUSE_MS 5000

#define LOGIC_CONDITIONAL_BYTES 116     /* one conditional in the settings (7.2) */
/* The states in one saved record (8.3): 128 bytes with 32 track circuits, 160 with 64. */
#define LOGIC_STATES_BYTES(circuits) (96 + (circuits))
#define LOGIC_MAX_STATES_BYTES LOGIC_STATES_BYTES(LOGIC_MAX_TRACK_CIRCUITS)

/* Values of the settings, as stored (4.1, 5.1). */
enum { LOGIC_GROUP_BLOCKED, LOGIC_GROUP_GROUP, LOGIC_GROUP_LAST };
enum { LOGIC_TRIGGER_CHANGE, LOGIC_TRIGGER_MATCH, LOGIC_TRIGGER_NONE };
enum {
    LOGIC_SOURCE_EVENTS = 0,
    LOGIC_SOURCE_CIRCUIT_1 = 1,         /* to 8 */
    LOGIC_SOURCE_LINE = 32,
    LOGIC_SOURCE_CONDITIONAL,
    LOGIC_SOURCE_CLOCK_TIME,
    LOGIC_SOURCE_STARTED,
    LOGIC_SOURCE_CIRCUIT                /* the track circuit that Number says, from 1 */
};
enum {
    LOGIC_AND, LOGIC_OR, LOGIC_XOR, LOGIC_AND_CHANGE, LOGIC_OR_CHANGE, LOGIC_AND_THEN,
    LOGIC_V1_ONLY, LOGIC_V2_ONLY, LOGIC_NULL
};
enum { LOGIC_SEND_EXIT, LOGIC_SEND_EVALUATE, LOGIC_EXIT, LOGIC_EVALUATE, LOGIC_SEND_NEXT };
enum { LOGIC_MILLISECONDS, LOGIC_SECONDS, LOGIC_MINUTES };
enum {
    LOGIC_DONT_SEND, LOGIC_IMMEDIATELY, LOGIC_AFTER_DELAY, LOGIC_IMMEDIATE_IF_TRUE,
    LOGIC_IMMEDIATE_IF_FALSE, LOGIC_DELAYED_IF_TRUE, LOGIC_DELAYED_IF_FALSE
};

/* A state as the live status page shows it (7.4). */
enum { LOGIC_FALSE, LOGIC_TRUE, LOGIC_NONE };

/* One conditional's settings, decoded. */
typedef struct {
    uint64_t trueEvent, falseEvent;
    uint8_t trigger, source, speed, number;
} LogicVariable;

typedef struct {
    uint64_t event;
    uint8_t send;
} LogicAction;

typedef struct {
    LogicVariable variable[2];
    LogicAction action[4];
    uint32_t delayMs;
    uint8_t group, function, whenTrue, whenFalse;
    bool retriggerable;
} LogicConditional;

/* What the engine remembers about one conditional. */
typedef struct {
    uint64_t delayDue, rateStart, pausedUntil;
    bool on[2];                         /* the variables */
    bool seen[2];                       /* false: never reported, so the next report is a change */
    bool value;                         /* for a "=> change" function, the AND or OR by itself */
    uint8_t outcome;                    /* the outcome that stands, or LOGIC_NONE (4.5) */
    uint8_t outcomeOwner;               /* whose value it depends on: itself, or a chain's first */
    bool delayRunning, delayOutcome;
    uint8_t delayOwner;
    uint8_t sends;                      /* in the second that began at rateStart */
    bool watched;                       /* another conditional uses this one's value */
    bool startTrigger;                  /* to evaluate when startup is done */
    bool hasSent;                       /* since power-up, so startup does not repeat it */
    uint8_t trigger;                    /* these two: only while one event is handled */
    bool valueChanged;
} LogicState;

/* Something to handle: an event, or a change of one of the other sources. */
typedef struct {
    uint64_t event;
    uint8_t source, number;
    bool on;
    bool quiet;                         /* until startup is done, only updates the variables (6) */
    uint8_t chain;                      /* how many returned events led to this one */
} LogicItem;

typedef enum {
    LOGIC_STARTING, LOGIC_ASKING, LOGIC_EVALUATING, LOGIC_REPEATING, LOGIC_RUNNING
} LogicPhase;

/* Puts an event on the bus. Returns false when there is no room; the engine then tries again. */
typedef bool (*LogicSendEvent)(void *context, uint64_t event);

typedef struct {
    /* For the node to read. */
    LogicPhase phase;
    bool statesChanged;                 /* something to save; the node sets it false again */
    uint64_t lastEvent;
    uint16_t eventsLost;                /* a queue was full */
    uint8_t chainStopped;               /* the last conditional stopped by the chain limit, 0 = none */
    uint8_t ratePaused;                 /* the last conditional paused by the rate limit, 0 = none */

    /* The engine's own. */
    uint8_t count;
    uint8_t circuits;                   /* received track circuits */
    bool repeat;
    LogicSendEvent sendEvent;
    void *context;
    uint64_t time;                      /* when the event being handled happens */
    uint64_t clock;                     /* the last time given to LogicEngine_run() */
    bool behind;                        /* the last LogicEngine_run() left something to do */
    uint32_t lastNow;
    uint64_t link[LOGIC_MAX_TRACK_CIRCUITS];
    uint8_t speed[LOGIC_MAX_TRACK_CIRCUITS];
    uint16_t linesOn;
    uint8_t clockTimesOn;
    LogicConditional conditional[LOGIC_MAX_CONDITIONALS];
    LogicState state[LOGIC_MAX_CONDITIONALS];
    LogicItem queue[LOGIC_QUEUE_SIZE];
    uint16_t queueFirst, queueCount;
    uint64_t outgoing[LOGIC_OUTGOING_SIZE];
    uint16_t outgoingFirst, outgoingCount;
} LogicEngine;

/* One conditional for the live status page. The first four are LOGIC_FALSE, LOGIC_TRUE or LOGIC_NONE. */
typedef struct {
    uint8_t variable1, variable2, value, outcome;
    uint32_t delayLeftMs;
} LogicStatus;

/* Clears everything. All conditionals are Blocked until they are loaded. count conditionals and circuits received
 * track circuits, at most LOGIC_MAX_CONDITIONALS and LOGIC_MAX_TRACK_CIRCUITS. */
void LogicEngine_init(LogicEngine *engine, uint8_t count, uint8_t circuits, LogicSendEvent sendEvent, void *context);

/*
 * Takes one conditional's settings as they are stored. index counts from 0. Safe at any time: if
 * nothing changed it does nothing and returns false; otherwise only this conditional's states and
 * delay are lost.
 */
bool LogicEngine_loadConditional(LogicEngine *engine, uint8_t index, const uint8_t bytes[LOGIC_CONDITIONAL_BYTES]);

/* Sets a received track circuit's Link, the sending circuit's Stop event. index counts from 0. */
bool LogicEngine_setTrackCircuit(LogicEngine *engine, uint8_t index, uint64_t link);

/*
 * The states, for the saved record: LOGIC_STATES_BYTES(circuits) bytes. Save only when LogicEngine_idle(), or a
 * change that is still on its way from one conditional to another would be missing. Restore only before
 * LogicEngine_start().
 */
void LogicEngine_saveStates(const LogicEngine *engine, uint8_t *bytes);
void LogicEngine_restoreStates(LogicEngine *engine, const uint8_t *bytes);
bool LogicEngine_idle(const LogicEngine *engine);

/* Startup (6). Answers are ignored before LogicEngine_ask() and after LogicEngine_start(). */
void LogicEngine_ask(LogicEngine *engine);
void LogicEngine_answer(LogicEngine *engine, uint64_t event);
void LogicEngine_start(LogicEngine *engine, bool repeat);

/* An event from the bus. */
void LogicEngine_event(LogicEngine *engine, uint64_t event);

/*
 * A line (source LOGIC_SOURCE_LINE) or a clock time (LOGIC_SOURCE_CLOCK_TIME) is now on or off.
 * number counts from 1. Call it for each one in use before LogicEngine_start(), then on every change.
 */
void LogicEngine_input(LogicEngine *engine, uint8_t source, uint8_t number, bool on);

/*
 * Does the waiting work, at most "most" events and delays. now is millis(); it may wrap around.
 * Returns whether it did any, so whether a state may have changed.
 */
bool LogicEngine_run(LogicEngine *engine, uint32_t now, uint16_t most);

LogicStatus LogicEngine_status(const LogicEngine *engine, uint8_t index);

/* For the node's lists of events. Whether the function uses variable v, 0 or 1 (4.2). */
bool LogicEngine_usesVariable(const LogicConditional *conditional, int v);

/* Whether action a, 0 to 3, was sent for the outcome that stands now (4.5, 6). */
bool LogicEngine_actionStands(const LogicEngine *engine, uint8_t index, uint8_t a);

#ifdef __cplusplus
}
#endif

#endif
