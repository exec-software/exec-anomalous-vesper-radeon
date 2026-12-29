#!/usr/bin/env python3
# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
"""Check guest replay after a lost fence, GPU unmap or CPU unmap confirmation."""
import importlib.util
import json
import os
from pathlib import Path
import struct
import sys

spec = importlib.util.spec_from_file_location("bridge", Path("scripts/uniscreen-queue.py"))
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)
guest = bridge.uniscreen


def exec_anomalous_vesper_radeon_sdma_recovery(vm, prefix, queue=None):
    def capture(name, *marks):
        mode = "radeon" if queue else "cpu"
        return vm.screen(f"{prefix}-{mode}-{name}", *marks)

    def check_response(sequence, status):
        header = struct.unpack("<3I", os.pread(fd, 12, 16))
        # Frame two must never acquire a successful completion receipt.
        if os.pread(fd, 8, 88) != struct.pack("<2I", 1, 1):
            raise RuntimeError("lost or incorrectly advanced SDMA receipt")
        if guest_va and os.pread(fd, 8, 144) != struct.pack("<Q", 0x200904000):
            raise RuntimeError("lost or incorrectly advanced SDMA command page")
        if header != (sequence, sequence, status) or os.pread(fd, len(first), 32768) != first:
            raise RuntimeError(f"unexpected SDMA response or changed RGB payload at {header}")

    vm.frame()
    first = capture("desktop", guest.first_card, guest.workspace_tab)
    if queue:
        process, fd, _ = queue
        guest_va = os.pread(fd, 4, 28) == b"SDM2"
        check_response(1, 1)
    vm.key("tab")
    if queue:
        vm.wait('"event":"workspace.queue_retired"')
        if process.wait(timeout=15) != 1:
            raise RuntimeError("the renderer must exit on unconfirmed SDMA completion or revocation")
        check_response(2, 2)
    tab = (518, 31, 0xAA4635)
    frames = [first, capture("replay", tab, guest.first_card)]
    vm.key("s")
    frames.append(capture("settings", (213, 184, 0xB74A37), (228, 184, 0x33312E)))
    vm.key("esc")
    frames.append(capture("dismiss", tab, guest.first_card))
    vm.key("tab")
    frames.append(capture("return", guest.first_card, guest.workspace_tab))
    vm.key("q", frames=0)
    vm.wait('"resources_restored":true')
    if queue:
        check_response(2, 2)
        events = [json.loads(line) for line in vm.log.read_text().splitlines()
                  if '"event":"workspace.queue_' in line]
        if ([event["event"] for event in events] != [
                "workspace.queue_ready", "workspace.queue_complete", "workspace.queue_retired"]
                or events[1]["sequence"] != 1 or events[1]["sdma_slot"] != 0
                or (guest_va and events[1].get("sdma_ib") != 0x200904000)
                or events[2]["reason"] != "refused"):
            raise RuntimeError(f"unexpected queue lifecycle {events}")
    return frames


if __name__ == "__main__":
    binary = Path(sys.argv[1])
    prefix = {
        "queue-fence-test": "sdma",
        "queue-revoke-test": "sdma-revoke",
        "queue-cpu-revoke-test": "sdma-cpu-revoke",
    }[binary.name]
    with guest.boot(bridge.image) as vm:
        expected = exec_anomalous_vesper_radeon_sdma_recovery(vm, prefix)
    with bridge.exec_anomalous_uniscreen_queue_renderer(binary, "smoke") as queue:
        with bridge.exec_anomalous_uniscreen_queue_boot(queue[1]) as vm:
            if exec_anomalous_vesper_radeon_sdma_recovery(vm, prefix, queue) != expected:
                raise RuntimeError("SDMA refusal scanout differs from the CPU desktop")
    print("SDMA refusal preserved the last payload and matched five CPU scanouts")
