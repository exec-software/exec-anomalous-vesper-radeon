# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma_guest

import vesper.radeon.sdma

@interop("host")
fn exec_anomalous_vesper_radeon_sdma_guest_emit(index: i64, value: i64) -> i64
end fn

# These offsets belong exclusively to the guest's logical copy layout.
# No host or PCI address is supplied to the unprivileged workspace.
fn main() -> i64
  let mut slot: i64 = 0
  while slot < 2 do
    let destination = 0x20000000 + slot * 0x400000
    let commands = 0x30000000 + slot * 4096
    let mut index: i64 = 0
    while index < 8 do
      let word = exec_anomalous_vesper_radeon_sdma_word(index, 0x10000000, destination, 3145728, commands)
      if word < 0 then return 1 end if
      if exec_anomalous_vesper_radeon_sdma_guest_emit(slot * 8 + index, word) != 1 then return 2 end if
      index = index + 1
    end while
    slot = slot + 1
  end while
  return 0
end fn
