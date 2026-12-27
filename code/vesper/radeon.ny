# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
#
# First stage of the Anomalous AMD display familiar. Runs without std, an
# allocator, device handles or physical addresses. A match is evidence only.
module vesper.radeon

pub const exec_anomalous_vesper_radeon_no_display: i64 = 0
pub const exec_anomalous_vesper_radeon_other_display: i64 = 1
pub const exec_anomalous_vesper_radeon_virtual_vga: i64 = 2
pub const exec_anomalous_vesper_radeon_amd_other: i64 = 3
pub const exec_anomalous_vesper_radeon_amd_family: i64 = 4
pub const exec_anomalous_vesper_radeon_memory_disabled: i64 = 5
pub const exec_anomalous_vesper_radeon_reference_device: i64 = 6
pub const exec_anomalous_vesper_radeon_multiple_displays: i64 = 7
pub const exec_anomalous_vesper_radeon_unstable: i64 = 8

fn exec_anomalous_vesper_radeon_word(value: i64) -> i64
  if value < 0 then
    return 0
  end if
  if value >= 4294967295 then
    return 0
  end if
  return 1
end fn

# PCI configuration dwords at 00, 04, 08, 0c, 2c. The kernel may redact
# everything except memory decode in 04 and header type in 0c.
pub fn exec_anomalous_vesper_radeon_probe(
  identity: i64,
  command: i64,
  class_revision: i64,
  header: i64,
  subsystem: i64,
  observation: i64
) -> i64
  if observation == 0 then
    return exec_anomalous_vesper_radeon_no_display
  end if
  if observation == 2 then
    return exec_anomalous_vesper_radeon_multiple_displays
  end if
  if observation != 1 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  if exec_anomalous_vesper_radeon_word(identity) * exec_anomalous_vesper_radeon_word(command) * exec_anomalous_vesper_radeon_word(class_revision) * exec_anomalous_vesper_radeon_word(header) * exec_anomalous_vesper_radeon_word(subsystem) == 0 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  let vendor = identity & 65535
  if vendor == 0 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  if vendor == 65535 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  if (class_revision >> 24) != 3 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  if (header & 0x007f0000) != 0 then
    return exec_anomalous_vesper_radeon_unstable
  end if
  if identity == 0x11111234 then
    return exec_anomalous_vesper_radeon_virtual_vga
  end if
  if vendor != 0x1002 then
    return exec_anomalous_vesper_radeon_other_display
  end if
  if identity != 0x15861002 then
    return exec_anomalous_vesper_radeon_amd_other
  end if
  if class_revision != 0x038000d1 then
    return exec_anomalous_vesper_radeon_amd_family
  end if
  if subsystem != 0x8d01103c then
    return exec_anomalous_vesper_radeon_amd_family
  end if
  if (command & 2) == 0 then
    return exec_anomalous_vesper_radeon_memory_disabled
  end if
  return exec_anomalous_vesper_radeon_reference_device
end fn

pub fn exec_anomalous_vesper_radeon_description(result: i64) -> text
  if result == exec_anomalous_vesper_radeon_no_display then
    return "No PCI display"
  end if
  if result == exec_anomalous_vesper_radeon_virtual_vga then
    return "QEMU standard VGA"
  end if
  if result == exec_anomalous_vesper_radeon_reference_device then
    return "AMD Radeon 8060S"
  end if
  if result == exec_anomalous_vesper_radeon_memory_disabled then
    return "AMD memory decode off"
  end if
  if result == exec_anomalous_vesper_radeon_amd_family then
    return "AMD 1586 variant"
  end if
  if result == exec_anomalous_vesper_radeon_amd_other then
    return "Other AMD display"
  end if
  if result == exec_anomalous_vesper_radeon_multiple_displays then
    return "Multiple PCI displays"
  end if
  if result == exec_anomalous_vesper_radeon_other_display then
    return "Other PCI display"
  end if
  return "Unverified PCI display"
end fn
