# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma_guest

import vesper.radeon.sdma

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_guest_mode() -> i64
end fn

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_guest_emit(index: i64, value: i64) -> i64
end fn

# SDM1 emits two logical packets. SDM2 emits a GPU virtual packet followed
# by the three matching descriptors for each slot. Query the selector once.
fn main() -> i64
  let mode = exec_anomalous_vesper_radeon_sdma_guest_mode()
  let mut words = 8
  if mode == 6 then
    words = 20
  else
    if mode != 5 then return 1 end if
  end if
  let mut slot: i64 = 0
  while slot < 2 do
    let mut source = exec_anomalous_vesper_radeon_sdma_logical(slot, 0)
    let mut destination = exec_anomalous_vesper_radeon_sdma_logical(slot, 1)
    let mut commands = exec_anomalous_vesper_radeon_sdma_logical(slot, 2)
    if mode == 6 then
      source = exec_anomalous_vesper_radeon_sdma_translate(slot, 0, source, 3145728, 1)
      destination = exec_anomalous_vesper_radeon_sdma_translate(slot, 1, destination, 3145728, 2)
      commands = exec_anomalous_vesper_radeon_sdma_translate(slot, 2, commands, 4096, 1)
    end if
    let mut index: i64 = 0
    while index < words do
      let mut word: i64 = -1
      if index < 8 then
        word = exec_anomalous_vesper_radeon_sdma_word(index, source, destination, 3145728, commands)
      else
        word = exec_anomalous_vesper_radeon_sdma_mapping_word(slot, index - 8)
      end if
      if word < 0 then return 1 end if
      if exec_anomalous_vesper_radeon_sdma_guest_emit(slot * words + index, word) != 1 then return 2 end if
      index = index + 1
    end while
    slot = slot + 1
  end while
  return 0
end fn
