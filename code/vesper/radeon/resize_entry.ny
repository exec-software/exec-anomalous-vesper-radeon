# Copyright (C) MMVIII - MMXXVII Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# ADR 0026. The owner serializes one invocation for the entire binding.
module vesper.radeon.resize_entry

import vesper.radeon
import vesper.radeon.resize

# Source zero is the immutable request. Source one is the last coherent
# readback, frozen only after all earlier effects have drained.
@interop("host")
fn exec_anomalous_vesper_radeon_resize_word(source: i64, index: i64) -> i64
end fn

# The host independently compares the binding and exclusion guards before
# each step. An action never accepts an address, length or PCI data word.
@interop("host")
fn exec_anomalous_vesper_radeon_resize_step(action: i64, generation: i64, approval: i64) -> i64
end fn

const committed: i64 = 0x52420001
const restored: i64 = 0x52420002
const refused: i64 = 0x52420003
const quarantine: i64 = 0x52420004
const observe: i64 = 0
const disable_original: i64 = 1
const apply_target: i64 = 2
const enable_target: i64 = 3
const disable_target: i64 = 4
const restore_original: i64 = 5
const enable_original: i64 = 6
const seal_target: i64 = 7
const seal_original: i64 = 8

fn request(index: i64) -> i64
  return exec_anomalous_vesper_radeon_resize_word(0, index)
end fn

fn live(index: i64) -> i64
  return exec_anomalous_vesper_radeon_resize_word(1, index)
end fn

fn stable_field(index: i64) -> i64
  if index == 1 then return 0 end if
  if index == 8 then return 0 end if
  if index == 9 then return 0 end if
  if index == 14 then return 0 end if
  if index == 15 then return 0 end if
  return 1
end fn

fn capture(generation: i64, approval: i64, target: i64) -> i64
  if exec_anomalous_vesper_radeon_resize_step(observe, generation, approval) != 1 then return exec_anomalous_vesper_radeon_resize_unknown end if
  # Only command, programmed size, assigned length and the two bases may
  # move. This includes the complete approval, parent, binding and guards.
  let mut index: i64 = 0
  while index < 22 do
    if stable_field(index) == 1 then
      if live(index) != request(index) then return exec_anomalous_vesper_radeon_resize_unknown end if
    end if
    index = index + 1
  end while
  return exec_anomalous_vesper_radeon_resize_readback(live(1), live(8), live(15),
    live(14), live(9), request(8), request(14), request(9), target, request(13), request(12))
end fn

# A rollback step needs both its own acknowledgement and a fresh exact
# readback. Never retry a lost rollback or an uncertain terminal seal.
fn rollback_aperture(generation: i64, approval: i64, target: i64, observed: i64) -> i64
  let mut state = observed
  if state == exec_anomalous_vesper_radeon_resize_target_on then
    if exec_anomalous_vesper_radeon_resize_step(disable_target, generation, approval) != 1 then return quarantine end if
    state = capture(generation, approval, target)
    if state != exec_anomalous_vesper_radeon_resize_target_off then return quarantine end if
  end if
  if state == exec_anomalous_vesper_radeon_resize_partial_off then state = exec_anomalous_vesper_radeon_resize_target_off end if
  if state == exec_anomalous_vesper_radeon_resize_target_off then
    if exec_anomalous_vesper_radeon_resize_step(restore_original, generation, approval) != 1 then return quarantine end if
    state = capture(generation, approval, target)
    if state != exec_anomalous_vesper_radeon_resize_original_off then return quarantine end if
  end if
  if state == exec_anomalous_vesper_radeon_resize_original_off then
    if exec_anomalous_vesper_radeon_resize_step(enable_original, generation, approval) != 1 then return quarantine end if
    state = capture(generation, approval, target)
  end if
  if state != exec_anomalous_vesper_radeon_resize_original_on then return quarantine end if
  if exec_anomalous_vesper_radeon_resize_step(seal_original, generation, approval) != 1 then return quarantine end if
  return restored
end fn

# 1 means the intended transition, 0 means a known failure with a safe
# rollback path. Unexpected movement during an unrelated step loses ownership.
fn transition(action: i64, state: i64) -> i64
  if action == disable_original then
    if state == exec_anomalous_vesper_radeon_resize_original_off then return 1 end if
    if state == exec_anomalous_vesper_radeon_resize_original_on then return 0 end if
  end if
  if action == apply_target then
    if state == exec_anomalous_vesper_radeon_resize_target_off then return 1 end if
    if state == exec_anomalous_vesper_radeon_resize_partial_off then return 0 end if
    if state == exec_anomalous_vesper_radeon_resize_original_off then return 0 end if
  end if
  if action == enable_target then
    if state == exec_anomalous_vesper_radeon_resize_target_on then return 1 end if
    if state == exec_anomalous_vesper_radeon_resize_target_off then return 0 end if
  end if
  return -1
end fn

fn main() -> i64
  # INTx masked, memory enabled, no bus mastering or I/O decoding.
  if request(1) != 0x0402 then return refused end if
  if request(18) <= 0 then return refused end if
  let generation = request(19)
  let approval = request(21)
  if generation <= 0 then return refused end if
  if approval <= 0 then return refused end if
  if request(20) != 0x0fff then return refused end if
  let device = exec_anomalous_vesper_radeon_probe(request(0), request(1),
    request(2), request(3), request(4), request(5))
  let target = exec_anomalous_vesper_radeon_resize_target(device,
    request(6), request(7), request(8), request(9), request(10), request(11),
    request(12), request(13), request(14), request(15), request(16), request(17))
  if target < 0 then return refused end if
  if capture(generation, approval, target) != exec_anomalous_vesper_radeon_resize_original_on then return refused end if

  let mut action = disable_original
  while action <= enable_target do
    let ack = exec_anomalous_vesper_radeon_resize_step(action, generation, approval)
    let state = capture(generation, approval, target)
    let observed = transition(action, state)
    if observed < 0 then return quarantine end if
    if ack != 1 then return rollback_aperture(generation, approval, target, state) end if
    if observed == 0 then return rollback_aperture(generation, approval, target, state) end if
    action = action + 1
  end while
  if exec_anomalous_vesper_radeon_resize_step(seal_target, generation, approval) != 1 then return quarantine end if
  return committed
end fn
