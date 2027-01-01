# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# A bounded, read-only decision over a single host-owned PCI snapshot.
# No PCI configuration, physical address, allocation or register operation.
module vesper.radeon.rebar

import vesper.radeon

# Shift an explicitly wide operand. Even the 4 GiB encoding overflows i32.
const rebar_mib: i64 = 1048576

pub const exec_anomalous_vesper_radeon_rebar_wrong_device: i64 = -1
pub const exec_anomalous_vesper_radeon_rebar_wrong_resource: i64 = -2
pub const exec_anomalous_vesper_radeon_rebar_bad_sizes: i64 = -3
pub const exec_anomalous_vesper_radeon_rebar_bad_assignment: i64 = -4
pub const exec_anomalous_vesper_radeon_rebar_changed: i64 = -5
pub const exec_anomalous_vesper_radeon_rebar_bad_request: i64 = -6
pub const exec_anomalous_vesper_radeon_rebar_no_fit: i64 = -7
pub const exec_anomalous_vesper_radeon_rebar_no_readback: i64 = -8

# Version 1 uses the 28 capability bits normalized to bit zero = 1 MiB.
# The caller supplies the assigned resource length independently of PCIe
# control. Linux may expose the length but no readable control encoding.
pub fn exec_anomalous_vesper_radeon_rebar_measure(
  device: i64, bar: i64, supported_sizes: i64, programmed_encoding: i64,
  assigned_bytes: i64, prefetch64: i64
) -> i64
  if device != exec_anomalous_vesper_radeon_reference_device then return exec_anomalous_vesper_radeon_rebar_wrong_device end if
  if bar != 0 then return exec_anomalous_vesper_radeon_rebar_wrong_resource end if
  if prefetch64 != 1 then return exec_anomalous_vesper_radeon_rebar_wrong_resource end if
  if supported_sizes <= 0 then return exec_anomalous_vesper_radeon_rebar_bad_sizes end if
  if supported_sizes > 0x0fffffff then return exec_anomalous_vesper_radeon_rebar_bad_sizes end if
  let mut encoding: i64 = 0
  while encoding < 28 do
    if assigned_bytes == (rebar_mib << encoding) then
      if (supported_sizes & (1 << encoding)) == 0 then return exec_anomalous_vesper_radeon_rebar_bad_assignment end if
      if programmed_encoding != -1 then
        if programmed_encoding != encoding then return exec_anomalous_vesper_radeon_rebar_changed end if
      end if
      return encoding
    end if
    encoding = encoding + 1
  end while
  return exec_anomalous_vesper_radeon_rebar_bad_assignment
end fn

# Preserve a sufficient aperture. Only propose growth on an independent
# match of the programmed size and the assigned range. A proposal cannot
# grant ownership, reserve bridge space, withdraw a display or commit a size.
pub fn exec_anomalous_vesper_radeon_rebar_plan(
  device: i64, bar: i64, supported_sizes: i64, programmed_encoding: i64,
  assigned_bytes: i64, prefetch64: i64, required_bytes: i64, ceiling_bytes: i64
) -> i64
  let current = exec_anomalous_vesper_radeon_rebar_measure(device, bar, supported_sizes,
    programmed_encoding, assigned_bytes, prefetch64)
  if current < 0 then return current end if
  if required_bytes <= 0 then return exec_anomalous_vesper_radeon_rebar_bad_request end if
  if ceiling_bytes < assigned_bytes then return exec_anomalous_vesper_radeon_rebar_bad_request end if
  if required_bytes <= assigned_bytes then return current end if
  if programmed_encoding == -1 then return exec_anomalous_vesper_radeon_rebar_no_readback end if
  let mut encoding = current + 1
  while encoding < 28 do
    let capacity = rebar_mib << encoding
    if capacity > ceiling_bytes then return exec_anomalous_vesper_radeon_rebar_no_fit end if
    if capacity >= required_bytes then
      if (supported_sizes & (1 << encoding)) != 0 then return encoding end if
    end if
    encoding = encoding + 1
  end while
  return exec_anomalous_vesper_radeon_rebar_no_fit
end fn
