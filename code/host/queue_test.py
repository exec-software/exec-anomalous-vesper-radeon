# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
"""Exercise the queue executable with isolated, ephemeral Linux descriptors."""
from contextlib import contextmanager
import fcntl
from hashlib import sha256
import os
import socket
import struct
import subprocess
import sys
import time
import unittest

mode, binary = sys.argv[1:]
reference = mode == "reference"
guest_va = mode == "sdma-va-smoke"
sdma = guest_va or mode == "sdma-smoke"
tag = b"SDM2" if guest_va else b"SDM1" if sdma else bytes(4)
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
    if guest_va:
        dst = 0x302000 + slot * 0x301000
        ib = 0x904000 + slot * 0x2000
        return [sequence, slot, 1, 0x2fffff, 0, 0x1000, 2, dst, 2, 0,
                0x1000, 2, 0x300000, 1, dst, 2, 0x300000, 2, ib, 2, 4096, 1]
    return [sequence, slot, 1, 0x2fffff, 0, 0x10000000, 0, 0x20000000 + slot * 0x400000, 0, 0]


def ember_tide(phase, light, palette=0):
    return struct.pack("<4h3sB", phase, light, palette, 0, bytes(3), 4)


def submit(fd, sequence, records, ops=1, layers=0, blur=0, length=None, packet=None):
    if sdma:
        words = transfer(sequence) if packet is None else packet
        os.pwrite(fd, struct.pack("<10I", *words[:10]), 48)
        if guest_va:
            os.pwrite(fd, struct.pack("<12I", *words[10:]), 96)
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

    def test_wake_descriptor(self):
        named, peer = socket.socketpair()
        datagram, other = socket.socketpair(type=socket.SOCK_DGRAM)
        with named, peer, datagram, other, socket.socket(socket.AF_UNIX) as idle, region() as fd:
            named.bind(b"")  # Linux assigns a private abstract name.
            inherited = (fd, idle.fileno(), named.fileno(), peer.fileno(), datagram.fileno())
            invalid = [["--wake-fd", str(n)] for n in (1, -1, *inherited)]
            invalid.extend([["--wake-fd"], ["--wake-fd", "bad"],
                            ["--wake-fd", "3", "extra"], ["--other", "3"]])
            for args in invalid:
                with self.subTest(args=args):
                    result = subprocess.run([binary, "queue", str(fd), *args], pass_fds=inherited,
                                            capture_output=True, timeout=5)
                    self.assertEqual(result.returncode, 1, result.stderr)
                    self.assertIn(b"--wake-fd", result.stderr)
                    self.assertEqual(os.pread(fd, 152, 0), bytes(152))
                    self.assertEqual(result.stdout, b"")

    @contextmanager
    def online(self, verify=True, wake=None):
        env = os.environ.copy()
        if verify:
            env["ANOMALOUS_RADEON_QUEUE_VERIFY"] = "1"
        else:
            env.pop("ANOMALOUS_RADEON_QUEUE_VERIFY", None)
        if reference:
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        backend = "queue-reference" if reference else "queue"
        args = [] if wake is None else ["--wake-fd", str(wake.fileno())]
        extra = () if wake is None else (wake.fileno(),)
        with region() as fd, subprocess.Popen([binary, backend, str(fd), *args],
                                              pass_fds=(fd, *extra), env=env,
                                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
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

    def test_wake_publication(self):
        sender, receiver = socket.socketpair()
        with sender, receiver, self.online(wake=sender) as (process, fd):
            sender.close()
            with self.assertRaises(BlockingIOError):
                receiver.recv(1, socket.MSG_DONTWAIT)
            receiver.settimeout(15)
            submit(fd, 1, rectangle)
            self.assertEqual(receiver.recv(2), b"\x01")
            self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 1, 1))
            pixels = colour * (1024 * 768)
            self.assertTrue(os.pread(fd, len(pixels), frame) == pixels)
            if sdma:
                self.assertEqual(os.pread(fd, 8, 88), struct.pack("<2I", 1, 1))
            if guest_va:
                self.assertEqual(os.pread(fd, 8, 144), struct.pack("<Q", 0x200904000))

            submit(fd, 3, rectangle)  # A skipped generation retires the queue.
            self.assertEqual(receiver.recv(2), b"\x01")
            self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 3, 2))
            self.assertTrue(os.pread(fd, len(pixels), frame) == pixels)
            _, err = process.communicate(timeout=5)
            self.assertEqual(process.returncode, 1, err)
            self.assertEqual(receiver.recv(1), b"")

    def test_wake_loss(self):
        for loss in ("full", "closed"):
            sender, receiver = socket.socketpair()
            with self.subTest(loss=loss), sender, receiver, self.online(wake=sender) as (process, fd):
                if loss == "full":
                    sender.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096)
                    # Fill the shared send buffer without making the descriptor
                    # nonblocking. The renderer must bound its own send.
                    with self.assertRaises(BlockingIOError):
                        for _ in range(1024):
                            sender.send(b"x", socket.MSG_DONTWAIT)
                else:
                    receiver.close()
                sender.close()
                # A renderer stuck after its first publication cannot finish a second.
                for sequence in (1, 2):
                    submit(fd, sequence, rectangle)
                    self.await_word(process, fd, 20, sequence)
                    self.assertEqual(os.pread(fd, 4, 24), struct.pack("<I", 1))
                submit(fd, 4, rectangle)
                _, err = process.communicate(timeout=5)
                self.assertEqual(process.returncode, 1, err)
                self.assertIn(b"invalid request", err)
                self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 4, 2))

    @unittest.skipUnless(sdma, "dedicated SDMA host only")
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
                if guest_va:
                    page = 0x200904000 + ((index - 1) & 1) * 0x2000
                    self.assertEqual(os.pread(fd, 8, 144), struct.pack("<Q", page))
            process.terminate()
            _, err = process.communicate(timeout=5)
            self.assertEqual(process.returncode, 0, err)
            if guest_va:
                self.assertIn(b"Vesper SDMA guest VA reserved, relocation disabled", err)
            self.assertIn(b"Vesper SDMA guarded arena, per-copy mappings enabled", err)
            self.assertIn(b"Vesper SDMA Ny lifecycle, per-copy CPU mappings enabled", err)
            self.assertIn(b"Vesper SDMA 6.1.1 ready, two full copies verified", err)
            self.assertIn(b"Vesper SDMA completed 6 copies", err)
            self.assertIn(b"Vesper SDMA teardown complete", err)

    @unittest.skipUnless(sdma, "dedicated SDMA host only")
    def test_sdma_rejects_unbound_commands(self):
        length = len(transfer(1))
        for index in range(length + 3 + int(guest_va)):
            with self.subTest(index=index), self.online() as (process, fd):
                words = transfer(1)
                if index < length:
                    words[index] ^= 1
                elif index == length:
                    words[3] = 4095  # Fixture size cannot qualify a frame.
                elif index == length + 1:
                    os.pwrite(fd, bytes(4), 28)
                elif index == length + 2:
                    os.pwrite(fd, struct.pack("<2I", 1, 1), 88)
                else:
                    os.pwrite(fd, struct.pack("<Q", 0x200904000), 144)
                previous = os.pread(fd, 8, 88), os.pread(fd, 8, 144)
                os.pwrite(fd, b"kept", frame)
                submit(fd, 1, rectangle, packet=words)
                _, err = process.communicate(timeout=15)
                self.assertEqual(process.returncode, 1, err)
                self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 1, 2))
                self.assertEqual(os.pread(fd, 4, frame), b"kept")
                self.assertEqual((os.pread(fd, 8, 88), os.pread(fd, 8, 144)), previous)
                self.assertIn(b"Vesper SDMA completed 2 copies", err)
                self.assertIn(b"Vesper SDMA teardown complete", err)

    @unittest.skipUnless(guest_va, "guest VA host only")
    def test_sdma_rejects_changed_page_receipt(self):
        with self.online() as (process, fd):
            submit(fd, 1, rectangle)
            self.await_word(process, fd, 20, 1)
            self.assertEqual(os.pread(fd, 8, 144), struct.pack("<Q", 0x200904000))
            os.pwrite(fd, struct.pack("<Q", 0x200906000), 144)
            submit(fd, 2, struct.pack("<4h3sB", 0, 0, 1024, 768, b"new", 0))
            _, err = process.communicate(timeout=15)
            self.assertEqual(process.returncode, 1, err)
            self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 2, 2))
            self.assertEqual(os.pread(fd, 8, 88), struct.pack("<2I", 1, 1))
            self.assertTrue(os.pread(fd, 1024 * 768 * 3, frame) == colour * (1024 * 768))
            self.assertIn(b"Vesper SDMA completed 3 copies", err)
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

    def test_ember_tide(self):
        # Verification checks every queued RGB byte against CPU rows. Require
        # visible changes and a repeatable start even if both paths agree.
        with self.online() as (process, fd):
            samples = []
            cases = [(phase, light, palette) for palette in range(3)
                     for light in (0, 1) for phase in (0, 511)]
            for sequence, case in enumerate([*cases, cases[0]], 1):
                submit(fd, sequence, ember_tide(*case))
                self.await_word(process, fd, 20, sequence)
                self.assertEqual(os.pread(fd, 4, 24), struct.pack("<I", 1))
                samples.append(sha256(os.pread(fd, 1024 * 768 * 3, frame)).digest())
            self.assertEqual(len(set(samples[:-1])), len(cases))
            self.assertEqual(samples[0], samples[-1])

    def test_rgb_word_boundaries(self):
        # Each four-pixel group crosses three queue words. Give each pixel
        # a distinct colour at both edges of adjacent rows and both ends
        # of the frame. The expected image uses only RGB byte offsets.
        guard = bytes(range(41, 73))
        end = frame + 1024 * 768 * 3
        for verify in (False, True):
            with self.subTest(verify=verify), self.online(verify) as (process, fd):
                os.pwrite(fd, guard, frame - len(guard))
                os.pwrite(fd, guard, end)
                for sequence, width in enumerate((4, 8, 4), 1):
                    records = [rectangle]
                    expected = bytearray(colour * (1024 * 768))
                    for y in (0, 1, 766, 767):
                        for start in (0, 1024 - width):
                            for x in range(start, start + width):
                                rgb = bytes((x & 255, y & 255, (17 * x + 31 * y + sequence) & 255))
                                records.append(struct.pack("<4h3sB", x, y, x + 1, y + 1, rgb, 0))
                                offset = (y * 1024 + x) * 3
                                expected[offset:offset + 3] = rgb
                    submit(fd, sequence, b"".join(records), ops=len(records))
                    self.await_word(process, fd, 20, sequence)
                    self.assertEqual(os.pread(fd, 4, 24), struct.pack("<I", 1))
                    self.assertEqual(os.pread(fd, len(guard), frame - len(guard)), guard)
                    self.assertEqual(os.pread(fd, len(guard), end), guard)
                    self.assertTrue(os.pread(fd, len(expected), frame) == expected,
                                    f"incorrect RGB output for sequence {sequence}, width {width}")
                # Retire with a skipped sequence so both modes have flushed their logs.
                submit(fd, 5, rectangle)
                _, err = process.communicate(timeout=5)
                self.assertEqual(process.returncode, 1, err)
                self.assertEqual(os.pread(fd, 8, 20), struct.pack("<2I", 5, 2))
                self.assertTrue(os.pread(fd, len(expected), frame) == expected)
                self.assertIn(b"Vesper queue final paint packs RGB8", err)
                self.assertEqual(err.count(b"Vesper queue verified sequence "), 3 if verify else 0)

    def test_refusals(self):
        tide = ember_tide(0, 0)
        group = struct.pack("<5HBx", 0, 0, 0, 1024, 768, 255)
        glyph = struct.pack("<4h3sB", 10, 48, 96, 168, colour, ord("A"))
        for name, sequence, records, fields in [
                ("gap", 2, rectangle, {}),
                ("count", 1, rectangle, {"ops": 0xffffffff}),
                ("size", 1, rectangle, {"length": 13}),
                ("blur", 1, rectangle, {"blur": 1}),
                ("tag", 1, rectangle[:-1] + b"\x7f", {}),
                ("tide-phase", 1, ember_tide(512, 0), {}),
                ("tide-theme", 1, ember_tide(0, 2), {}),
                ("tide-negative-palette", 1, ember_tide(0, 0, -1), {}),
                ("tide-unknown-palette", 1, ember_tide(0, 0, 3), {}),
                ("tide-reserved", 1, tide[:6] + b"\x01" + tide[7:], {}),
                ("tide-colour", 1, tide[:8] + colour + tide[11:], {}),
                ("tide-layer", 1, group + tide, {"layers": 1}),
                ("tide-late", 1, rectangle + tide, {"ops": 2}),
                ("tide-twice", 1, tide * 2, {"ops": 2}),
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
