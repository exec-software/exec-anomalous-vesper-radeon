# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma_entry

import vesper.radeon
import vesper.radeon.sdma
import vesper.radeon.sdma_transfer

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_input(index: i64) -> i64
end fn

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_emit(index: i64, value: i64) -> i64
end fn

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_operate(action: i64, slot: i64) -> i64
end fn

# Only the adapter sees handles and CPU pointers. A failed operation may
# require releases, but those releases can never turn failure into success.
fn exec_anomalous_vesper_radeon_sdma_transfer(
  completed: i64,
  ticket: i64,
  bytes: i64,
  slot: i64
) -> i64
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(completed, ticket, bytes, slot) != 1 then return 2 end if
  let mut action: i64 = 1
  let mut rollback: i64 = 0
  while action > 0 do
    let result = exec_anomalous_vesper_radeon_sdma_operate(action, slot)
    action = exec_anomalous_vesper_radeon_sdma_transfer_next(action, result, rollback)
    if result != 1 then rollback = 1 end if
  end while
  if action != 0 then return 4 end if
  return 0
end fn

# Inputs are an immutable snapshot. Only transfer mode can issue operations.
# The adapter must discard partial plans or staged pixels on failure.
fn main() -> i64
  let device = exec_anomalous_vesper_radeon_probe(
    exec_anomalous_vesper_radeon_sdma_input(0), exec_anomalous_vesper_radeon_sdma_input(1),
    exec_anomalous_vesper_radeon_sdma_input(2), exec_anomalous_vesper_radeon_sdma_input(3),
    exec_anomalous_vesper_radeon_sdma_input(4), exec_anomalous_vesper_radeon_sdma_input(5))
  let reason = exec_anomalous_vesper_radeon_sdma_profile(device,
    exec_anomalous_vesper_radeon_sdma_input(6), exec_anomalous_vesper_radeon_sdma_input(7),
    exec_anomalous_vesper_radeon_sdma_input(8), exec_anomalous_vesper_radeon_sdma_input(9))
  let mode = exec_anomalous_vesper_radeon_sdma_input(14)
  if mode != 3 then
    if reason != 0 then return 1 end if
  end if
  let src = exec_anomalous_vesper_radeon_sdma_input(10)
  let dst = exec_anomalous_vesper_radeon_sdma_input(11)
  let bytes = exec_anomalous_vesper_radeon_sdma_input(12)
  let ib = exec_anomalous_vesper_radeon_sdma_input(13)
  if mode == 3 then
    # Diagnostics cannot carry a packet, a reservation or a transfer.
    if src != 0 then return 2 end if
    if dst != 0 then return 2 end if
    if bytes != 0 then return 2 end if
    if ib != 0 then return 2 end if
    return reason
  end if
  if mode == 2 then
    # Transfer mode reuses the four packet fields for ownership metadata.
    return exec_anomalous_vesper_radeon_sdma_transfer(src, dst, bytes, ib)
  end if
  if mode == 1 then
    # Plan mode uses words 10 and 11 for the reservation base and extent.
    # The planner assigns both command pages. An external IB is invalid.
    if ib != 0 then return 2 end if
    let mut at: i64 = 0
    while at < 36 do
      let value = exec_anomalous_vesper_radeon_sdma_plan_word(at, src, dst, bytes)
      if value < 0 then return 2 end if
      if exec_anomalous_vesper_radeon_sdma_emit(at, value) != 1 then return 3 end if
      at = at + 1
    end while
    return 0
  end if
  if mode != 0 then return 2 end if

  # Before allocating any mappings, the adapter can query admission with
  # a completely empty transfer. Never encode a zero-byte COPY_LINEAR.
  if bytes == 0 then
    if src != 0 then return 2 end if
    if dst != 0 then return 2 end if
    if ib != 0 then return 2 end if
    return 0
  end if
  let mut index: i64 = 0
  while index < 8 do
    let word = exec_anomalous_vesper_radeon_sdma_word(index, src, dst, bytes, ib)
    if word < 0 then return 2 end if
    if exec_anomalous_vesper_radeon_sdma_emit(index, word) != 1 then return 3 end if
    index = index + 1
  end while
  return 0
end fn
