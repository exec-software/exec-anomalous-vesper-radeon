# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma_entry

import vesper.radeon
import vesper.radeon.sdma

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_input(index: i64) -> i64
end fn

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_emit(index: i64, value: i64) -> i64
end fn

# The adapter supplies an immutable snapshot. It must discard any partial
# response and may submit only after a successful return from this entry.
fn main() -> i64
  let device = exec_anomalous_vesper_radeon_probe(
    exec_anomalous_vesper_radeon_sdma_input(0), exec_anomalous_vesper_radeon_sdma_input(1),
    exec_anomalous_vesper_radeon_sdma_input(2), exec_anomalous_vesper_radeon_sdma_input(3),
    exec_anomalous_vesper_radeon_sdma_input(4), exec_anomalous_vesper_radeon_sdma_input(5))
  let admitted = exec_anomalous_vesper_radeon_sdma_admit(device,
    exec_anomalous_vesper_radeon_sdma_input(6), exec_anomalous_vesper_radeon_sdma_input(7),
    exec_anomalous_vesper_radeon_sdma_input(8), exec_anomalous_vesper_radeon_sdma_input(9))
  if admitted != 1 then return 1 end if

  let src = exec_anomalous_vesper_radeon_sdma_input(10)
  let dst = exec_anomalous_vesper_radeon_sdma_input(11)
  let bytes = exec_anomalous_vesper_radeon_sdma_input(12)
  let ib = exec_anomalous_vesper_radeon_sdma_input(13)
  let mode = exec_anomalous_vesper_radeon_sdma_input(14)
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
