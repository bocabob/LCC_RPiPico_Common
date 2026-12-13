/*
 * replay.c -- runs the engine on the cases compare_random.py makes, one command per line:
 *
 *   N <count>             a new engine with this many conditionals
 *   C <index> <232 hex>   loads a conditional from its 116 stored bytes
 *   T <index> <16 hex>    a track circuit's link
 *   P                     a power cut: saves the states and starts a new engine from them
 *   A                     asks the layout
 *   R <16 hex>            an answer
 *   S <0 or 1>            starts; 1 repeats the standing outcomes
 *   E <16 hex>            an event from the bus
 *   L <number> <0 or 1>   a line
 *   W <ms>                waits until this time
 *
 * After each S, E, L and W it prints one line: the events sent, each as number@time.
 */
#include "../logic_engine.h"

#include <string.h>

int putchar(int c);
int getchar(void);

static LogicEngine engine;
static uint8_t stored[LOGIC_MAX_CONDITIONALS][LOGIC_CONDITIONAL_BYTES];
static uint64_t link[LOGIC_MAX_TRACK_CIRCUITS];
static uint8_t count;
static uint32_t now;
static uint64_t started;                /* the engine's time when now was 0 */

static void printNumber(uint64_t number)
{
    if (number > 9) printNumber(number / 10);
    putchar((int)('0' + number % 10));
}

static bool sendToBus(void *context, uint64_t event)
{
    (void)context;
    printNumber(event);
    putchar('@');
    printNumber(engine.time - started);
    putchar(' ');
    return true;
}

static uint64_t readNumber(unsigned base)
{
    uint64_t number = 0;
    int c = getchar();
    while (c == ' ') c = getchar();
    for (; c > ' '; c = getchar()) number = number * base + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    return number;
}

static uint8_t readHexByte(void)
{
    int value = 0;
    for (int i = 0; i < 2; i++) {
        const int c = getchar();
        value = value * 16 + (c <= '9' ? c - '0' : c - 'a' + 10);
    }
    return (uint8_t)value;
}

/* A little at a time, as a node would. */
static void runAll(void)
{
    do LogicEngine_run(&engine, now, 50); while (engine.behind);
}

static void load(void)
{
    LogicEngine_init(&engine, count, LOGIC_MAX_TRACK_CIRCUITS, sendToBus, 0);
    for (uint8_t i = 0; i < count; i++) LogicEngine_loadConditional(&engine, i, stored[i]);
    for (uint8_t c = 0; c < LOGIC_MAX_TRACK_CIRCUITS; c++) LogicEngine_setTrackCircuit(&engine, c, link[c]);
    LogicEngine_run(&engine, now, 0);
    started = engine.clock - now;
}

int main(void)
{
    uint8_t states[LOGIC_MAX_STATES_BYTES];
    for (int command = getchar(); command > 0; command = getchar()) {
        switch (command) {
        case 'N':
            count = (uint8_t)readNumber(10);
            now = 0;
            memset(stored, 0, sizeof stored);
            memset(link, 0, sizeof link);
            load();
            continue;
        case 'C': {
            const uint8_t index = (uint8_t)readNumber(10);
            for (int b = 0; b < LOGIC_CONDITIONAL_BYTES; b++) stored[index][b] = readHexByte();
            LogicEngine_loadConditional(&engine, index, stored[index]);
            continue;
        }
        case 'T': {
            const uint8_t index = (uint8_t)readNumber(10);
            link[index] = readNumber(16);
            LogicEngine_setTrackCircuit(&engine, index, link[index]);
            continue;
        }
        case 'P':
            LogicEngine_saveStates(&engine, states);
            load();
            LogicEngine_restoreStates(&engine, states);
            continue;
        case 'A': LogicEngine_ask(&engine); runAll(); continue;
        case 'R': LogicEngine_answer(&engine, readNumber(16)); runAll(); continue;
        case 'S': LogicEngine_start(&engine, readNumber(10) == 1); break;
        case 'E': LogicEngine_event(&engine, readNumber(16)); break;
        case 'L': {
            const uint8_t number = (uint8_t)readNumber(10);
            LogicEngine_input(&engine, LOGIC_SOURCE_LINE, number, readNumber(10) == 1);
            break;
        }
        case 'W': now = (uint32_t)readNumber(10); break;
        default: continue;
        }
        runAll();
        putchar('\n');
    }
    return 0;
}
