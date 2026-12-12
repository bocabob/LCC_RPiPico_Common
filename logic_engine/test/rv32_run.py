"""Runs a small RISC-V program (RV32IM, no operating system) on this PC.

The logic engine's tests need a C compiler that makes programs a PC can run, and these nodes'
toolchain has none. It does have a RISC-V compiler, because the Pico 2 has RISC-V cores, so the
tests are built with that and run here. Only what the tests need is supported: integer
instructions, and three system calls (read, write, exit).

Each straight run of instructions is turned into one Python function the first time it is
reached, which is fast enough for millions of instructions per second.
"""
import struct

RAM_SIZE = 4 * 1024 * 1024
MASK = 0xFFFFFFFF


class Stopped(Exception):
    """The program did something it must not: a failed check, a bad address or instruction."""


def _signed(value, bits):
    return value - (1 << bits) if value >> (bits - 1) & 1 else value


def _load(path, ram):
    with open(path, 'rb') as f:
        elf = f.read()
    if elf[:6] != b'\x7fELF\x01\x01':
        raise Stopped(f'{path} is not a 32-bit little-endian ELF file')
    entry, table = struct.unpack_from('<II', elf, 24)
    size, count = struct.unpack_from('<HH', elf, 42)
    for i in range(count):
        kind, offset, address, _, length = struct.unpack_from('<5I', elf, table + i * size)
        if kind == 1:
            ram[address:address + length] = elf[offset:offset + length]
    return entry


def _s(text):
    """Python source that reads an unsigned 32-bit expression as signed."""
    return f'(({text} ^ 0x80000000) - 0x80000000)'


def _translate(words, pc):
    """Python source for the instructions from pc up to the next jump."""
    lines = []
    for _ in range(200):
        w = words[pc >> 2]
        op, rd, f3 = w & 0x7F, w >> 7 & 31, w >> 12 & 7
        rs1, rs2, f7 = w >> 15 & 31, w >> 20 & 31, w >> 25
        a, b = (f'x[{r}]' if r else '0' for r in (rs1, rs2))
        imm = _signed(w >> 20, 12)
        value = None
        if op == 0x37:                                              # lui
            value = str(w & 0xFFFFF000)
        elif op == 0x17:                                            # auipc
            value = str(pc + (w & 0xFFFFF000) & MASK)
        elif op == 0x6F:                                            # jal
            jump = _signed((w >> 31 << 20) | (w >> 12 & 0xFF) << 12 | (w >> 20 & 1) << 11
                           | (w >> 21 & 0x3FF) << 1, 21)
            if rd:
                lines.append(f'x[{rd}] = {pc + 4}')
            lines.append(f'return {pc + jump & MASK}')
            return lines
        elif op == 0x67 and f3 == 0:                                # jalr
            lines.append(f't = {a} + {imm} & 0xFFFFFFFE')
            if rd:
                lines.append(f'x[{rd}] = {pc + 4}')
            lines.append('return t')
            return lines
        elif op == 0x63 and f3 not in (2, 3):                       # branches
            jump = _signed((w >> 31 << 12) | (w >> 7 & 1) << 11 | (w >> 25 & 0x3F) << 5
                           | (w >> 8 & 0xF) << 1, 13)
            test = {0: f'{a} == {b}', 1: f'{a} != {b}',
                    4: f'{_s(a)} < {_s(b)}', 5: f'{_s(a)} >= {_s(b)}',
                    6: f'{a} < {b}', 7: f'{a} >= {b}'}[f3]
            lines.append(f'return {pc + jump & MASK} if {test} else {pc + 4}')
            return lines
        elif op == 0x03 and f3 in (0, 1, 2, 4, 5):                  # loads
            at = f'{a} + {imm} & 0xFFFFFFFF'
            if f3 in (1, 2, 5):
                lines.append(f't = {at}')
                lines.append(f'if t & {3 if f3 == 2 else 1}: raise Stopped("unaligned read")')
                at = 't'
            value = {0: f'(M[{at}] ^ 0x80) - 0x80 & 0xFFFFFFFF', 4: f'M[{at}]',
                     1: f'(H[{at} >> 1] ^ 0x8000) - 0x8000 & 0xFFFFFFFF', 5: f'H[{at} >> 1]',
                     2: f'W[{at} >> 2]'}[f3]
        elif op == 0x23 and f3 in (0, 1, 2):                        # stores
            imm = _signed(f7 << 5 | rd, 12)
            lines.append(f't = {a} + {imm} & 0xFFFFFFFF')
            if f3:
                lines.append(f'if t & {3 if f3 == 2 else 1}: raise Stopped("unaligned write")')
            lines.append((f'M[t] = {b} & 0xFF', f'H[t >> 1] = {b} & 0xFFFF', f'W[t >> 2] = {b}')[f3])
        elif op == 0x13:                                            # operations with a constant
            value = {0: f'{a} + {imm} & 0xFFFFFFFF', 1: f'{a} << {rs2} & 0xFFFFFFFF',
                     2: f'int({_s(a)} < {imm})', 3: f'int({a} < {imm & MASK})',
                     4: f'{a} ^ {imm & MASK}', 5: f'{_s(a)} >> {rs2} & 0xFFFFFFFF' if f7 else f'{a} >> {rs2}',
                     6: f'{a} | {imm & MASK}', 7: f'{a} & {imm & MASK}'}[f3]
        elif op == 0x33 and f7 == 1:                                # multiply and divide
            value = (f'{a} * {b} & 0xFFFFFFFF', f'{_s(a)} * {_s(b)} >> 32 & 0xFFFFFFFF',
                     f'{_s(a)} * {b} >> 32 & 0xFFFFFFFF', f'{a} * {b} >> 32',
                     f'divide({_s(a)}, {_s(b)})[0] & 0xFFFFFFFF', f'{a} // {b} if {b} else 0xFFFFFFFF',
                     f'divide({_s(a)}, {_s(b)})[1] & 0xFFFFFFFF', f'{a} % {b} if {b} else {a}')[f3]
        elif op == 0x33 and f7 in (0, 0x20):                        # operations
            value = {(0, 0): f'{a} + {b} & 0xFFFFFFFF', (0, 0x20): f'{a} - {b} & 0xFFFFFFFF',
                     (1, 0): f'{a} << ({b} & 31) & 0xFFFFFFFF', (2, 0): f'int({_s(a)} < {_s(b)})',
                     (3, 0): f'int({a} < {b})', (4, 0): f'{a} ^ {b}', (5, 0): f'{a} >> ({b} & 31)',
                     (5, 0x20): f'{_s(a)} >> ({b} & 31) & 0xFFFFFFFF',
                     (6, 0): f'{a} | {b}', (7, 0): f'{a} & {b}'}.get((f3, f7))
        elif w == 0x73:                                             # ecall
            lines += ['system_call(x)', f'return {pc + 4}']
            return lines
        elif w == 0x100073:                                         # ebreak
            lines.append(f'raise Stopped("a run-time check failed at 0x{pc:x}")')
            return lines
        elif op != 0x0F:                                            # 0x0F is fence: nothing to do
            value = None
            lines.append(f'raise Stopped("unknown instruction 0x{w:08x} at 0x{pc:x}")')
            return lines
        if value is not None and rd:
            lines.append(f'x[{rd}] = {value}')
        pc += 4
    lines.append(f'return {pc}')
    return lines


def _divide(a, b):
    """Division as RISC-V defines it: toward zero, with fixed answers for division by zero."""
    if b == 0:
        return -1, a
    quotient = abs(a) // abs(b)
    if (a < 0) != (b < 0):
        quotient = -quotient
    return quotient, a - quotient * b


def run(path, stdin=b''):
    """Runs the program. Returns its exit code and everything it printed, as bytes."""
    ram = bytearray(RAM_SIZE)
    pc = _load(path, ram)
    x = [0] * 32
    x[2] = RAM_SIZE - 16                                            # the stack starts at the top
    output, position, finished = bytearray(), 0, []

    def system_call(x):
        nonlocal position
        number, address, length = x[17], x[11], x[12]
        if number == 93:
            finished.append(x[10])
        elif number == 64:
            output.extend(ram[address:address + length])
            x[10] = length
        elif number == 63:
            data = stdin[position:position + length]
            ram[address:address + len(data)] = data
            position += len(data)
            x[10] = len(data)
        else:
            raise Stopped(f'unknown system call {number}')

    words = memoryview(ram).cast('I')
    names = {'M': ram, 'H': memoryview(ram).cast('H'), 'W': words, 'x': x, 'Stopped': Stopped,
             'system_call': system_call, 'divide': _divide}
    blocks = {}
    try:
        while not finished:
            block = blocks.get(pc)
            if block is None:
                source = 'def block():\n ' + '\n '.join(_translate(words, pc))
                scope = {}
                exec(source, names, scope)
                block = blocks[pc] = scope['block']
            pc = block()
    except IndexError:
        raise Stopped(f'address outside memory, near 0x{pc:x}\n{output.decode(errors="replace")}')
    except Stopped as reason:
        raise Stopped(f'{reason}\n{output.decode(errors="replace")}')
    return finished[0], bytes(output)
