"""Gives random conditionals and events to logic_engine.c and to logic_model.py, and compares.

Each case has up to eight conditionals that share a few events, so they trigger each other, form
groups and chains, and loop. run_tests.py runs this; a case is made from its number alone, so a
failure can be repeated.
"""
import random

import rv32_run
from logic_model import (AND, BLOCKED, CIRCUIT, CIRCUIT_1, CONDITIONAL, EVENTS, GROUP, LAST, LINE, NULL, STARTED, V1,
                         Conditional, Model, Variable)

CASES = 500
CASES_PER_RUN = 250
LINK = 0x0501010118000200               # track circuit 1's eight events
LINK41 = 0x0501010118000300             # track circuit 41's, which only Source 36 reaches


def make_variable(r):
    source = r.choice([EVENTS] * 8 + [CIRCUIT_1, CIRCUIT, LINE, CONDITIONAL, CONDITIONAL, STARTED])
    if source == EVENTS:
        return dict(yes=r.randint(0, 6), no=r.randint(0, 6), trigger=r.choice([0, 0, 0, 1, 2]))
    number = r.choice([0, 1, 41, 41, 64, 65]) if source == CIRCUIT else r.randint(1, 8)
    return dict(source=source, trigger=r.choice([0, 0, 0, 1, 2]), speed=r.choice([0, 1, 7]), number=number)


def make_conditional(r):
    """The settings, as arguments for the model and as the bytes the engine loads."""
    delay, unit = r.choice([(0, 0), (500, 0), (3, 1), (700, 0), (1, 2)])
    settings = dict(group=r.choice([BLOCKED, GROUP, GROUP, GROUP, GROUP, LAST, LAST]),
                    function=r.choice([*range(AND, NULL + 1), V1, V1, AND]),
                    when_true=r.choice([0, 0, 0, 1, 1, 2, 3, 4, 4]), when_false=r.choice([3, 3, 3, 3, 0, 1, 2, 4]),
                    delay=delay * (1, 1000, 60000)[unit], retrigger=r.random() < 0.5,
                    actions=[(r.choice([0, 1, 1, 2, 3, 4, 5, 6]),
                              r.choice([r.randint(0, 6), r.randint(10, 90), r.randint(10, 90), LINK + r.choice([0, 1, 7])]))
                             for _ in range(4)])
    variables = [make_variable(r), make_variable(r)]

    def variable_bytes(v):
        return (bytes([v.get('trigger', 0), v.get('source', 0), v.get('speed', 0), v.get('number', 0)])
                + v.get('yes', 0).to_bytes(8, 'big') + v.get('no', 0).to_bytes(8, 'big'))

    stored = (bytes(32) + bytes([settings['group']]) + variable_bytes(variables[0]) + bytes([settings['function']])
              + variable_bytes(variables[1]) + bytes([settings['when_true'], settings['when_false']])
              + delay.to_bytes(2, 'big') + bytes([unit, settings['retrigger']])
              + b''.join(bytes([kind]) + event.to_bytes(8, 'big') for kind, event in settings['actions']))
    assert len(stored) == 116
    return Conditional(v1=Variable(**variables[0]), v2=Variable(**variables[1]), **settings), stored


def make_case(number):
    """Returns the commands for replay.c, and what the model sends for each that prints a line."""
    r = random.Random(number)
    conditionals, commands, expected = [], [], []
    count = r.randint(1, 8)
    commands.append(f'N {count}')
    for i in range(count):
        conditional, stored = make_conditional(r)
        conditionals.append(conditional)
        commands.append(f'C {i} {stored.hex()}')
    commands.append(f'T 0 {LINK:x}')
    commands.append(f'T 40 {LINK41:x}')
    model = Model(conditionals, {0: LINK, 40: LINK41})

    def event():
        return r.choice([r.randint(1, 6)] * 4 + [LINK + r.choice([0, 1, 7]), LINK41 + r.choice([0, 1, 7])])

    def start():
        answers = [event() for _ in range(r.choice([0, 0, 2, 5]))]
        repeat = r.random() < 0.3
        commands.append('A')
        commands.extend(f'R {a:x}' for a in answers)
        commands.append(f'S {int(repeat)}')
        expected.append(model.start(answers, repeat))

    start()
    now = 0
    for _ in range(r.randint(10, 40)):
        what = r.random()
        if what < 0.70:
            e = event()
            commands.append(f'E {e:x}')
            expected.append(model.event(e))
        elif what < 0.78:
            line, on = r.randint(1, 8), r.random() < 0.5
            commands.append(f'L {line} {int(on)}')
            expected.append(model.line(line, on))
        elif what < 0.97:
            now += r.choice([1, 100, 499, 500, 1000, 3000, 70000])
            commands.append(f'W {now}')
            expected.append(model.wait(now))
        else:
            commands.append('P')
            model.power_cut()
            start()
    return commands, expected


def compare(program, cases=CASES):
    """Returns 0 if the two always agree."""
    sent = 0
    for first in range(0, cases, CASES_PER_RUN):
        made = [make_case(n) for n in range(first, min(first + CASES_PER_RUN, cases))]
        text = '\n'.join(line for commands, _ in made for line in commands) + '\n'
        code, output = rv32_run.run(program, text.encode())
        lines = iter(output.decode().split('\n'))
        for n, (commands, expected) in enumerate(made, first):
            printing = [c for c in commands if c[0] in 'SELW']
            for command, want in zip(printing, expected):
                got = next(lines).split()
                sent += len(got)
                if got != want:
                    print(f'FAILED  random case {n}, at "{command}"\n    model   {" ".join(want) or "nothing"}'
                          f'\n    engine  {" ".join(got) or "nothing"}')
                    return 1
        if code:
            print(f'FAILED  replay stopped with code {code}')
            return 1
    print(f'{cases} random cases, {sent} events sent: the engine and the model agree.')
    return 0
