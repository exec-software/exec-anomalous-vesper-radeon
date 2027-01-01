# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# The privileged owner holds both reservations and a live exclusion fence.
# No address returned by this module may be programmed by a caller.
module vesper.radeon.resize

import vesper.radeon
import vesper.radeon.rebar

const resize_limit: i64 = 0x10000000000000
const resize_mib: i64 = 1048576

# Only one 52-bit parent window. Never add an unchecked base and length.
fn resize_fits(base: i64, bytes: i64, parent: i64, span: i64) -> i64
  if parent < resize_mib then return 0 end if
  if parent >= resize_limit then return 0 end if
  if span <= 0 then return 0 end if
  if span > resize_limit - parent then return 0 end if
  if parent % resize_mib != 0 then return 0 end if
  if span % resize_mib != 0 then return 0 end if
  if bytes <= 0 then return 0 end if
  if bytes > span then return 0 end if
  if base < parent then return 0 end if
  if base - parent > span - bytes then return 0 end if
  if base % bytes != 0 then return 0 end if
  return 1
end fn

# Require the exact requested growth, the original hardware readback and
# the original resource manager assignment. Both reservations must stay
# pinned. Permit disjoint relocation or growth at the same base.
pub fn exec_anomalous_vesper_radeon_resize_target(
  device: i64, bar: i64, sizes: i64, programmed: i64, assigned: i64,
  prefetch64: i64, required_bytes: i64, approved_bytes: i64,
  approved_base: i64, assigned_base: i64, hardware_base: i64,
  parent: i64, span: i64
) -> i64
  if programmed < 0 then return -1 end if
  if required_bytes <= assigned then return -1 end if
  if hardware_base != assigned_base then return -1 end if
  let target = exec_anomalous_vesper_radeon_rebar_plan(device, bar, sizes,
    programmed, assigned, prefetch64, required_bytes, approved_bytes)
  if target < 0 then return -1 end if
  if approved_bytes != (resize_mib << target) then return -1 end if
  if resize_fits(assigned_base, assigned, parent, span) != 1 then return -1 end if
  if resize_fits(approved_base, approved_bytes, parent, span) != 1 then return -1 end if
  if assigned_base > approved_base then
    if assigned_base - approved_base < approved_bytes then return -1 end if
  end if
  if approved_base > assigned_base then
    if approved_base - assigned_base < assigned then return -1 end if
  end if
  return target
end fn

pub const exec_anomalous_vesper_radeon_resize_unknown: i64 = 0
pub const exec_anomalous_vesper_radeon_resize_original_on: i64 = 1
pub const exec_anomalous_vesper_radeon_resize_original_off: i64 = 2
pub const exec_anomalous_vesper_radeon_resize_target_off: i64 = 3
pub const exec_anomalous_vesper_radeon_resize_target_on: i64 = 4
pub const exec_anomalous_vesper_radeon_resize_partial_off: i64 = 5

# Preconditions: both endpoints passed resize_target and the owner still
# controls this exact function and both reservations. Only a disabled
# endpoint can be recovered from a mix of original and proposed fields.
pub fn exec_anomalous_vesper_radeon_resize_readback(
  command: i64, programmed: i64, hardware_base: i64, assigned_base: i64,
  assigned_bytes: i64, original: i64, old_base: i64, old_bytes: i64,
  target: i64, new_base: i64, new_bytes: i64
) -> i64
  if command != 0x0400 then
    if command != 0x0402 then return exec_anomalous_vesper_radeon_resize_unknown end if
  end if
  if programmed != original then
    if programmed != target then return exec_anomalous_vesper_radeon_resize_unknown end if
  end if
  if hardware_base != old_base then
    if hardware_base != new_base then return exec_anomalous_vesper_radeon_resize_unknown end if
  end if
  if assigned_bytes == old_bytes then
    if assigned_base != old_base then return exec_anomalous_vesper_radeon_resize_unknown end if
    if programmed == original then
      if hardware_base == old_base then
        if command == 0x0402 then return exec_anomalous_vesper_radeon_resize_original_on end if
        return exec_anomalous_vesper_radeon_resize_original_off
      end if
    end if
  else
    if assigned_bytes != new_bytes then return exec_anomalous_vesper_radeon_resize_unknown end if
    if assigned_base != new_base then return exec_anomalous_vesper_radeon_resize_unknown end if
    if programmed == target then
      if hardware_base == new_base then
        if command == 0x0402 then return exec_anomalous_vesper_radeon_resize_target_on end if
        return exec_anomalous_vesper_radeon_resize_target_off
      end if
    end if
  end if
  if command == 0x0400 then return exec_anomalous_vesper_radeon_resize_partial_off end if
  return exec_anomalous_vesper_radeon_resize_unknown
end fn
