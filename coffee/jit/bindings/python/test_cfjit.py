#!/usr/bin/env python3
"""Standalone Linux integration tests. See README.md for the test inputs."""

import gc
import os
import platform
import subprocess
import tempfile
import threading
import unittest
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path

from cfjit import Context, JitError, run_i64, run_void

PLUGIN = Path(os.environ["CFJIT_PLUGIN"]).read_bytes()
SAMPLE = Path(os.environ["CFJIT_SAMPLE"]).read_bytes()
DIGITS = range(1, 9)
MIN, MAX = -(1 << 63), (1 << 63) - 1
MODES = ("worker", "sandbox")


class Case(unittest.TestCase):
    def failure(self, code, fn, *args, **kwargs):
        with self.assertRaises(JitError) as caught:
            fn(*args, **kwargs)
        error = caught.exception
        self.assertEqual(error.code, code, str(error))
        self.assertTrue(error.diagnostic)
        return error


class Trusted(Case):
    def test_calls(self):
        with Context() as ctx:
            ctx.load(PLUGIN)
            self.assertEqual(ctx.call_i64("zero"), -9000000001)
            self.assertEqual(ctx.call_i64("checked_entry", -1), -27)
            self.assertEqual(ctx.call_i64("two", MIN, MAX), -1)
            for n, name in enumerate(("three", "four", "five", "six", "seven", "eight"), 3):
                self.assertEqual(ctx.call_i64(name, *DIGITS[:n]), int("12345678"[:n]))
            self.assertIsNone(ctx.call_void("check_eight", *DIGITS))
            self.assertIsNone(ctx.call_void("clear"))
            for args in [("absent",), ("two", 1), ("mixed", 1, 2), ("narrow",), ("clear",)]:
                self.failure(-2, ctx.call_i64, *args)
            self.failure(-2, ctx.call_void, "zero")
            self.failure(-2, ctx.map_i64, "bump", [1])
            self.assertEqual(ctx.map_i64("transform", [-10, 0, 4], workers=2), [-52, 28, 60])

    def test_swap_reclaims_only_on_success(self):
        with Context() as ctx:
            old = ctx.load(PLUGIN)
            self.failure(-1, ctx.swap, old, b"bad")
            self.assertEqual(ctx.call_i64("bump", 3), 3)
            new = ctx.swap(old, SAMPLE)
            self.failure(-1, ctx.unload, old)
            self.assertEqual(ctx.call_i64("two", 40, 2), 42)
            ctx.unload(new)

    def test_owner_replace(self):
        with Context() as ordinary, Context.owner_new() as ctx, Context.owner_new() as other:
            plain = ordinary.load(SAMPLE)
            self.failure(-1, ordinary.owner_drain)
            self.failure(-1, ordinary.owner_replace, plain, SAMPLE)
            old = ctx.load(PLUGIN)
            self.failure(-1, other.owner_replace, old, SAMPLE)
            self.assertRaises(TypeError, ctx.owner_replace, True, SAMPLE)
            self.assertRaises(ValueError, ctx.owner_replace, MAX + 1, SAMPLE)
            self.assertRaises(TypeError, ctx.owner_replace, old, bytearray(SAMPLE))
            self.assertEqual(ctx.call_i64("bump", 40), 40)
            error = self.failure(-1, ctx.owner_replace, old, b"bad")
            self.assertEqual(error.operation, "cfjit_owner_replace")
            self.assertIsNone(ctx.owner_drain())
            self.assertEqual(ctx.call_i64("bump", 2), 42)

            new = ctx.owner_replace(old, SAMPLE)
            self.assertNotEqual(old, new)
            self.assertIsNone(ctx.owner_drain())
            self.failure(-1, ctx.owner_replace, old, SAMPLE)
            self.failure(-1, ctx.unload, old)
            self.failure(-2, ctx.call_i64, "bump", 1)
            self.assertEqual(ctx.map_i64("transform", [0, 1]), [28, 36])
            live = ctx.replace(new, SAMPLE)
            self.assertIsNone(ctx.owner_drain())
            ctx.unload(new)  # Conventional replace still requires manual cleanup.
        ctx.close()
        self.failure(-1, ctx.owner_drain)
        self.failure(-1, ctx.owner_replace, live, SAMPLE)

    def test_owner_drain_across_publication(self):
        source = Path(__file__).resolve().parents[1] / "tests" / "owner.cf"
        with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR", ".")) as work:
            image = Path(work) / "owner.cflib"
            subprocess.run(["coffee2", source, "-j", "1", "--emit-lib=runtime", "-o", image],
                           check=True)
            data = image.read_bytes()

        with Context.owner_new() as ctx, ThreadPoolExecutor(1) as pool:
            provider = ctx.load(PLUGIN)
            self.assertEqual(ctx.call_i64("bump", 1), 1)
            old = ctx.load(data)
            ready, notify = os.pipe()
            wait, release = os.pipe()

            def hold():
                with os.fdopen(notify, "wb"), os.fdopen(wait, "rb"):
                    return ctx.call_i64("hold", notify, wait)

            # Close the release writer before joining, even if an assertion fails.
            with os.fdopen(ready, "rb") as started, os.fdopen(release, "wb") as resume:
                call = pool.submit(hold)
                self.assertEqual(started.read(1), b"!")
                self.assertIsNone(ctx.owner_drain())  # Only a live call.
                self.failure(-5, ctx.owner_replace, provider, SAMPLE)  # missing bump
                current = ctx.owner_replace(provider, PLUGIN)
                error = self.failure(-6, ctx.owner_drain)
                self.assertEqual(error.operation, "cfjit_owner_drain")
                new = ctx.owner_replace(old, data)
                current = ctx.owner_replace(current, PLUGIN)
                self.failure(-6, ctx.owner_drain)
                self.failure(-6, ctx.close)
                self.failure(-2, ctx.unload, old)
                resume.write(bytes([41]))
            self.assertEqual(call.result(timeout=5), 42)
            self.assertIsNone(ctx.owner_drain())
            self.failure(-1, ctx.unload, old)
            self.failure(-1, ctx.unload, provider)
            self.assertEqual(ctx.call_i64("bump", 41), 41)
            self.failure(-2, ctx.unload, current)  # still imported by new
            ctx.unload(new)
            ctx.unload(current)

    def test_modules(self):
        with Context() as ctx, Context() as other:
            self.failure(-1, ctx.load, b"bad")
            old = ctx.load(PLUGIN)
            other.load(PLUGIN)
            self.failure(-1, other.unload, old)
            self.failure(-1, other.replace, old, SAMPLE)
            self.assertEqual(ctx.call_i64("bump", 7), 7)
            self.assertEqual(other.call_i64("bump", 2), 2)
            self.failure(-1, ctx.replace, old, b"bad")
            self.assertEqual(ctx.call_i64("bump", 1), 8)
            ctx.call_void("clear")
            self.assertEqual(ctx.call_i64("bump", 1), 1)
            new = ctx.replace(old, SAMPLE)
            self.assertNotEqual(old, new)
            self.failure(-1, ctx.replace, old, PLUGIN)
            ctx.unload(old)
            self.failure(-1, ctx.unload, old)
            self.failure(-2, ctx.call_i64, "bump", 0)
            self.assertEqual(ctx.call_i64("two", 40, 2), 42)
            ctx.unload(new)
            self.failure(-2, ctx.call_i64, "two", 40, 2)
        ctx.close()
        self.failure(-1, ctx.load, SAMPLE)
        self.failure(-1, ctx.call_void, "clear")

    def test_lifetime(self):
        with ExitStack() as stack:
            for _ in range(15):
                stack.enter_context(Context())
            last = Context()
            self.failure(0, Context)
            error = self.failure(0, Context.owner_new)
            self.assertEqual(error.operation, "cfjit_owner_new")
            del last
            gc.collect()
            managed = Context.owner_new()
            self.failure(0, Context)
            del managed
            gc.collect()
            with self.assertRaisesRegex(RuntimeError, "intentional"):
                with Context():
                    raise RuntimeError("intentional")
            with Context() as ctx:
                ctx.load(SAMPLE)

    def test_shared(self):
        with Context() as ctx, ThreadPoolExecutor(4) as pool:
            ctx.load(SAMPLE)
            gate = threading.Barrier(4, timeout=5)

            def calls(i):
                gate.wait()
                for n in range(32):
                    self.assertEqual(ctx.call_i64("two", i, n), i + n)
                    self.failure(-2, ctx.call_i64, "missing", i)
                self.assertEqual(ctx.map_i64("transform", [i]), [8 * i + 28])

            list(pool.map(calls, range(4)))
            list(pool.map(lambda _: ctx.close(), range(4)))

    def test_busy_close(self):
        # Catch a real exclusive load. If it finishes between calls, try again.
        with ThreadPoolExecutor(1) as pool:
            for _ in range(8):
                with Context() as ctx:
                    loading = pool.submit(ctx.load, PLUGIN)
                    busy = False
                    while not loading.done():
                        try:
                            ctx.call_i64("zero")
                        except JitError as err:
                            if err.code == -2:  # Load has not started yet.
                                continue
                            self.assertEqual(err.code, -6)
                            try:
                                ctx.close()
                            except JitError as close_error:
                                self.assertEqual(close_error.code, -6)
                                busy = True
                            break
                    handle = loading.result()
                    if busy:
                        self.assertEqual(ctx.call_i64("zero"), -9000000001)
                        ctx.unload(handle)
                        ctx.close()
                        return
            self.fail("could not observe a busy close during loading")


class Validation(Case):
    def test_inputs(self):
        with Context() as ctx:
            ctx.load(PLUGIN)
            for name in ("", "zero\0ignored"):
                self.assertRaises(ValueError, ctx.call_i64, name)
                self.assertRaises(ValueError, ctx.call_void, name)
                self.assertRaises(ValueError, ctx.map_i64, name, [1])
                self.assertRaises(ValueError, run_i64, SAMPLE, name, mode="sandbox")
            for value in (MIN - 1, MAX + 1):
                self.assertRaises(ValueError, ctx.call_i64, "bump", value)
                self.assertRaises(ValueError, ctx.map_i64, "transform", [value])
                self.assertRaises(ValueError, run_i64, SAMPLE, "two", value, 1, mode="worker")
            self.assertRaises(ValueError, ctx.call_void, "clear", *range(9))
            self.assertRaises(ValueError, ctx.unload, MAX + 1)
            self.assertRaises(ValueError, ctx.map_i64, "transform", [])
            for workers in (0, 17):
                self.assertRaises(ValueError, ctx.map_i64, "transform", [1], workers)
            self.assertRaises(TypeError, ctx.load, 123)
            self.assertRaises(TypeError, ctx.call_i64, "bump", 1.5)

    def test_options(self):
        self.assertRaises(TypeError, run_void, SAMPLE, "clear")
        self.assertRaises(ValueError, run_i64, SAMPLE, "zero", mode="unknown")
        self.assertRaises(ValueError, run_void, SAMPLE, "clear", mode="worker", heap_mb=1)
        for options in (dict(timeout_ms=-1), dict(timeout_ms=1 << 31),
                        dict(heap_mb=-1), dict(heap_mb=4097), dict(exe="x\0y")):
            self.assertRaises(ValueError, run_void, SAMPLE, "clear", mode="sandbox", **options)
        self.assertRaises(ValueError, run_void, SAMPLE, "clear", *range(9), mode="worker")


class Processes(Case):
    def setUp(self):
        self.fds = len(os.listdir("/proc/self/fd"))

    def tearDown(self):
        self.assertEqual(len(os.listdir("/proc/self/fd")), self.fds)
        with self.assertRaises(ChildProcessError):
            os.waitpid(-1, os.WNOHANG)

    def test_modes(self):
        for mode in MODES:
            with self.subTest(mode=mode):
                opts = dict(mode=mode, timeout_ms=5000, heap_mb=64 if mode == "sandbox" else 0)
                self.assertEqual(run_i64(SAMPLE, "zero", **opts), -9000000001)
                self.assertEqual(run_i64(SAMPLE, "two", MIN, MAX, **opts), -1)
                self.assertEqual(run_i64(SAMPLE, "eight", *DIGITS, **opts), 12345678)
                self.assertIsNone(run_void(SAMPLE, "clear", **opts))
                self.failure(-2, run_void, SAMPLE, "zero", **opts)
                self.failure(-2, run_i64, SAMPLE, "clear", **opts)
                self.failure(-3, run_i64, b"bad", "zero", **opts)
                self.failure(-7, run_void, SAMPLE, "spin", mode=mode, timeout_ms=200)
                self.assertEqual(run_i64(SAMPLE, "two", 40, 2, **opts), 42)

    def test_sandbox_policy(self):
        importing = Path(os.environ["CFJIT_IMPORT"]).read_bytes()
        opts = dict(mode="sandbox", timeout_ms=5000)
        self.failure(-8, run_i64, importing, "compute", 1, **opts)
        self.failure(-4, run_i64, PLUGIN, "quit", 0, **opts)
        self.failure(-5, run_i64, SAMPLE, "big", heap_mb=1, **opts)
        self.assertEqual(run_i64(SAMPLE, "big", heap_mb=8, **opts), 7)

    def test_worker(self):
        opts = dict(mode="worker", timeout_ms=5000)
        self.failure(-6, run_void, SAMPLE, "clear", exe="/dev/null/cfjit", **opts)
        self.failure(-4, run_i64, PLUGIN, "quit", 0, **opts)
        machine = {"x86_64": 62, "aarch64": 183, "riscv64": 243}[platform.machine()]
        self.failure(-5, run_i64, PLUGIN, "stop_child", machine, **opts)
        self.assertIsNone(run_void(PLUGIN, "check_eight", *DIGITS, **opts))
        with Context() as ctx:
            ctx.load(PLUGIN)
            self.assertEqual(ctx.call_i64("bump", 10), 10)
            for _ in range(2):
                self.assertEqual(run_i64(PLUGIN, "bump", 3, **opts), 3)
            self.assertEqual(ctx.call_i64("bump", 0), 10)

    def test_standard_output(self):
        # Capture fd 1, which is inherited by the worker independently of Python.
        for mode, expected in (("worker", b"i64 999\n"), ("sandbox", b"")):
            with os.fdopen(os.memfd_create("cfjit-output"), "w+b") as output:
                saved = os.dup(1)
                try:
                    os.dup2(output.fileno(), 1)
                    result = run_i64(PLUGIN, "noisy", 42, mode=mode, timeout_ms=5000)
                finally:
                    os.dup2(saved, 1)
                    os.close(saved)
                self.assertEqual(result, 42)
                output.seek(0)
                self.assertEqual(output.read(), expected)

    def test_concurrent(self):
        def run(i):
            return run_i64(SAMPLE, "two", i, -10, mode=MODES[i % 2], timeout_ms=5000)

        with ThreadPoolExecutor(4) as pool:
            self.assertEqual(list(pool.map(run, range(8))), list(range(-10, -2)))


if __name__ == "__main__":
    unittest.main()
