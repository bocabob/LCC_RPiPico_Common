"""Builds the logic engine's tests with the Pico toolchain's RISC-V compiler and runs them.

    py -3 logic_engine/test/run_tests.py            the test cases, then 500 random cases (a minute)
    py -3 logic_engine/test/run_tests.py 0          only the test cases (a few seconds)
    py -3 logic_engine/test/run_tests.py 5000       more random cases

Nothing to install: the compiler comes with the "Raspberry Pi Pico/RP2040/RP2350" boards package
(arduino-pico). See rv32_run.py for how its programs run on a PC.
"""
import glob
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True          # no __pycache__ folder in the repo

import compare_random
import rv32_run

HERE = os.path.dirname(os.path.abspath(__file__))
COMPILER = 'packages/rp2040/tools/pqt-gcc-riscv/*/bin/riscv32-unknown-elf-gcc*'


def find_compiler():
    places = [os.path.expandvars('%LOCALAPPDATA%/Arduino15'), os.path.expanduser('~/Library/Arduino15'),
              os.path.expanduser('~/.arduino15')]
    for place in places:
        for path in sorted(glob.glob(os.path.join(place, COMPILER)), reverse=True):
            if os.path.basename(path) in ('riscv32-unknown-elf-gcc', 'riscv32-unknown-elf-gcc.exe'):
                return path
    sys.exit('No RISC-V compiler found. Install the arduino-pico boards package (SETUP_FOR_CLAUDE.md).')


def build(compiler, source, folder):
    """Any undefined behavior in the C code, such as an index out of range, stops the program."""
    program = os.path.join(folder, source.replace('.c', '.elf'))
    files = [os.path.join(HERE, name) for name in (source, '../logic_engine.c', 'rv32_start.c')]
    subprocess.run([compiler, '-std=c11', '-march=rv32im', '-mabi=ilp32', '-mno-relax', '-O1', '-fno-builtin',
                    '-Wall', '-Wextra', '-Wshadow', '-Werror', '-Wno-override-init',
                    '-fsanitize=undefined', '-fsanitize-trap=all',
                    '-nostdlib', '-Wl,-e,_start,--no-warn-rwx-segments', *files, '-lgcc', '-o', program], check=True)
    return program


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as folder:
        code, output = rv32_run.run(build(compiler, 'test_logic_engine.c', folder))
        print(output.decode(), end='')
        cases = int(sys.argv[1]) if len(sys.argv) > 1 else compare_random.CASES
        if cases:
            code |= compare_random.compare(build(compiler, 'replay.c', folder), cases)
    print('PASSED' if code == 0 else 'FAILED')
    return code


if __name__ == '__main__':
    sys.exit(main())
