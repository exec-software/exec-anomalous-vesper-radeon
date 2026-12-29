# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
module vesper.radeon.sdma_transfer

# The two startup copies have no ticket. The last possible guest ticket
# is UINT32_MAX, so its preceding copy count is exactly 2^32.
pub fn exec_anomalous_vesper_radeon_sdma_transfer_admit(
  completed: i64,
  ticket: i64,
  bytes: i64,
  slot: i64
) -> i64
  if bytes != 0x300000 then return 0 end if
  if completed < 0 then return 0 end if
  if completed > 0x100000000 then return 0 end if
  if slot != (completed & 1) then return 0 end if
  if completed < 2 then
    if ticket != 0 then return 0 end if
  else
    if ticket != completed - 1 then return 0 end if
  end if
  return 1
end fn

# The scalar adapter ABI has twelve ordered operations:
#   1..3  map source, destination and command page
#   4..6  submit, wait for fence, confirm intact context
#   7..9  unmap command page, destination and source
#  10..12 map the completed destination on CPU, stage pixels, unmap
# Return the next operation, zero on completion or -1 on retirement.
pub fn exec_anomalous_vesper_radeon_sdma_transfer_next(
  action: i64,
  result: i64,
  rollback: i64
) -> i64
  if action < 1 then return -1 end if
  if action > 12 then return -1 end if
  if rollback != 0 then
    # After a failed third map only one more release may follow the
    # destination release. A failed release is never attempted again.
    if rollback != 1 then return -1 end if
    if result != 1 then return -1 end if
    if action == 8 then return 9 end if
    return -1
  end if
  if result != 1 then
    # Unwind only acquired maps. Uncertain submission, completion or
    # revocation leaves ownership with the adapter until process exit.
    if action == 2 then return 9 end if
    if action == 3 then return 8 end if
    if action == 11 then return 12 end if
    return -1
  end if
  if action == 12 then return 0 end if
  return action + 1
end fn
