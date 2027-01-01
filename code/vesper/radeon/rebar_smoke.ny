# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.rebar_smoke

import vesper.radeon
import vesper.radeon.rebar

fn main() -> i64
  let board = exec_anomalous_vesper_radeon_probe(0x15861002, 2, 0x038000d1, 0x00800000, 0x8d01103c, 1)
  let small: i64 = 268435456
  let big: i64 = 68719476736
  let sparse: i64 = 0x10500
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, 0x1ff00, -1, big, 1) != 16 then return 1 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 2, 0x1fe, 8, small, 1) != -2 then return 2 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 8, small, 0) != -2 then return 3 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, 0, -1, small, 1) != -3 then return 4 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, 0x10000100, 8, small, 1) != -3 then return 5 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, -1, 8, small, 1) != -3 then return 6 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 8, 0, 1) != -4 then return 7 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 8, small - 1, 1) != -4 then return 8 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 9, small * 2, 1) != -4 then return 9 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 10, small, 1) != -5 then return 10 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, -2, small, 1) != -5 then return 11 end if
  if exec_anomalous_vesper_radeon_rebar_measure(board, 0, sparse, 28, small, 1) != -5 then return 12 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, 0, big) != -6 then return 13 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, 1, small - 1) != -6 then return 14 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, small + 1, small * 4 - 1) != -7 then return 15 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, small + 1, small * 4) != 10 then return 16 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, big, big) != 16 then return 17 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, -1, small, 1, small + 1, big) != -8 then return 18 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, -1, small, 1, small, big) != 8 then return 19 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 16, big, 1, small, big) != 16 then return 20 end if
  if exec_anomalous_vesper_radeon_rebar_plan(4, 0, sparse, 16, big, 1, 1, big) != -1 then return 21 end if
  if exec_anomalous_vesper_radeon_rebar_plan(board, 0, sparse, 8, small, 1, 9223372036854775807, 9223372036854775807) != -7 then return 22 end if
  let mut code: i64 = 0
  let mut bytes: i64 = 1048576
  let mut mask: i64 = 1
  while code < 28 do
    if exec_anomalous_vesper_radeon_rebar_measure(board, 0, mask, code, bytes, 1) != code then return 23 end if
    if exec_anomalous_vesper_radeon_rebar_measure(board, 0, mask, -1, bytes + 1, 1) != -4 then return 24 end if
    if exec_anomalous_vesper_radeon_rebar_plan(board, 0, mask, code, bytes, 1, bytes + 1, 9223372036854775807) != -7 then return 25 end if
    code = code + 1
    mask = mask * 2
    bytes = bytes * 2
  end while
  return 0
end fn
