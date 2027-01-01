# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.resize_smoke

import vesper.radeon
import vesper.radeon.resize

const old_size: i64 = 0x10000000
const new_size: i64 = 0x1000000000
const old_base: i64 = 0x2000000000
const new_base: i64 = 0x3000000000
const window: i64 = 0x2000000000

fn proposal(before: i64, after: i64, parent: i64, span: i64) -> i64
  return exec_anomalous_vesper_radeon_resize_target(
    exec_anomalous_vesper_radeon_reference_device, 0, 0x1ff00, 8, old_size,
    1, 0x900000000, new_size, after, before, before, parent, span)
end fn

fn main() -> i64
  if proposal(old_base, new_base, old_base, window) != 16 then return 1 end if
  if proposal(old_base, old_base, old_base, window) != 16 then return 2 end if
  if proposal(new_base, old_base, old_base, window) != 16 then return 3 end if
  if proposal(old_base + old_size, old_base, old_base, window) != -1 then return 4 end if
  if proposal(old_base, new_base, old_base, window - 1048576) != -1 then return 5 end if
  if proposal(old_base, new_base, old_base, 9223372036854775807) != -1 then return 6 end if
  if proposal(old_base, new_base, 0, window) != -1 then return 7 end if
  if proposal(old_base, new_base, old_base - 1, window + 1048576) != -1 then return 8 end if
  if proposal(old_base, new_base, old_base, window + 1) != -1 then return 9 end if
  if proposal(old_base + 4096, new_base, old_base, window) != -1 then return 10 end if
  if proposal(old_base, 9223372036854775807, old_base, window) != -1 then return 11 end if
  if proposal(-1, new_base, old_base, window) != -1 then return 12 end if
  let edge: i64 = 0x10000000000000 - window
  if proposal(edge, edge + new_size, edge, window) != 16 then return 13 end if
  if proposal(edge, edge + new_size, edge, window + 1048576) != -1 then return 14 end if

  # Exhaust both decode states and all endpoint combinations for the
  # controller's size, its base and the resource manager's assignment.
  let mut i: i64 = 0
  while i < 16 do
    let mut command: i64 = 0x0400
    let mut encoding: i64 = 8
    let mut hardware = old_base
    let mut assigned = old_base
    let mut bytes = old_size
    if (i & 8) != 0 then command = 0x0402 end if
    if (i & 4) != 0 then encoding = 16 end if
    if (i & 2) != 0 then hardware = new_base end if
    if (i & 1) != 0 then
      assigned = new_base
      bytes = new_size
    end if
    let mut expected = exec_anomalous_vesper_radeon_resize_partial_off
    if i >= 8 then expected = exec_anomalous_vesper_radeon_resize_unknown end if
    if i == 0 then expected = exec_anomalous_vesper_radeon_resize_original_off end if
    if i == 7 then expected = exec_anomalous_vesper_radeon_resize_target_off end if
    if i == 8 then expected = exec_anomalous_vesper_radeon_resize_original_on end if
    if i == 15 then expected = exec_anomalous_vesper_radeon_resize_target_on end if
    let result = exec_anomalous_vesper_radeon_resize_readback(command, encoding, hardware,
      assigned, bytes, 8, old_base, old_size, 16, new_base, new_size)
    if result != expected then return 15 end if
    i = i + 1
  end while
  return 0
end fn
