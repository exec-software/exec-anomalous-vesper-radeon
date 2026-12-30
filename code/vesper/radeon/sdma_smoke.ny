# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# Strict VM fixtures with no hardware imports. A nonzero exit identifies
# the failed assertion even on a host without an AMD device.
module vesper.radeon.sdma_smoke

import vesper.radeon
import vesper.radeon.sdma
import vesper.radeon.sdma_transfer

fn exec_anomalous_vesper_radeon_sdma_test_profile() -> i64
  let board = exec_anomalous_vesper_radeon_probe(0x15861002, 2, 0x038000d1, 0, 0x8d01103c, 1)
  let ip = 0x060101
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 256, 32) != 1 then return 1 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 0xffffffff, 4096, 4) != 1 then return 2 end if
  if exec_anomalous_vesper_radeon_sdma_admit(exec_anomalous_vesper_radeon_amd_family, ip, 1, 256, 32) != 0 then return 3 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, 0x060100, 1, 256, 32) != 0 then return 4 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 0, 256, 32) != 0 then return 5 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 2, 256, 32) != 0 then return 6 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, -1, 256, 32) != 0 then return 7 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 0x100000001, 256, 32) != 0 then return 8 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 0, 32) != 0 then return 9 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 256, 0) != 0 then return 10 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 8192, 32) != 0 then return 11 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 256, 64) != 0 then return 12 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 3, 32) != 0 then return 13 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 256, 12) != 0 then return 14 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, -1, 32) != 0 then return 15 end if
  if exec_anomalous_vesper_radeon_sdma_admit(board, ip, 1, 256, -1) != 0 then return 16 end if
  let unavailable = exec_anomalous_vesper_radeon_probe(0x15861002, 2, 0x038000d1, 0, 0xffffffff, 1)
  if exec_anomalous_vesper_radeon_sdma_profile(unavailable, ip, 1, 256, 32) != 10 then return 17 end if
  if exec_anomalous_vesper_radeon_sdma_profile(exec_anomalous_vesper_radeon_memory_disabled, ip, 1, 256, 32) != 11 then return 18 end if
  if exec_anomalous_vesper_radeon_sdma_profile(exec_anomalous_vesper_radeon_amd_family, ip, 1, 256, 32) != 12 then return 19 end if
  if exec_anomalous_vesper_radeon_sdma_profile(board, 0x060100, 1, 256, 32) != 13 then return 20 end if
  if exec_anomalous_vesper_radeon_sdma_profile(board, ip, 2, 256, 32) != 14 then return 21 end if
  if exec_anomalous_vesper_radeon_sdma_profile(board, ip, 1, 3, 32) != 15 then return 22 end if
  if exec_anomalous_vesper_radeon_sdma_profile(board, ip, 1, 256, 12) != 16 then return 23 end if
  if exec_anomalous_vesper_radeon_sdma_profile(board, ip, 1, 256, 32) != 0 then return 24 end if
  return 0
end fn

fn exec_anomalous_vesper_radeon_sdma_test_words() -> i64
  let src = 0x1234fffff000
  let dst = 0x4321aa000000
  let ib = 0x1000
  let frame = 3145728
  if exec_anomalous_vesper_radeon_sdma_word(-1, src, dst, frame, ib) != -1 then return 20 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, frame, ib) != 1 then return 21 end if
  if exec_anomalous_vesper_radeon_sdma_word(1, src, dst, frame, ib) != 0x2fffff then return 22 end if
  if exec_anomalous_vesper_radeon_sdma_word(2, src, dst, frame, ib) != 0 then return 23 end if
  if exec_anomalous_vesper_radeon_sdma_word(3, src, dst, frame, ib) != 0xfffff000 then return 24 end if
  if exec_anomalous_vesper_radeon_sdma_word(4, src, dst, frame, ib) != 0x1234 then return 25 end if
  if exec_anomalous_vesper_radeon_sdma_word(5, src, dst, frame, ib) != 0xaa000000 then return 26 end if
  if exec_anomalous_vesper_radeon_sdma_word(6, src, dst, frame, ib) != 0x4321 then return 27 end if
  if exec_anomalous_vesper_radeon_sdma_word(7, src, dst, frame, ib) != 0 then return 28 end if
  if exec_anomalous_vesper_radeon_sdma_word(8, src, dst, frame, ib) != -1 then return 29 end if
  if exec_anomalous_vesper_radeon_sdma_word(1, src, dst, 4096, ib) != 4095 then return 30 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, 0, ib) != -1 then return 31 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, -4096, ib) != -1 then return 32 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, 4095, ib) != -1 then return 33 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, 8192, ib) != -1 then return 34 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, frame + 1, ib) != -1 then return 35 end if
  return 0
end fn

fn exec_anomalous_vesper_radeon_sdma_test_ranges() -> i64
  let page = 4096
  let frame = 3145728
  let limit = 0x1000000000000
  let src = page
  let dst = page + frame
  let ib = dst + frame
  # Adjacent intervals, including the very last page, must remain valid.
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, frame, ib) != 1 then return 40 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, dst, src, frame, ib) != 1 then return 41 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, limit - frame, frame, ib) != 1 then return 42 end if
  if exec_anomalous_vesper_radeon_sdma_word(0, src, dst, frame, limit - page) != 1 then return 43 end if
  if exec_anomalous_vesper_radeon_sdma_word(4, limit - page, dst, page, ib) != 65535 then return 44 end if
  let mut i: i64 = 0
  while i < 8 do
    # Reject invalid tuples even for the constant header and padding words.
    if exec_anomalous_vesper_radeon_sdma_word(i, 0, dst, frame, ib) != -1 then return 45 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, 0, frame, ib) != -1 then return 46 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, frame, 0) != -1 then return 47 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src + 1, dst, page, ib) != -1 then return 48 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst - 1, page, ib) != -1 then return 49 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, page, ib + 1) != -1 then return 50 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, src, page, ib) != -1 then return 51 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst - page, frame, ib) != -1 then return 52 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, dst - page, src, frame, ib) != -1 then return 53 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, frame, dst - page) != -1 then return 54 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, frame, ib - page) != -1 then return 55 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, frame, dst) != -1 then return 56 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, limit - frame + page, dst, frame, ib) != -1 then return 57 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, limit - page, frame, ib) != -1 then return 58 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, src, dst, frame, limit) != -1 then return 59 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, -4096, dst, frame, ib) != -1 then return 60 end if
    if exec_anomalous_vesper_radeon_sdma_word(i, 0x7ffffffffffff000, dst, frame, ib) != -1 then return 61 end if
    i = i + 1
  end while
  return 0
end fn

fn exec_anomalous_vesper_radeon_sdma_test_plan() -> i64
  let base = 0x1ffcfe000
  let extent = 0x908000
  let frame = 0x300000
  let last = 0x1000000000000 - extent
  # The source ends just before the first guard at a 32-bit carry.
  if exec_anomalous_vesper_radeon_sdma_plan_word(0, base, extent, frame) != 0xffcff000 then return 70 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(1, base, extent, frame) != 1 then return 71 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(3, base, extent, frame) != 1 then return 72 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(4, base, extent, frame) != 0 then return 73 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(5, base, extent, frame) != 2 then return 74 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(7, base, extent, frame) != 2 then return 75 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(16, last, extent, frame) != 0xffffe000 then return 76 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(17, last, extent, frame) != 65535 then return 77 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(18, last, extent, frame) != 4096 then return 78 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(19, last, extent, frame) != 1 then return 79 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(25, base, extent, frame) != 0 then return 80 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(26, base, extent, frame) != 2 then return 81 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(33, base, extent, frame) != 0x301000 then return 82 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(34, base, extent, frame) != 2 then return 83 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(-1, base, extent, frame) != -1 then return 84 end if
  if exec_anomalous_vesper_radeon_sdma_plan_word(36, base, extent, frame) != -1 then return 85 end if
  let mut i: i64 = 0
  while i < 36 do
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, last, extent, frame) < 0 then return 86 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, last + 4096, extent, frame) != -1 then return 87 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, 0, extent, frame) != -1 then return 88 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, -4096, extent, frame) != -1 then return 89 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, base + 1, extent, frame) != -1 then return 90 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, base, extent - 4096, frame) != -1 then return 91 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, base, extent + 4096, frame) != -1 then return 92 end if
    if exec_anomalous_vesper_radeon_sdma_plan_word(i, base, extent, 4096) != -1 then return 93 end if
    i = i + 1
  end while
  return 0
end fn

fn exec_anomalous_vesper_radeon_sdma_test_translation() -> i64
  let huge = 0x7fffffffffffffff
  let mut slot: i64 = 0
  while slot < 2 do
    let mut role: i64 = 0
    while role < 3 do
      let mut start = 0x10000000
      let mut gpu = 0x200001000
      let mut size = 0x300000
      let mut access = 1
      if role == 1 then
        start = 0x20000000 + slot * 0x400000
        gpu = 0x200302000 + slot * 0x301000
        access = 2
      end if
      if role == 2 then
        start = 0x30000000 + slot * 4096
        gpu = 0x200904000 + slot * 8192
        size = 4096
      end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, size, access) != gpu then return 100 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start + 1, size - 1, access) != gpu + 1 then return 101 end if
      let last = start + size - 1
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, last, 1, access) != gpu + size - 1 then return 102 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, last, 2, access) != -1 then return 103 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start - 1, 1, access) != -1 then return 104 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, last + 1, 1, access) != -1 then return 105 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, size, 3 - access) != -1 then return 106 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, 1, 3) != -1 then return 107 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, 0, access) != -1 then return 108 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, -1, access) != -1 then return 109 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, start, huge, access) != -1 then return 110 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, huge, size, access) != -1 then return 111 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, -huge, size, access) != -1 then return 112 end if
      if exec_anomalous_vesper_radeon_sdma_translate(slot, role, gpu, size, access) != -1 then return 113 end if
      if role != 0 then
        if exec_anomalous_vesper_radeon_sdma_translate(1 - slot, role, start, size, access) != -1 then return 114 end if
      end if
      role = role + 1
    end while
    slot = slot + 1
  end while
  if exec_anomalous_vesper_radeon_sdma_translate(-1, 0, 0x10000000, 1, 1) != -1 then return 115 end if
  if exec_anomalous_vesper_radeon_sdma_translate(2, 0, 0x10000000, 1, 1) != -1 then return 116 end if
  if exec_anomalous_vesper_radeon_sdma_translate(0, huge, 0x10000000, 1, 1) != -1 then return 117 end if
  if exec_anomalous_vesper_radeon_sdma_translate(1, -1, 0x10000000, 1, 1) != -1 then return 118 end if
  if exec_anomalous_vesper_radeon_sdma_mapping_word(0, -1) != -1 then return 119 end if
  if exec_anomalous_vesper_radeon_sdma_mapping_word(1, 12) != -1 then return 120 end if
  if exec_anomalous_vesper_radeon_sdma_mapping_word(huge, 4) != -1 then return 121 end if
  if exec_anomalous_vesper_radeon_sdma_mapping_word(-1, 0) != -1 then return 122 end if
  return 0
end fn

fn exec_anomalous_vesper_radeon_sdma_test_transfer() -> i64
  let frame = 0x300000
  let last = 0x100000000
  let huge = 0x7fffffffffffffff
  let mut count: i64 = 0
  while count < 6 do
    let slot = count & 1
    let mut ticket: i64 = 0
    if count > 1 then ticket = count - 1 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_admit(count, ticket, frame, slot) != 1 then return 130 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_admit(count, ticket + 1, frame, slot) != 0 then return 131 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_admit(count, ticket - 1, frame, slot) != 0 then return 132 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_admit(count, ticket, frame, 1 - slot) != 0 then return 133 end if
    count = count + 1
  end while
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(last, last - 1, frame, 0) != 1 then return 134 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(last + 1, last, frame, 1) != 0 then return 135 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(huge, huge - 1, frame, 1) != 0 then return 136 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(-1, 0, frame, 1) != 0 then return 137 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(2, 1, 4096, 0) != 0 then return 138 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_admit(2, 1, frame, last) != 0 then return 139 end if

  let mut action: i64 = 1
  while action <= 12 do
    let mut success = action + 1
    if action == 12 then success = 0 end if
    let mut failure: i64 = -1
    if action == 2 then failure = 9 end if
    if action == 3 then failure = 8 end if
    if action == 11 then failure = 12 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, 1, 0) != success then return 140 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, 0, 0) != failure then return 141 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, -1, 0) != failure then return 142 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, last + 1, 0) != failure then return 143 end if
    let mut cleanup: i64 = -1
    if action == 8 then cleanup = 9 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, 1, 1) != cleanup then return 144 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, 0, 1) != -1 then return 145 end if
    if exec_anomalous_vesper_radeon_sdma_transfer_next(action, 1, 2) != -1 then return 146 end if
    action = action + 1
  end while
  if exec_anomalous_vesper_radeon_sdma_transfer_next(0, 1, 0) != -1 then return 147 end if
  if exec_anomalous_vesper_radeon_sdma_transfer_next(13, 1, 0) != -1 then return 148 end if
  return 0
end fn

fn main() -> i64
  let profile = exec_anomalous_vesper_radeon_sdma_test_profile()
  if profile != 0 then return profile end if
  let words = exec_anomalous_vesper_radeon_sdma_test_words()
  if words != 0 then return words end if
  let ranges = exec_anomalous_vesper_radeon_sdma_test_ranges()
  if ranges != 0 then return ranges end if
  let plan = exec_anomalous_vesper_radeon_sdma_test_plan()
  if plan != 0 then return plan end if
  let translation = exec_anomalous_vesper_radeon_sdma_test_translation()
  if translation != 0 then return translation end if
  return exec_anomalous_vesper_radeon_sdma_test_transfer()
end fn
