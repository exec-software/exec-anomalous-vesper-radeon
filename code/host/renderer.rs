// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! The host entry thread owns one unshared GL context and one packet cache.
use super::scene;
use std::{ffi::c_char, ptr};

unsafe extern "C" {
    fn exec_anomalous_vesper_radeon_open(
        paint: *const c_char,
        blur: *const c_char,
        roots: *const u32,
        window: i32,
        software: i32,
        queue_rgb: i32,
    ) -> i32;
    fn exec_anomalous_vesper_radeon_draw(
        commands: *const u32,
        count: usize,
        tiles: *const u32,
        tile_words: usize,
        masks: *const u32,
        mask_words: usize,
        blur: u32,
        readback: *mut u32,
    ) -> i32;
    fn exec_anomalous_vesper_radeon_close();
}

pub fn open(window: bool, software: bool, queue_rgb: bool) -> Option<i32> {
    let paint = concat!(include_str!("paint.comp"), "\0");
    let blur = concat!(include_str!("blur.comp"), "\0");
    // SAFETY: these NUL-terminated fixed programs and 193 roots are static.
    let backend = unsafe {
        exec_anomalous_vesper_radeon_open(
            paint.as_ptr().cast(),
            blur.as_ptr().cast(),
            raster::gradient_roots().as_ptr(),
            i32::from(window),
            i32::from(software),
            i32::from(queue_rgb),
        )
    };
    if backend != if software { 2 } else { 1 } {
        eprintln!("Vesper Radeon could not select the requested renderer");
        close();
        return None;
    }
    Some(backend)
}

pub fn draw(packet: &scene::packet, pixels: Option<&mut [u32]>) -> bool {
    let readback = match pixels {
        Some(buf) if buf.len() == raster::width * raster::height => buf.as_mut_ptr(),
        Some(_) => return false,
        None => ptr::null_mut(),
    };
    // SAFETY: Every count is derived from the corresponding contiguous
    // vector. Readback requires a full-sized output allocation.
    let ok = unsafe {
        exec_anomalous_vesper_radeon_draw(
            packet.commands.as_ptr().cast(),
            packet.commands.len(),
            packet.tiles.as_ptr(),
            packet.tiles.len(),
            if packet.masks_changed {
                packet.masks.as_ptr()
            } else {
                ptr::null()
            },
            packet.masks.len(),
            packet.blur,
            readback,
        )
    };
    ok == 1
}

pub fn close() {
    // SAFETY: The sole session and its context belong to the entry thread.
    unsafe { exec_anomalous_vesper_radeon_close() };
}
