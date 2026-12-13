"""A second, independent version of logic_node_spec.md sections 4 to 6, to check logic_engine.c against.

It is written for clarity, not speed: it keeps plain lists and looks at everything every time.
When the two disagree, the specification decides which one is wrong.
"""
from collections import deque

BLOCKED, GROUP, LAST = range(3)
CHANGE, MATCH, NONE = range(3)
AND, OR, XOR, AND_CHANGE, OR_CHANGE, AND_THEN, V1, V2, NULL = range(9)
SEND_EXIT, SEND_EVALUATE, EXIT, EVALUATE, SEND_NEXT = range(5)
NOT, NOW, LATER, NOW_TRUE, NOW_FALSE, LATER_TRUE, LATER_FALSE = range(7)
EVENTS, CIRCUIT_1, LINE, CONDITIONAL, STARTED, CIRCUIT = 0, 1, 32, 33, 35, 36
CIRCUITS = 64                           # received track circuits (5.3)

SENDS = (SEND_EXIT, SEND_EVALUATE, SEND_NEXT)
CHAIN_LIMIT, RATE_LIMIT, RATE_PAUSE = 64, 50, 5000


class Variable:
    def __init__(self, yes=0, no=0, trigger=CHANGE, source=EVENTS, speed=0, number=0):
        self.yes, self.no, self.trigger = yes, no, trigger
        self.source, self.speed, self.number = source, speed, number
        self.on = self.known = False


class Conditional:
    def __init__(self, group=LAST, function=V1, v1=None, v2=None, when_true=SEND_EXIT, when_false=EVALUATE,
                 delay=0, retrigger=False, actions=()):
        self.group, self.function = group, function
        self.variables = [v1 or Variable(), v2 or Variable()]
        self.when = {True: when_true, False: when_false}
        self.delay, self.retrigger, self.actions = delay, retrigger, list(actions)
        self.holds = False              # AND then: V2 became true after V1
        self.pulse = False              # => change: triggered by this event
        self.last = False               # => change: the AND or OR after the last event
        self.stands = None              # (outcome, whose value it depends on, that value)
        self.timer = None               # (when it ends, outcome, whose value, that value)
        self.sends = []                 # the times it sent in this second
        self.paused_until = 0

    def uses(self, v):
        return {V1: v == 0, V2: v == 1, NULL: False}.get(self.function, True)

    def is_pulse(self):
        return self.function in (AND_CHANGE, OR_CHANGE)


class Model:
    def __init__(self, conditionals, links):
        self.all = conditionals
        self.links, self.speeds = links, {}
        self.queue, self.now, self.sent = deque(), 0, []
        self.silent = None              # while starting: the conditionals to evaluate later
        self.has_sent = set()           # since power-up
        self.levels = [self.level(i) for i in range(len(conditionals))]

    # ---- values

    def level(self, i):
        c = self.all[i]
        a, b = (v.on for v in c.variables)
        return {AND: a and b, OR: a or b, XOR: a != b, AND_CHANGE: a and b, OR_CHANGE: a or b,
                AND_THEN: c.holds, V1: a, V2: b, NULL: True}[c.function]

    def value(self, i):
        return self.all[i].pulse if self.all[i].is_pulse() else self.level(i)

    def seen(self, number):
        """What a variable that watches conditional "number" sees."""
        if not 1 <= number <= len(self.all):
            return False
        c = self.all[number - 1]
        return c.group != BLOCKED and not c.is_pulse() and self.level(number - 1)

    # ---- one item: ('event', id), ('line', number, on), ('conditional', number, on) or ('started',)

    def report(self, variable, item):
        """True, False, or None if the item says nothing about this variable."""
        kind = item[0]
        if variable.source == EVENTS:
            if kind != 'event' or item[1] not in (variable.yes, variable.no):
                return None
            return item[1] == variable.yes
        if variable.source == STARTED:
            return True if kind == 'started' else None
        if variable.source in (LINE, CONDITIONAL):
            wanted = 'line' if variable.source == LINE else 'conditional'
            return item[2] if kind == wanted and item[1] == variable.number else None
        link = self.links.get(self.circuit(variable))
        if kind != 'event' or not link or not link <= item[1] < link + 8:
            return None
        return item[1] - link == variable.speed

    @staticmethod
    def circuit(variable):
        """Which track circuit a variable watches, from 0, or None: Sources 1 to 8, or 36 with its Number."""
        if CIRCUIT_1 <= variable.source < CIRCUIT_1 + 8:
            return variable.source - CIRCUIT_1
        if variable.source == CIRCUIT and 1 <= variable.number <= CIRCUITS:
            return variable.number - 1
        return None

    def update(self, i, item):
        """Updates one conditional. Returns None, or whether it must send even if nothing changed."""
        c = self.all[i]
        c.pulse = False
        if c.group == BLOCKED:
            return None
        before = [v.on for v in c.variables]
        fired, forced = [False, False], False
        for k, v in enumerate(c.variables):
            report = self.report(v, item) if c.uses(k) else None
            if report is None:
                continue
            changed = not v.known or report != v.on
            v.on, v.known = report, True
            if v.trigger == MATCH and self.silent is None:
                fired[k] = forced = True
            elif v.trigger != NONE:
                fired[k] = changed

        both = c.variables[0].on and c.variables[1].on
        if c.function == AND_THEN:
            c.holds = c.holds and both
            again = c.variables[1].trigger == MATCH
            if self.silent is None and both and before[0] and fired[1] and (again or not before[1]):
                c.holds = True
                return True
            return None
        if c.is_pulse():
            was, c.last = c.last, self.level(i)
            if self.silent is None and was != c.last and any(fired):
                c.pulse = True
                return True
            return None
        return forced if any(fired) else None

    def gone(self, owner, value):
        return not self.all[owner].is_pulse() and self.level(owner) != value

    def handle(self, item, chain):
        if item[0] == 'event':
            for n, link in self.links.items():
                if link <= item[1] < link + 8:
                    self.speeds[n] = item[1] - link
        triggered = {}
        for i in range(len(self.all)):
            force = self.update(i, item)
            if force is not None:
                triggered[i] = force
        for c in self.all:
            if c.stands and self.gone(*c.stands[1:]):
                c.stands = None
            if c.timer and self.gone(*c.timer[2:]):
                c.timer = None
        if self.silent is None:
            self.evaluate(triggered, chain)
        else:
            self.silent.update(dict.fromkeys(triggered, False))
        for i, c in enumerate(self.all):
            if c.group != BLOCKED and not c.is_pulse() and self.level(i) != self.levels[i]:
                self.levels[i] = self.level(i)
                if self.watched(i + 1):
                    self.give_back(('conditional', i + 1, self.levels[i]), chain + 1)

    def watched(self, number):
        return any(c.group != BLOCKED and c.uses(k) and v.source == CONDITIONAL and v.number == number
                   for c in self.all for k, v in enumerate(c.variables))

    def give_back(self, item, chain):
        if chain <= CHAIN_LIMIT:
            self.queue.append((item, chain))

    def run(self):
        while self.queue:
            self.handle(*self.queue.popleft())

    # ---- groups

    def evaluate(self, triggered, chain):
        group = []
        for i, c in enumerate(self.all):
            if c.group != BLOCKED:
                group.append(i)
            if c.group == LAST or i == len(self.all) - 1:
                self.evaluate_group(group, triggered, chain)
                group = []

    def exits(self, group, at, value):
        action = self.all[group[at]].when[value]
        if action == SEND_NEXT:
            return at + 1 == len(group) or self.exits(group, at + 1, True)
        return action in (SEND_EXIT, EXIT)

    def evaluate_group(self, group, triggered, chain):
        entry = next((at for at, i in enumerate(group) if i in triggered), None)
        if entry is None:
            return
        for at in range(entry):
            if not self.all[group[at]].is_pulse() and self.exits(group, at, self.level(group[at])):
                return

        at = entry
        while at < len(group):
            i = group[at]
            c, value = self.all[i], self.value(i)
            action = c.when[value]
            standing = went = False
            if action in SENDS:
                standing = bool(c.stands) and c.stands[0] == value and not triggered.get(i)
                went = not standing and self.send(i, value, i, value, chain)
            c.stands = (value, i, value) if (standing or went) and not c.is_pulse() else None
            while action == SEND_NEXT:
                at += 1
                if at == len(group):
                    return
                n = self.all[group[at]]
                action = n.when[True]
                follows = action in SENDS and (standing or (went and self.send(group[at], True, i, value, chain)))
                n.stands = (True, i, value) if follows and not c.is_pulse() else None
            if action in (SEND_EXIT, EXIT):
                for below in group[at + 1:]:
                    self.all[below].stands = self.all[below].timer = None
                return
            at += 1

    def send(self, i, outcome, owner, value, chain):
        """Returns False if the rate limit holds the conditional back."""
        c = self.all[i]
        now = [e for kind, e in c.actions if e and kind in (NOW, NOW_TRUE if outcome else NOW_FALSE)]
        later = [e for kind, e in c.actions if e and kind in (LATER, LATER_TRUE if outcome else LATER_FALSE)]
        self.has_sent.add(i)
        if not now and not later:
            return True
        if self.now < c.paused_until:
            return False
        if not c.sends or self.now - c.sends[0] >= 1000:
            c.sends = []
        if len(c.sends) == RATE_LIMIT:
            c.paused_until, c.timer = self.now + RATE_PAUSE, None
            return False
        c.sends.append(self.now)
        for e in now:
            self.emit(e, chain)
        if later and (c.timer is None or c.retrigger):
            c.timer = (self.now + c.delay, outcome, owner, value)
        return True

    def emit(self, event, chain):
        self.sent.append(f'{event}@{self.now}')
        self.give_back(('event', event), chain + 1)

    # ---- what happens to the node

    def event(self, event):
        self.queue.append((('event', event), 0))
        self.run()
        return self.wait(self.now)

    def line(self, number, on):
        self.queue.append((('line', number, on), 0))
        self.run()
        return self.wait(self.now)

    def wait(self, until):
        """Handles the delays that end by then. Returns everything sent since the last call."""
        while True:
            due = [(c.timer[0], i) for i, c in enumerate(self.all) if c.timer and c.timer[0] <= until]
            if not due:
                break
            self.now, i = min(due)
            c = self.all[i]
            outcome, c.timer = c.timer[1], None
            for kind, e in c.actions:
                if e and kind in (LATER, LATER_TRUE if outcome else LATER_FALSE):
                    self.emit(e, 0)
            self.run()
        self.now = until
        sent, self.sent = self.sent, []
        return sent

    def power_cut(self):
        """The states stay, the delays and the rate limit's counts do not. Started begins again."""
        self.has_sent = set()
        for c in self.all:
            c.timer, c.sends, c.paused_until, c.pulse = None, [], 0, False
            for k, v in enumerate(c.variables):
                if v.source == STARTED and c.uses(k):
                    v.on = v.known = False
            c.holds = c.holds and c.variables[0].on and c.variables[1].on
        for i, c in enumerate(self.all):
            c.last = self.level(i) if c.is_pulse() else False
            if c.stands and self.gone(*c.stands[1:]):
                c.stands = None
            self.levels[i] = self.level(i)

    def start(self, answers, repeat):
        self.silent = {}
        for c in self.all:
            for k, v in enumerate(c.variables):
                if c.group != BLOCKED and c.uses(k) and v.source == CONDITIONAL and v.on != self.seen(v.number):
                    self.queue.append((('conditional', v.number, self.seen(v.number)), 0))
        self.run()
        for e in answers:
            self.queue.append((('event', e), 0))
            self.run()
        triggered, self.silent = self.silent, None
        for c in self.all:
            c.pulse = False
        self.evaluate(triggered, 0)
        self.run()
        if repeat:
            for i, c in enumerate(self.all):
                if c.stands and i not in self.has_sent:
                    self.send(i, *c.stands, 0)
        self.queue.append((('started',), 0))
        self.run()
        return self.wait(self.now)
