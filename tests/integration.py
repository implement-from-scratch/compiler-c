"""Differential tests for cmini.

Every program in tests/programs is compiled twice: by cmini (then
assembled and linked by the system compiler) and by the system compiler
alone. Both binaries must print the same output and exit with the same
status. Every program in tests/errors must be rejected, with the message
and position in its first line ("// expect: LINE:COL: message").

Usage: python3 tests/integration.py ./cmini [wrapper...]
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

CMINI = sys.argv[1]
WRAPPER = sys.argv[2:]
CC = os.environ.get("CC", "cc")
HERE = os.path.dirname(os.path.abspath(__file__))
failures = []


def check(name, ok, detail=""):
    print(("ok:   " if ok else "FAIL: ") + name + ("" if ok else f"\n{detail}"))
    if not ok:
        failures.append(name)


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, **kw)


work = tempfile.mkdtemp(prefix="cmini-test-")

for src in sorted(glob.glob(os.path.join(HERE, "programs", "*.c"))):
    name = os.path.basename(src)
    asm = os.path.join(work, name + ".s")
    ours = os.path.join(work, name + ".cmini")
    ref = os.path.join(work, name + ".ref")
    c = run(WRAPPER + [CMINI, src, "-o", asm])
    if c.returncode != 0:
        check(f"{name}: compiles", False, c.stderr)
        continue
    a = run([CC, asm, "-o", ours])
    if a.returncode != 0:
        check(f"{name}: assembles and links", False, a.stderr)
        continue
    r = run([CC, "-w", "-O0", src, "-o", ref])
    if r.returncode != 0:
        check(f"{name}: the reference compiler accepts it", False, r.stderr)
        continue
    got = run([ours])
    want = run([ref])
    check(f"{name}: same output and exit status ({want.returncode})",
          got.stdout == want.stdout and got.returncode == want.returncode,
          f"cmini: status {got.returncode}\n{got.stdout}\nreference: status {want.returncode}\n{want.stdout}")

for src in sorted(glob.glob(os.path.join(HERE, "errors", "*.c"))):
    name = os.path.basename(src)
    with open(src) as f:
        expect = re.match(r"// expect: (\d+):(\d+): (.*)", f.readline())
    want = f"{src}:{expect.group(1)}:{expect.group(2)}: error: {expect.group(3)}"
    c = run(WRAPPER + [CMINI, src, "-o", os.path.join(work, "out.s")])
    first = c.stderr.splitlines()[0] if c.stderr else ""
    check(f"{name}: rejected with \"{expect.group(3)}\"",
          c.returncode == 1 and first == want, f"status {c.returncode}\n{c.stderr}")

# Usage errors.
c = run(WRAPPER + [CMINI])
check("no input file is a usage error", c.returncode == 2 and "Usage" in c.stderr, c.stderr)
c = run(WRAPPER + [CMINI, os.path.join(work, "missing.c")])
check("a missing file is reported", c.returncode == 2 and "missing.c" in c.stderr, c.stderr)

# Samples for the guide: the assembly of a small function, and an error.
sample = os.path.join(work, "sample.c")
with open(sample, "w") as f:
    f.write("int add(int a, int b)\n{\n    return a + b;\n}\n")
print("---- cmini sample.c ----")
print(run(WRAPPER + [CMINI, sample]).stdout, end="")
print("---- cmini tests/errors/undeclared.c ----")
print(run(WRAPPER + [CMINI, os.path.join(HERE, "errors", "undeclared.c")]).stderr, end="")
print("---- end of samples ----")

shutil.rmtree(work)
if failures:
    print(f"{len(failures)} integration test(s) failed.")
    sys.exit(1)
print("All integration tests passed.")
