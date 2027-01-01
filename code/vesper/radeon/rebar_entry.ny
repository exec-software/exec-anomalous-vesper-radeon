# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.rebar_entry

import vesper.radeon
import vesper.radeon.rebar

# The adapter freezes one stable observation for the entire call.
@interop("host")
fn exec_anomalous_vesper_radeon_rebar_input(index: i64) -> i64
end fn

fn main() -> i64
  let device = exec_anomalous_vesper_radeon_probe(
    exec_anomalous_vesper_radeon_rebar_input(0), exec_anomalous_vesper_radeon_rebar_input(1),
    exec_anomalous_vesper_radeon_rebar_input(2), exec_anomalous_vesper_radeon_rebar_input(3),
    exec_anomalous_vesper_radeon_rebar_input(4), exec_anomalous_vesper_radeon_rebar_input(5))
  let bar = exec_anomalous_vesper_radeon_rebar_input(6)
  let sizes = exec_anomalous_vesper_radeon_rebar_input(7)
  let programmed = exec_anomalous_vesper_radeon_rebar_input(8)
  let assigned = exec_anomalous_vesper_radeon_rebar_input(9)
  let prefetch64 = exec_anomalous_vesper_radeon_rebar_input(10)
  let required_bytes = exec_anomalous_vesper_radeon_rebar_input(11)
  let ceiling_bytes = exec_anomalous_vesper_radeon_rebar_input(12)
  if required_bytes == 0 then
    if ceiling_bytes == 0 then
      return exec_anomalous_vesper_radeon_rebar_measure(device, bar, sizes, programmed, assigned, prefetch64)
    end if
  end if
  return exec_anomalous_vesper_radeon_rebar_plan(device, bar, sizes, programmed, assigned, prefetch64, required_bytes, ceiling_bytes)
end fn
