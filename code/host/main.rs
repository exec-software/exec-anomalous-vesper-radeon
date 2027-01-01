// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! Host-only adapter for the *linked* freestanding Ny/Matrix desktop.
//! The private imports mirror workspace-service. No graphics library or
//! hosted transport enters the guest image.
#![allow(non_camel_case_types, non_upper_case_globals)]
mod canvas;
mod desks;
mod renderer;
mod scene;
mod verify;

use raster::{capacity, composition, primitive};
use std::cell::RefCell;

unsafe extern "C" {
    fn nyrt_heap_init(base: *mut u8, size: u64);
    fn __ny_entry() -> i32;
    static exec_anomalous_vesper_radeon_strings_start: u8;
    static exec_anomalous_vesper_radeon_strings_end: u8;
    fn exec_anomalous_vesper_radeon_input(wakes: i32) -> i64;
}

struct session {
    backend: i32,
    check: bool,
    frame: usize,
    canvas_seed: u32,
    canvas_pending: Option<u32>,
    desks_seed: Option<[i64; 4]>,
    desks_pending: Option<[i64; 4]>,
    desks_applied: Option<[i64; 4]>,
    views: desks::views,
    operations: Vec<primitive>,
    layers: composition,
    usage: [i64; 2],
    packet: scene::packet,
    pixels: Vec<u32>,
}

impl session {
    fn steps(&self) -> &'static [(&'static str, i64)] {
        if self.desks_seed.is_some() {
            verify::desks_steps
        } else if self.canvas_seed == 0 {
            verify::steps
        } else {
            verify::canvas_steps
        }
    }

    fn render(&mut self, name: &str) {
        let packet = &mut self.packet;
        let readback = self.check.then_some(self.pixels.as_mut_slice());
        if !packet.build(&self.layers, &self.operations, None) || !renderer::draw(packet, readback)
        {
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
        self.usage = self.layers.usage_words(self.operations.len());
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
    renderer::close();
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
    // The linked host has no PCI, EDID or guest queue observations.
    match index {
        11 => with_session(|s| i64::from(s.canvas_seed)),
        12 => with_session(|s| i64::from(s.backend)),
        14..=17 => with_session(|s| s.desks_seed.map_or(0, |words| words[index as usize - 14])),
        18..=41 => with_session(|s| s.views.launch[index as usize - 18]),
        42..=43 => with_session(|s| s.usage[index as usize - 42]),
        _ => 0,
    }
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_canvas_profile(profile: i64) -> i64 {
    let Some(word) = canvas::profile(profile) else {
        return 0;
    };
    with_session(|s| {
        s.canvas_pending = Some(word);
        1
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_desks_profile(
    first: i64,
    first_right: i64,
    second: i64,
    second_right: i64,
) -> i64 {
    let Some(words) = desks::profile([first, first_right, second, second_right]) else {
        return 0;
    };
    with_session(|s| {
        s.desks_pending = Some(words);
        1
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_views_profile(
    slot: i64,
    left: i64,
    right: i64,
    name0: i64,
    name1: i64,
) -> i64 {
    with_session(|s| i64::from(s.views.stage(slot, [left, right, name0, name1])))
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_advance(ascii: i64, size: i64) -> i64 {
    raster::advance(ascii, size)
}

fn push(op: primitive) -> i64 {
    with_session(|s| {
        assert!(s.operations.len() < capacity);
        assert!(s.layers.accepts(s.operations.len(), &op));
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
extern "C" fn exec_anomalous_vessel_workspace_ember_tide(phase: i64, light: i64) -> i64 {
    push(primitive::ember_tide(phase, light))
}
#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_ember_tide_palette(
    phase: i64,
    light: i64,
    palette: i64,
) -> i64 {
    push(primitive::ember_tide_palette(phase, light, palette))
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
        let name = if s.check { s.steps()[s.frame].0 } else { "" };
        if s.check
            && let Some(seed) = s.desks_seed
        {
            verify::desks_frame(s, seed);
        }
        s.render(name);
        s.frame += 1;
        let applied = s.canvas_pending.take();
        if s.check && s.canvas_seed != 0 && s.desks_seed.is_none() {
            verify::canvas_applied(s.frame, s.canvas_seed, applied);
        }
        if let Some(profile) = applied {
            let sequence = s.frame;
            println!(
                r#"{{"schema":1,"event":"workspace.canvas_applied","level":"info","sequence":{sequence},"profile":{profile}}}"#
            );
        }
        if let Some(words) = s.desks_pending.take()
            && Some(words) != s.desks_applied
        {
            s.desks_applied = Some(words);
            let sequence = s.frame;
            let [a, b, c, d] = words;
            println!(
                r#"{{"schema":1,"event":"workspace.desks_applied","level":"info","sequence":{sequence},"desks":[{a},{b},{c},{d}]}}"#
            );
        }
        if let Some(words) = s.views.presented() {
            let sequence = s.frame;
            let views = words.map(|word| word.to_string()).join(",");
            println!(
                r#"{{"schema":1,"event":"workspace.views_applied","level":"info","sequence":{sequence},"views":[{views}]}}"#
            );
        }
        0
    })
}

#[unsafe(no_mangle)]
extern "C" fn exec_anomalous_vessel_workspace_input(wakes: i64) -> i64 {
    assert!((0..=16).contains(&wakes));
    with_session(|s| {
        if s.check {
            let event = s.steps()[s.frame - 1].1;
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
    let Some(backend) = renderer::open(!check, software, false) else {
        std::process::exit(1)
    };
    if (&raw const exec_anomalous_vesper_radeon_strings_start).addr()
        >= (&raw const exec_anomalous_vesper_radeon_strings_end).addr()
    {
        eprintln!("Missing Ny literal pool");
        finish(1);
    }
    let desks_seed = desks::seed(std::env::var("ANOMALOUS_RADEON_DESKS").ok().as_deref());
    let mut current = session {
        backend,
        check,
        frame: 0,
        canvas_seed: canvas::seed(std::env::var("ANOMALOUS_RADEON_CANVAS").ok().as_deref()),
        canvas_pending: None,
        desks_seed,
        desks_pending: None,
        desks_applied: desks_seed,
        views: desks::views::seed(std::env::var("ANOMALOUS_RADEON_VIEWS").ok().as_deref())
            .unwrap_or_default(),
        operations: Vec::with_capacity(capacity),
        layers: composition::new(),
        usage: [0; 2],
        packet: scene::packet::default(),
        pixels: Vec::new(),
    };
    if check {
        current.pixels.resize(raster::width * raster::height, 0);
        verify::fixtures(&mut current);
        current.usage = [0; 2];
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
        assert_eq!(current.frame, current.steps().len());
        assert_eq!(current.canvas_pending, None);
        assert_eq!(current.desks_pending, None);
        assert_eq!(current.views.pending, None);
        assert_eq!(status, 0);
        println!("Uniscreen matched all {} guest frames", current.frame);
    }
    finish(status)
}
