# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma

import vesper.radeon

# Profile reasons are private to the hosted driver. Zero means only that
# this snapshot is compatible. It confers no mappings or submission rights.
pub fn exec_anomalous_vesper_radeon_sdma_profile(
  probe_result: i64,
  ip_discovery_version: i64,
  rings: i64,
  start_alignment_bytes: i64,
  size_alignment_bytes: i64
) -> i64
  if probe_result == exec_anomalous_vesper_radeon_unstable then return 10 end if
  if probe_result == exec_anomalous_vesper_radeon_memory_disabled then return 11 end if
  if probe_result != exec_anomalous_vesper_radeon_reference_device then return 12 end if
  if ip_discovery_version != 0x060101 then return 13 end if
  if rings <= 0 then return 14 end if
  if rings > 0xffffffff then return 14 end if
  if (rings & 1) == 0 then return 14 end if
  if start_alignment_bytes <= 0 then return 15 end if
  if 4096 % start_alignment_bytes != 0 then return 15 end if
  if size_alignment_bytes <= 0 then return 16 end if
  if 32 % size_alignment_bytes != 0 then return 16 end if
  return 0
end fn

# One COPY_LINEAR and one padding NOP on ring zero. The caller must own
# all three mappings for the entire job.
pub fn exec_anomalous_vesper_radeon_sdma_admit(
  probe_result: i64,
  ip_discovery_version: i64,
  rings: i64,
  start_alignment_bytes: i64,
  size_alignment_bytes: i64
) -> i64
  if exec_anomalous_vesper_radeon_sdma_profile(probe_result, ip_discovery_version, rings, start_alignment_bytes, size_alignment_bytes) != 0 then return 0 end if
  return 1
end fn

# Check the inclusive start against the exclusive limit minus length.
# This keeps subsequent end calculations inside the 48-bit aperture.
fn exec_anomalous_vesper_radeon_sdma_range(address: i64, length: i64) -> i64
  if address <= 0 then return 0 end if
  if (address & 4095) != 0 then return 0 end if
  if address > 0x1000000000000 - length then return 0 end if
  return 1
end fn

fn exec_anomalous_vesper_radeon_sdma_overlap(a: i64, a_length: i64, b: i64, b_length: i64) -> i64
  if a >= b + b_length then return 0 end if
  if b >= a + a_length then return 0 end if
  return 1
end fn

pub fn exec_anomalous_vesper_radeon_sdma_word(
  index: i64,
  src: i64,
  dst: i64,
  bytes: i64,
  ib: i64
) -> i64
  if index < 0 then return -1 end if
  if index >= 8 then return -1 end if
  if bytes != 4096 then
    if bytes != 3145728 then return -1 end if
  end if
  if exec_anomalous_vesper_radeon_sdma_range(src, bytes) == 0 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_range(dst, bytes) == 0 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_range(ib, 4096) == 0 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_overlap(src, bytes, dst, bytes) != 0 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_overlap(ib, 4096, src, bytes) != 0 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_overlap(ib, 4096, dst, bytes) != 0 then return -1 end if

  if index == 0 then return 1 end if
  if index == 1 then return bytes - 1 end if
  if index == 2 then return 0 end if
  if index == 3 then return src & 0xffffffff end if
  if index == 4 then return src >> 32 end if
  if index == 5 then return dst & 0xffffffff end if
  if index == 6 then return dst >> 32 end if
  return 0
end fn

# The reservation contains three frames and two command pages. Leave an
# unmapped page on each end and between every pair of buffers. Derive the
# mappings and the command words from the same checked reservation.
fn exec_anomalous_vesper_radeon_sdma_plan_address(base: i64, role: i64, frame: i64) -> i64
  let page = 4096
  if role < 3 then return base + page + role * (frame + page) end if
  return base + page + 3 * (frame + page) + (role - 3) * (page + page)
end fn

# Words 0..19 describe source, two destinations, then two command pages.
# Each record is [address low, address high, length, access]. Access 1
# permits reads and 2 permits writes. Words 20..35 encode the two copies.
pub fn exec_anomalous_vesper_radeon_sdma_plan_word(
  index: i64,
  base: i64,
  extent: i64,
  frame: i64
) -> i64
  if index < 0 then return -1 end if
  if index >= 36 then return -1 end if
  if frame != 3145728 then return -1 end if
  if extent != 3 * frame + 8 * 4096 then return -1 end if
  if exec_anomalous_vesper_radeon_sdma_range(base, extent) == 0 then return -1 end if
  if index < 20 then
    let role = index >> 2
    let field = index & 3
    let address = exec_anomalous_vesper_radeon_sdma_plan_address(base, role, frame)
    if field == 0 then return address & 0xffffffff end if
    if field == 1 then return address >> 32 end if
    if field == 2 then
      if role < 3 then return frame end if
      return 4096
    end if
    if role == 1 then return 2 end if
    if role == 2 then return 2 end if
    return 1
  end if

  let slot = (index - 20) >> 3
  let src = exec_anomalous_vesper_radeon_sdma_plan_address(base, 0, frame)
  let dst = exec_anomalous_vesper_radeon_sdma_plan_address(base, 1 + slot, frame)
  let ib = exec_anomalous_vesper_radeon_sdma_plan_address(base, 3 + slot, frame)
  return exec_anomalous_vesper_radeon_sdma_word((index - 20) & 7, src, dst, frame, ib)
end fn

# The three active roles are the source, destination and command page.
# SDM1 uses their logical starts directly. SDM2 translates byte spans
# within these same ranges before the guest encodes the copy.
pub fn exec_anomalous_vesper_radeon_sdma_logical(slot: i64, role: i64) -> i64
  if slot < 0 then return -1 end if
  if slot > 1 then return -1 end if
  if role == 0 then return 0x10000000 end if
  if role == 1 then return 0x20000000 + slot * 0x400000 end if
  if role == 2 then return 0x30000000 + slot * 4096 end if
  return -1
end fn

# Project just the active three descriptors from the guarded plan.
# The GPU virtual aperture is fixed by the SDM2 profile.
pub fn exec_anomalous_vesper_radeon_sdma_mapping_word(slot: i64, index: i64) -> i64
  if slot < 0 then return -1 end if
  if slot > 1 then return -1 end if
  if index < 0 then return -1 end if
  if index >= 12 then return -1 end if
  let mut at = index
  if index >= 4 then at = at + 4 * slot end if
  if index >= 8 then at = at + 4 end if
  return exec_anomalous_vesper_radeon_sdma_plan_word(at, 0x200000000, 0x908000, 0x300000)
end fn

pub fn exec_anomalous_vesper_radeon_sdma_translate(
  slot: i64,
  role: i64,
  logical: i64,
  bytes: i64,
  access: i64
) -> i64
  let start = exec_anomalous_vesper_radeon_sdma_logical(slot, role)
  if start < 0 then return -1 end if
  if logical < start then return -1 end if
  if bytes <= 0 then return -1 end if
  let at = role * 4
  let size = exec_anomalous_vesper_radeon_sdma_mapping_word(slot, at + 2)
  if bytes > size then return -1 end if
  # Subtract only after checking both operands. Neither the logical end
  # nor an unchecked offset is ever added to a GPU virtual address.
  let offset = logical - start
  if offset > size - bytes then return -1 end if
  if access != exec_anomalous_vesper_radeon_sdma_mapping_word(slot, at + 3) then return -1 end if
  let low = exec_anomalous_vesper_radeon_sdma_mapping_word(slot, at)
  let high = exec_anomalous_vesper_radeon_sdma_mapping_word(slot, at + 1)
  return (high << 32) + low + offset
end fn
