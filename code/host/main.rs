// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! Host-only adapter for the *linked* freestanding Ny/Matrix desktop.
//! The private imports mirror workspace-service. No graphics library or
//! hosted transport enters the guest image.
#![allow(non_camel_case_types, non_upper_case_globals)]
mod scene;
mod verify;

use raster::{capacity, composition, primitive};
use std::{cell::RefCell, ffi::c_char, ptr};

unsafe extern "C" {
    fn nyrt_heap_init(base: *mut u8, size: u64);
    fn __ny_entry() -> i32;
    static exec_anomalous_vesper_radeon_strings_start: u8;
    static exec_anomalous_vesper_radeon_strings_end: u8;
    fn exec_anomalous_vesper_radeon_open(
        paint: *const c_char,
        blur: *const c_char,
        roots: *const u32,
        window: i32,
        software: i32,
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
    fn exec_anomalous_vesper_radeon_input(wakes: i32) -> i64;
    fn exec_anomalous_vesper_radeon_close();
}

struct session {
    backend: i32,
    check: bool,
    frame: usize,
    operations: Vec<primitive>,
    layers: composition,
    packet: scene::packet,
    pixels: Vec<u32>,
}

impl session {
    fn render(&mut self, name: &str) {
        let packet = &mut self.packet;
        packet.build(&self.layers, &self.operations);
        let readback = if self.check {
            self.pixels.as_mut_ptr()
        } else {
            ptr::null_mut()
        };
        // SAFETY: Every count is derived from the corresponding contiguous
        // vector. Only comparisons supply a full-sized output allocation.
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
        if ok != 1 {
            finish(1);
        }
        if self.check {
            verify::compare(
                name,
                &self.pixels,
                &self.layers,
                &self.operations,
                packet.blur,
            );
        }
        self.operations.clear();
        self.layers = composition::new();
    }
}

thread_local! {
    static active: RefCell<Option<session>> = const { RefCell::new(None) };
}

fn with_session(f: impl FnOnce(&mut session) -> i64) -> i64 {
    active.with_borrow_mut(|current| f(current.as_mut().expect("no active desktop")))
}

fn finish(status: i32) -> ! {
    // SAFETY: The sole session and its context belong to the entry thread.
    unsafe { exec_anomalous_vesper_radeon_close() };
    std::process::exit(status)
}

#[unsafe(no_mangle)]
extern "C" fn __ny_host_fail(_message: *const u8) -> ! {
    eprintln!("Vesper Radeon guest failed");
    finish(1)
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_byte(text: *const u8, index: i64) -> i64 {
    let start = (&raw const exec_anomalous_vesper_radeon_strings_start).addr();
    let end = (&raw const exec_anomalous_vesper_radeon_strings_end).addr();
    if !(0..96).contains(&index) || !(start..end).contains(&text.addr()) {
        return 0;
    }
    let mut result = 0;
    for offset in 0..(end - text.addr()).min(97) {
        // SAFETY: strings.ld admits only the Ny literal pool. Read one byte
        // at a time, stopping at the terminator of the supplied literal.
        let byte = unsafe { text.wrapping_add(offset).read_volatile() };
        if byte == 0 {
            return result;
        }
        if offset == index as usize {
            result = i64::from(byte);
        }
    }
    0
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_display_word(index: i64) -> i64 {
    // No emulated PCI or EDID facts. The private provider slot is separate.
    if index == 12 {
        with_session(|s| i64::from(s.backend))
    } else {
        0
    }
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_advance(ascii: i64, size: i64) -> i64 {
    raster::advance(ascii, size)
}

fn push(op: primitive) -> i64 {
    with_session(|s| {
        assert!(s.operations.len() < capacity);
        s.operations.push(op);
        0
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_rect(
    x: i64,
    y: i64,
    w: i64,
    h: i64,
    rgb: i64,
) -> i64 {
    push(primitive::rectangle(x, y, w, h, rgb))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_round(
    x: i64,
    y: i64,
    w: i64,
    h: i64,
    r: i64,
    rgb: i64,
) -> i64 {
    push(primitive::rounded(x, y, w, h, r, rgb))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_line(
    x: i64,
    y: i64,
    x2: i64,
    y2: i64,
    rgb: i64,
) -> i64 {
    push(primitive::stroke(x, y, x2, y2, rgb))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_radial(
    x: i64,
    y: i64,
    rx: i64,
    ry: i64,
    rgb: i64,
    alpha: i64,
) -> i64 {
    push(primitive::gradient(x, y, rx, ry, rgb, alpha))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_vignette(rgb: i64, alpha: i64, start: i64) -> i64 {
    push(primitive::edge_wash(rgb, alpha, start))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_glyph(
    x: i64,
    y: i64,
    size: i64,
    rgb: i64,
    ascii: i64,
) -> i64 {
    push(primitive::character(x, y, size, rgb, ascii))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_layer(
    x: i64,
    y: i64,
    w: i64,
    h: i64,
    opacity: i64,
) -> i64 {
    with_session(|s| {
        assert!(s.layers.begin(s.operations.len(), x, y, w, h, opacity));
        0
    })
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_blur() -> i64 {
    with_session(|s| {
        assert!(s.layers.blur_before_next_group());
        0
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_present() -> i64 {
    with_session(|s| {
        let name = if s.check {
            verify::steps[s.frame].0
        } else {
            ""
        };
        s.render(name);
        s.frame += 1;
        0
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_input(wakes: i64) -> i64 {
    assert!((0..=16).contains(&wakes));
    with_session(|s| {
        if s.check {
            let event = verify::steps[s.frame - 1].1;
            assert!(
                event != -2 || wakes > 0,
                "unexpected idle in blocked desktop"
            );
            return event;
        }
        // SAFETY: events are consumed on the window's owning thread.
        match unsafe { exec_anomalous_vesper_radeon_input(wakes as i32) } {
            -4 => {
                eprintln!("Vesper Radeon input failed");
                finish(1)
            }
            -3 => finish(0),
            event => event,
        }
    })
}

#[repr(align(16))]
struct arena([u8; 4096]);

fn main() {
    let mode = std::env::args().nth(1).unwrap_or_default();
    let (check, software) = match mode.as_str() {
        "run" => (false, false),
        "check" => (true, false),
        "reference" => (true, true),
        _ => {
            eprintln!("expected run, check or reference");
            std::process::exit(2);
        }
    };
    let paint = concat!(include_str!("paint.comp"), "\0");
    let blur = concat!(include_str!("blur.comp"), "\0");
    // SAFETY: these NUL-terminated fixed programs and 193 roots are static.
    let backend = unsafe {
        exec_anomalous_vesper_radeon_open(
            paint.as_ptr().cast(),
            blur.as_ptr().cast(),
            raster::gradient_roots().as_ptr(),
            i32::from(!check),
            i32::from(software),
        )
    };
    if backend != if software { 2 } else { 1 } {
        eprintln!("Vesper Radeon could not select the requested renderer");
        finish(1);
    }
    if (&raw const exec_anomalous_vesper_radeon_strings_start).addr()
        >= (&raw const exec_anomalous_vesper_radeon_strings_end).addr()
    {
        eprintln!("Missing Ny literal pool");
        finish(1);
    }
    let mut current = session {
        backend,
        check,
        frame: 0,
        operations: Vec::with_capacity(capacity),
        layers: composition::new(),
        packet: scene::packet::default(),
        pixels: Vec::new(),
    };
    if check {
        current.pixels.resize(raster::width * raster::height, 0);
        verify::fixtures(&mut current);
    }
    active.set(Some(current));
    let mut region = arena([0; 4096]);
    // SAFETY: same private, aligned heap and synchronous ABI as the guest.
    let status = unsafe {
        nyrt_heap_init(region.0.as_mut_ptr(), region.0.len() as u64);
        __ny_entry()
    };
    if check {
        let current = active.take().unwrap();
        assert_eq!(current.frame, verify::steps.len());
        assert_eq!(status, 0);
        println!("Uniscreen matched all {} guest frames", current.frame);
    }
    finish(status)
}
