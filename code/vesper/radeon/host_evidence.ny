# Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
# SPDX-License-Identifier: MIT
# The Linux development machine reports its physical IP blocks through
# amdgpu. A matching report supplies evidence to the freestanding PCI test.
# It cannot authorize a device, choose a mode, or establish scanout support.
module vesper.radeon.host_evidence

import vesper.radeon
import vesper.radeon.rebar

import nil.std.core
import nil.std.io
import nil.std.system
import nil.std.text

# Each block is hw_id, major.minor.revision and harvest mask. Do not trust
# the name of a sysfs link alone. A harvested block is unavailable.
fn exec_anomalous_vesper_radeon_host_reference_blocks(gc: text, dmu: text) -> bool
  return gc == "11/11.5.1/0x0" and dmu == "271/3.5.1/0x0"
end fn

# Syntax only. The native driver owns PCI identity and header policy.
fn exec_anomalous_vesper_radeon_host_five_words(data: text) -> bool
  if data.len() != 44 then return false end if
  let mut i: i64 = 0
  while i < 44
    let c = byte_at(data, i)
    if i % 9 == 8 then
      if c != 32 then return false end if
    else if not ((c >= 48 and c <= 57) or (c >= 97 and c <= 102)) then
      return false
    end if
    i = i + 1
  end while
  return true
end fn

fn exec_anomalous_vesper_radeon_host_extent(value: text) -> i64
  if value.len() == 0 or value.len() > 5 or not is_numeric(value) then return 0 end if
  let result = Convert.try_to_i64(value).unwrap_or(0)
  if result < 1 or result > 65535 then return 0 end if
  return result
end fn

# A mode list does not describe the active timing or stride. Estimate
# storage for a tightly packed, double-buffered 32-bit surface only.
fn exec_anomalous_vesper_radeon_host_pair_bytes(status: text, enabled: text, mode: text) -> i64
  if status != "connected" or enabled != "enabled" then return 0 end if
  if mode.len() > 11 then return 0 end if
  let split_at = index_of(mode, "x")
  if split_at <= 0 then return 0 end if
  let width = exec_anomalous_vesper_radeon_host_extent(substring(mode, 0, split_at))
  let height = exec_anomalous_vesper_radeon_host_extent(substring(mode, split_at + 1, mode.len() - split_at - 1))
  return width * height * 8
end fn

# Input has been checked by exec_anomalous_vesper_radeon_host_five_words before decoding.
fn exec_anomalous_vesper_radeon_host_decode(values: text, offset: i64) -> i64
  let mut result: i64 = 0
  let mut i: i64 = 0
  while i < 8
    let value = byte_at(values, offset + i)
    if value >= 97 then
      result = result * 16 + value - 87
    else
      result = result * 16 + value - 48
    end if
    i = i + 1
  end while
  return result
end fn

fn exec_anomalous_vesper_radeon_host_identify(values: text) -> i64
  if not exec_anomalous_vesper_radeon_host_five_words(values) then return exec_anomalous_vesper_radeon_unstable end if
  return exec_anomalous_vesper_radeon_probe(exec_anomalous_vesper_radeon_host_decode(values, 0), exec_anomalous_vesper_radeon_host_decode(values, 9), exec_anomalous_vesper_radeon_host_decode(values, 18),
    exec_anomalous_vesper_radeon_host_decode(values, 27), exec_anomalous_vesper_radeon_host_decode(values, 36), 1)
end fn

fn exec_anomalous_vesper_radeon_host_smoke()
  let gc = "11/11.5.1/0x0"
  let dmu = "271/3.5.1/0x0"
  if not exec_anomalous_vesper_radeon_host_reference_blocks(gc, dmu) then panic("reference IP") end if
  if exec_anomalous_vesper_radeon_host_reference_blocks("11/11.5.0/0x0", dmu) then panic("wrong GC revision") end if
  if exec_anomalous_vesper_radeon_host_reference_blocks(gc, "271/3.5.1/0x1") then panic("harvested DMU") end if
  if exec_anomalous_vesper_radeon_host_reference_blocks(gc, "-") then panic("missing DMU") end if
  if not exec_anomalous_vesper_radeon_host_five_words("00000000 1234afcd 00efab01 ffffffff 12340000") then panic("word format") end if
  if exec_anomalous_vesper_radeon_host_five_words("00000000 1234afcd 00efab01 ffffffff 1234000z") then panic("non-hex") end if
  if exec_anomalous_vesper_radeon_host_five_words("00000000 1234afcd 00efab01 ffffffff") then panic("truncated header") end if
  if exec_anomalous_vesper_radeon_host_pair_bytes("connected", "enabled", "2880x1800") != 41472000 then panic("panel estimate") end if
  if exec_anomalous_vesper_radeon_host_pair_bytes("connected", "enabled", "65535x65535") != 34358689800 then panic("wide arithmetic") end if
  if exec_anomalous_vesper_radeon_host_pair_bytes("connected", "disabled", "2880x1800") != 0 then panic("inactive panel") end if
  if exec_anomalous_vesper_radeon_host_pair_bytes("disconnected", "enabled", "2880x1800") != 0 then panic("disconnected panel") end if
  for mode in ["", "65536x1", "-2x1800", "0x1800", "2880x1800x1", "2880x", "2X3", "1x2.5"]
    if exec_anomalous_vesper_radeon_host_pair_bytes("connected", "enabled", mode) != 0 then panic("malformed mode") end if
  end for
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000002 038000d1 00800000 8d01103c") != exec_anomalous_vesper_radeon_reference_device then panic("multifunction PCI display") end if
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000000 038000d1 00800000 8d01103c") != exec_anomalous_vesper_radeon_memory_disabled then panic("memory decode") end if
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000002 038000d1 00010000 8d01103c") != exec_anomalous_vesper_radeon_unstable then panic("bridge") end if
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000002 038000d1 00800000 00000000") != exec_anomalous_vesper_radeon_amd_family then panic("subsystem") end if
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000002 038000d2 00800000 8d01103c") != exec_anomalous_vesper_radeon_amd_family then panic("revision") end if
  if exec_anomalous_vesper_radeon_host_identify("15861002 00000002 040000d1 00800000 8d01103c") != exec_anomalous_vesper_radeon_unstable then panic("audio") end if
  if exec_anomalous_vesper_radeon_host_identify("11111234 00000002 03000002 00000000 11001af4") != exec_anomalous_vesper_radeon_virtual_vga then panic("virtual VGA") end if
  if exec_anomalous_vesper_radeon_probe(0, 0, 0, 0, 0, 0) != exec_anomalous_vesper_radeon_no_display then panic("absent") end if
  if exec_anomalous_vesper_radeon_probe(0, 0, 0, 0, 0, 2) != exec_anomalous_vesper_radeon_multiple_displays then panic("ambiguous") end if
  if exec_anomalous_vesper_radeon_probe(0, 0, 0, 0, 0, 3) != exec_anomalous_vesper_radeon_unstable then panic("changed") end if
  if exec_anomalous_vesper_radeon_probe(-1, 2, 0x038000d1, 0, 0, 1) != exec_anomalous_vesper_radeon_unstable then panic("negative") end if
  if exec_anomalous_vesper_radeon_probe(0x15861002, 2, 0x038000d1, 0, 4294967295, 1) != exec_anomalous_vesper_radeon_unstable then panic("invalid") end if
  println("Vesper Radeon PCI and host evidence tests passed")
end fn

fn exec_anomalous_vesper_radeon_host_refuse(reason: text) -> i32
  write_error("Vesper Radeon host probe failed: " + reason + "\n")
  return 1
end fn

# Linux's resource0_resize attribute supplies a bitmap, never the current
# control field. Only the low 28 bits of this 16-digit string are accepted.
fn exec_anomalous_vesper_radeon_host_sizes(value: text) -> i64
  if value.len() != 16 then return 0 end if
  if substring(value, 0, 9) != "000000000" then return 0 end if
  let mut i: i64 = 9
  while i < 16
    let c = byte_at(value, i)
    if not ((c >= 48 and c <= 57) or (c >= 97 and c <= 102)) then return 0 end if
    i = i + 1
  end while
  return exec_anomalous_vesper_radeon_host_decode(value, 8)
end fn

fn exec_anomalous_vesper_radeon_host_bytes(value: text) -> i64
  if value.len() == 0 or value.len() > 19 then return 0 end if
  let count = Convert.try_to_i64(value).unwrap_or(0)
  if count <= 0 then return 0 end if
  if Convert.i64_to_text(count) != value then return 0 end if
  return count
end fn

fn exec_anomalous_vesper_radeon_host_aperture(device: i64, start: i64) -> i32
  let sizes = exec_anomalous_vesper_radeon_host_sizes(arg(start))
  let assigned = exec_anomalous_vesper_radeon_host_bytes(arg(start + 1))
  let total = exec_anomalous_vesper_radeon_host_bytes(arg(start + 2))
  let visible = exec_anomalous_vesper_radeon_host_bytes(arg(start + 3))
  # The adapter checks both BAR0 halves and resource flags in each sample.
  let size_code = exec_anomalous_vesper_radeon_rebar_measure(device, 0, sizes, -1, assigned, 1)
  if size_code < 0 then return exec_anomalous_vesper_radeon_host_refuse("invalid or unavailable BAR0 assignment") end if
  if visible <= 0 or visible > total or visible > assigned then
    return exec_anomalous_vesper_radeon_host_refuse("inconsistent visible memory")
  end if
  println("{\"schema\":1,\"event\":\"vesper.radeon.aperture\",\"bar\":0,\"supported_sizes\":" + Convert.i64_to_text(sizes) +
    ",\"assigned_bytes\":" + Convert.i64_to_text(assigned) + ",\"programmed_encoding\":-1,\"vram_bytes\":" +
    Convert.i64_to_text(total) + ",\"visible_bytes\":" + Convert.i64_to_text(visible) + ",\"measured\":true,\"qualified\":false}")
  return 0
end fn

pub fn exec_anomalous_vesper_radeon_host_run() -> i32
  let action = try_arg(0).unwrap_or("")
  if action == "smoke" then
    exec_anomalous_vesper_radeon_host_smoke()
    return 0
  end if
  if action != "probe" and action != "pci-words" and action != "rebar" then return exec_anomalous_vesper_radeon_host_refuse("unknown operation") end if
  if (arg_count() - 1) % 9 != 0 or arg_count() > 145 then return exec_anomalous_vesper_radeon_host_refuse("incomplete controller observation") end if
  let mut selected: i64 = 0
  let mut i: i64 = 1
  while i < arg_count()
    if exec_anomalous_vesper_radeon_host_reference_blocks(arg(i + 2), arg(i + 3)) then
      if selected != 0 then return exec_anomalous_vesper_radeon_host_refuse("ambiguous GC and DMU match") end if
      selected = i
    end if
    i = i + 9
  end while
  if selected == 0 then return exec_anomalous_vesper_radeon_host_refuse("no active reference GC 11.5.1 and DMU 3.5.1 pair") end if
  let words = arg(selected + 4)
  if not exec_anomalous_vesper_radeon_host_five_words(words) then return exec_anomalous_vesper_radeon_host_refuse("malformed PCI observation") end if
  let result = exec_anomalous_vesper_radeon_host_identify(words)
  if result != exec_anomalous_vesper_radeon_reference_device then return exec_anomalous_vesper_radeon_host_refuse(exec_anomalous_vesper_radeon_description(result)) end if
  if action == "rebar" then return exec_anomalous_vesper_radeon_host_aperture(result, selected + 5) end if
  if action == "pci-words" then
    println(words)
    return 0
  end if
  println("Vesper Radeon Linux host evidence    " + arg(selected) + "    " + arg(selected + 1) + "    amdgpu")
  println(exec_anomalous_vesper_radeon_description(result) + "    PCI 1002:1586    revision d1    subsystem 103c:8d01")
  println("GC 11.5.1    DMU 3.5.1    both unharvested")
  let panel = arg(selected + 5)
  let status = arg(selected + 6)
  let enabled = arg(selected + 7)
  let mode = arg(selected + 8)
  let size = exec_anomalous_vesper_radeon_host_pair_bytes(status, enabled, mode)
  if size == 0 then
    println("No enabled embedded panel with a usable mode list")
  else
    println(panel + "    connected and enabled    first listed mode " + mode)
    println("Two packed 32-bit surfaces would require " + Convert.i64_to_text(size) + " bytes")
  end if
  println("Observation only. Active timing, native scanout and acceleration are unverified.")
  return 0
end fn
