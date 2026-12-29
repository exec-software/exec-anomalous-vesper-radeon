# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
"""Exercise the queue executable with isolated, ephemeral Linux descriptors."""
from contextlib import contextmanager
import fcntl
import os
import struct
import subprocess
import sys
import time
import unittest

mode, binary = sys.argv[1:]
reference = mode == "reference"
sdma = mode == "sdma-smoke"
tag = b"SDM1" if sdma else bytes(4)
extent = 4 * 1024 * 1024
seals = fcntl.F_SEAL_GROW | fcntl.F_SEAL_SHRINK | fcntl.F_SEAL_SEAL
frame = 32768
colour = b"\x14\x2a\x95"
rectangle = struct.pack("<4h3sB", 0, 0, 1024, 768, colour, 0)


@contextmanager
def region(size=extent, seal=seals):
    fd = os.memfd_create("queue-test", os.MFD_CLOEXEC | os.MFD_ALLOW_SEALING)
    try:
        os.ftruncate(fd, size)
        fcntl.fcntl(fd, fcntl.F_ADD_SEALS, seal)
        yield fd
    finally:
        os.close(fd)


def transfer(sequence):
    slot = (sequence - 1) & 1
    return [sequence, slot, 1, 0x2fffff, 0, 0x10000000, 0, 0x20000000 + slot * 0x400000, 0, 0]


def submit(fd, sequence, records, ops=1, layers=0, blur=0, length=None, packet=None):
    if sdma:
        os.pwrite(fd, struct.pack("<10I", *(transfer(sequence) if packet is None else packet)), 48)
    os.pwrite(fd, records, 4096)
    size = len(records) if length is None else length
    os.pwrite(fd, struct.pack("<4I", ops, layers, blur, size), 32)
    os.pwrite(fd, struct.pack("<I", sequence), 16)


class Queue(unittest.TestCase):
    def test_offline(self):
        # No device may be announced for an unsafe mapping, stale queue
        # or software GL context in hardware mode.
        for size, seal, dirty in [(extent - 4, seals, 0), (extent, 0, 0),
                                  (extent, seals, 1), (extent, seals, 0)]:
            with self.subTest(size=size, seal=seal, dirty=dirty), region(size, seal) as fd:
                os.pwrite(fd, struct.pack("<I", dirty), 16)
                result = subprocess.run([binary, "queue", str(fd)], pass_fds=(fd,),
                                        env=dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1"),
                                        capture_output=True, timeout=15)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertEqual(os.pread(fd, 16, 0), bytes(16))
                self.assertEqual(result.stdout, b"")
                if size == extent and seal == seals and not dirty:
                    self.assertIn(b"renderer unavailable", result.stderr)
                else:
                    self.assertIn(b"size-sealed", result.stderr)

    @contextmanager
    def online(self):
        env = dict(os.environ, ANOMALOUS_RADEON_QUEUE_VERIFY="1")
        if reference:
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        backend = "queue-reference" if reference else "queue"
        with region() as fd, subprocess.Popen([binary, backend, str(fd)], pass_fds=(fd,),
                                              env=env, stdout=subprocess.PIPE,
                                              stderr=subprocess.PIPE) as process:
            try:
                self.await_word(process, fd, 0, 0x31515256)
                self.assertEqual(os.pread(fd, 44, 4), struct.pack(
                    "<3I", 1, extent, 4 if reference else 3) + bytes(12) + tag + bytes(16))
                yield process, fd
            finally:
                if process.poll() is None:
                    process.kill()
                process.wait(timeout=5)

    def await_word(self, process, fd, offset, value):
        deadline = time.monotonic() + 15
        while os.pread(fd, 4, offset) != struct.pack("<I", value):
            if process.poll() is not None:
                self.fail(process.stderr.read())
            if time.monotonic() > deadline:
                self.fail(f"timed out waiting for {value} at {offset}")
            time.sleep(0.001)

    @unittest.skipUnless(mode == "sdma-smoke", "dedicated SDMA host only")
    def test_sdma_lifetime(self):
        with self.online() as (process, fd):
            for index in range(1, 5):
                value = bytes([index, 101, 255-index])
                command = struct.pack("<4h3sB", 0, 0, 1024, 768, value, 0)
                submit(fd, index, command)
                self.await_word(process, fd, 20, index)
                self.assertEqual(os.pread(fd, 4, 24), struct.pack("<I", 1))
                self.assertTrue(os.pread(fd, 1024 * 768 * 3, frame) == value * (1024 * 768))
                self.assertEqual(os.pread(fd, 8, 88), struct.pack("<2I", index, 1 + ((index - 1) & 1)))
            process.terminate()
            _, err = process.communicate(timeout=5)
            self.assertEqual(process.returncode, 0, err)
            self.assertIn(b"Vesper SDMA guarded arena, per-copy mappings enabled", err)
            self.assertIn(b"Vesper SDMA 6.1.1 ready, two full copies verified", err)
            self.assertIn(b"Vesper SDMA completed 6 copies", err)
            self.assertIn(b"Vesper SDMA teardown complete", err)

    @unittest.skipUnless(sdma, "dedicated SDMA host only")
    def test_sdma_rejects_unbound_commands(self):
        for index in range(13):
            with self.subTest(index=index), self.online() as (process, fd):
                words = transfer(1)
                if index < 10:
                    words[index] ^= 1
                elif index == 10:
                    words[3] = 4095  # Fixture size cannot qualify a frame.
                elif index == 11:
                    os.pwrite(fd, bytes(4), 28)
                else:
                    os.pwrite(fd, struct.pack("<2I", 1, 1), 88)
                os.pwrite(fd, b"kept", frame)
                submit(fd, 1, rectangle, packet=words)
                _, err = process.communicate(timeout=15)
                self.assertEqual(process.returncode, 1, err)
                self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 1, 2))
                self.assertEqual(os.pread(fd, 4, frame), b"kept")
                self.assertIn(b"Vesper SDMA completed 2 copies", err)
                self.assertIn(b"Vesper SDMA teardown complete", err)

    def test_scanout(self):
        with self.online() as (process, fd):
            top = struct.pack("<4h3sB", 0, 0, 1024, 1, b"RGB", 0)
            submit(fd, 1, rectangle + top, ops=2)
            self.await_word(process, fd, 20, 1)
            self.assertEqual(os.pread(fd, 4, 24), struct.pack("<I", 1))
            expected = b"RGB" * 1024 + colour * (767 * 1024)
            self.assertTrue(os.pread(fd, len(expected), frame) == expected)
            submit(fd, 2, rectangle)
            self.await_word(process, fd, 20, 2)
            self.assertTrue(os.pread(fd, len(expected), frame) == colour * (768 * 1024))
            # Replaying an earlier number must retire the queue without a redraw.
            submit(fd, 1, top)
            out, err = process.communicate(timeout=5)
            self.assertEqual(process.returncode, 1, err)
            self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 1, 2))
            self.assertEqual(os.pread(fd, 3, frame), colour)
            self.assertEqual(out, b"Vesper queue ready\n")
            self.assertIn(b"Vesper queue verified sequence 1", err)
            self.assertIn(b"Vesper queue verified sequence 2", err)

    def test_refusals(self):
        glyph = struct.pack("<4h3sB", 10, 48, 96, 168, colour, ord("A"))
        for name, sequence, records, fields in [
                ("gap", 2, rectangle, {}),
                ("count", 1, rectangle, {"ops": 0xffffffff}),
                ("size", 1, rectangle, {"length": 13}),
                ("blur", 1, rectangle, {"blur": 1}),
                ("tag", 1, rectangle[:-1] + b"\x7f", {}),
                ("tiles", 1, rectangle * 86, {"ops": 86}),
                ("atlas", 1, glyph * 71, {"ops": 71})]:
            with self.subTest(name=name), self.online() as (process, fd):
                os.pwrite(fd, b"keep", frame)
                submit(fd, sequence, records, **fields)
                _, err = process.communicate(timeout=15)
                self.assertEqual(process.returncode, 1, err)
                self.assertIn(b"work budget" if name in ("tiles", "atlas") else b"invalid request", err)
                self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", sequence, 2))
                self.assertEqual(os.pread(fd, 4, frame), b"keep")


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
