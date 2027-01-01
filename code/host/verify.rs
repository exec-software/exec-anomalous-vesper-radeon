// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

use super::session;
use raster::{composition, primitive, width};
use std::{io::Write, path::PathBuf};

const fn pointer(x: i64, y: i64, down: bool) -> i64 {
    (1 + down as i64) * 1_000_000 + x + y * 1024
}

// Each pair names the completed presentation and the next private input.
// Retain the guest's six-step animations. A wait with no input is -2.
pub const steps: &[(&str, i64)] = &[
    ("desktop", 28),
    ("stage-1", -2),
    ("stage-2", -2),
    ("stage-3", -2),
    ("stage-4", -2),
    ("stage-5", -2),
    // Match the QEMU card-motion trace, including the interrupted Home
    // and reversal. The session card displays the number of input events.
    ("cards-stage", 35),
    ("interrupt", 35),
    ("reverse-1", -2),
    ("reverse-2", -2),
    ("reverse-3", -2),
    ("reverse-4", -2),
    ("reverse-5", -2),
    ("cards-reverse", 35),
    ("home-1", -2),
    ("home-2", -2),
    ("home-3", -2),
    ("home-4", -2),
    ("home-5", -2),
    ("cards-free", 46),
    ("cards-enabled", 1),
    ("return", pointer(484, 584, false)),
    ("hover-grip", pointer(484, 584, true)),
    ("hold-grip", pointer(539, 643, true)),
    ("drag-grip", pointer(539, 643, false)),
    ("resize", 31),
    ("settings", 208),
    ("shortcuts-row", 208),
    ("display-row", 28),
    ("display", 1),
    ("closed", 512 + 37),
    ("palette", 1),
    ("dismissed", 20),
    ("light", 15),
    ("other-desk", 50),
    ("live", -2),
    ("animated", 50),
    // Open Canvas on the light Input desk with one particle tick elapsed.
    ("paused", 46),
    ("tide-canvas", 208),
    ("tide-plain-row", 208),
    ("tide-particles-row", 208),
    ("tide-source-row", 28),
    ("tide-applied", 1),
    ("tide-light", 50),
    ("tide-live", -2),
    ("tide-animated", 50),
    ("tide-paused", 20),
    ("tide-dark", 16),
];

// A seeded check uses T twice, then Q. With no timer events every bit
// except the theme must survive both presentations, even for a live canvas.
pub const canvas_steps: &[(&str, i64)] = &[
    ("canvas-seed", 20),
    ("canvas-toggle", 20),
    ("canvas-restore", 16),
];

pub fn canvas_applied(frame: usize, seed: u32, applied: Option<u32>) {
    let expected = match frame {
        1 => None,
        2 => Some(seed ^ 0x8000),
        3 => Some(seed),
        _ => unreachable!(),
    };
    assert_eq!(applied, expected, "Canvas profile on frame {frame}");
}

// Visit both desks, grow the selected Input card with Shift+Right, undo
// with Ctrl+Z, then switch back. A constrained card may already be at its limit.
pub const desks_steps: &[(&str, i64)] = &[
    ("desks-workspace", 15),
    ("desks-input", 256 + 205),
    ("desks-resize", 512 + 44),
    ("desks-undo", 15),
    ("desks-return", 16),
];

fn free(snapshot: i64) -> bool {
    (snapshot >> 44) & 3 == 0 || snapshot & (1 << 46) != 0
}

fn bounds(word: i64) -> [u16; 4] {
    let x = (word & 1023) as u16;
    let y = ((word >> 10) & 1023) as u16;
    let w = ((word >> 20) & 1023) as u16;
    let h = ((word >> 30) & 1023) as u16;
    [x, y, x + w, y + h]
}

pub fn desks_frame(s: &session, seed: [i64; 4]) {
    let mut resized = seed;
    let left = seed[2];
    if free(left) {
        let card = 2 + ((left >> 47) & 1) as usize;
        let right = bounds(seed[card])[2];
        resized[card] += i64::from((1016 - right).min(10)) << 20;
    } else if (left >> 44) & 3 == 1 {
        resized[2] += (757 - (left >> 48)).min(10) << 48;
    }
    let frame = s.frame + 1;
    let expected = match frame {
        3 if resized != seed => Some(resized),
        4 if resized != seed => Some(seed),
        _ => None,
    };
    assert_eq!(s.desks_pending, expected, "desk edit on frame {frame}");
    assert_eq!(s.canvas_pending, None, "unexpected Canvas edit");

    // A GPU and CPU drawing the same default rectangles would still match.
    // Independently check the restored layers in back-to-front order.
    let words = if frame == 3 { resized } else { seed };
    let start = if (2..=4).contains(&frame) { 2 } else { 0 };
    if !free(words[start]) {
        return;
    }
    let front = ((words[start] >> 47) & 1) as usize;
    let mut cards = Vec::new();
    let mut last_group = None;
    s.layers
        .visit(&s.operations, |group, rect, opacity, _, _, _| {
            if opacity == 234 && last_group != Some(group) {
                cards.push(rect);
                last_group = Some(group);
            }
        });
    assert_eq!(
        cards,
        [
            bounds(words[start + 1 - front]),
            bounds(words[start + front])
        ],
        "free cards on frame {frame}"
    );
}

pub fn fixtures(s: &mut session) {
    assert_eq!(s.usage, [0; 2]);
    s.render("empty");
    assert_eq!(s.usage, [1792 << 16, 24 << 16]);
    for (palette, prefix) in [(0, "tide"), (1, "lagoon"), (2, "iris")] {
        for (suffix, phase, light) in [
            ("dark-first", 0, 0),
            ("dark-last", 511, 0),
            ("light-first", 0, 1),
            ("light-last", 511, 1),
        ] {
            s.operations
                .push(primitive::ember_tide_palette(phase, light, palette));
            s.render(&format!("{prefix}-{suffix}"));
        }
    }
    s.operations.extend([
        primitive::rectangle(0, 0, 1024, 768, 0x03214a),
        primitive::gradient(-35, 767, 4096, 4095, 0x90aabb, 255),
        primitive::gradient(100, 73, 1, 1, 0xff6633, 255),
        primitive::edge_wash(0xffeccb, 255, 99),
    ]);
    assert!(s.layers.begin(4, 10, -3, 1010, 780, 129));
    s.operations.extend([
        primitive::rounded(-18, -27, 301, 299, 127, 0xdd5533),
        primitive::stroke(32767, -32768, -32768, 32767, 0x3311cc),
        primitive::stroke(-32768, -32768, 32767, 32767, 0x113377),
        primitive::character(-9, 11, 96, 0xff33cc, 65),
        primitive::character(1010, 752, 96, 0x3399cc, 65),
    ]);
    assert!(s.layers.begin(9, 0, 0, 1024, 768, 0));
    s.operations
        .push(primitive::rectangle(0, 0, 1024, 768, 0xffffff));
    s.render("limits");
    assert_eq!(s.usage, [(1792 << 16) | 10, (24 << 16) | 2]);
    assert!(s.layers.begin(0, 0, 0, 1024, 768, 255));
    s.operations
        .push(primitive::rounded(0, 0, 1024, 768, 29, 0xf7b812));
    assert!(s.layers.blur_before_next_group());
    for _ in 2..=24 {
        assert!(s.layers.begin(1, 0, 0, 1024, 768, 200));
    }
    s.operations
        .push(primitive::character(207, 0, 77, 0x118833, 81));
    s.render("blur-boundary");
    assert_eq!(s.usage, [(1792 << 16) | 2, (24 << 16) | 24]);
}

pub fn compare(name: &str, pixels: &[u32], layers: &composition, ops: &[primitive], blur: u32) {
    // A visual comparison alone would pass if both renderers still drew
    // the previous source. Check activation, idle progress and pause too.
    let tide = match name {
        "tide-applied" | "tide-light" | "tide-live" => Some((1, 1)),
        "tide-animated" | "tide-paused" => Some((2, 1)),
        "tide-dark" => Some((2, 0)),
        _ => None,
    };
    if let Some((phase, light)) = tide {
        layers.visit(&ops[..1], |group, _, _, tag, pos, _| {
            assert_eq!((group, tag, pos), (0, 4, [phase, light, 0, 0]), "{name}");
        });
        assert_eq!(blur != 0, name == "tide-applied");
    }
    // Independent marks from the guest smoke test check input replay.
    let mark = match name {
        "desktop" | "cards-free" => Some((65, 195, 0x994132)),
        "cards-stage" | "cards-reverse" => Some((50, 94, 0x8a3d2f)),
        "cards-enabled" => Some((770, 446, 0xc44e3a)),
        "display" => Some((224, 185, 0xb94b38)),
        "palette" => Some((251, 123, 0xb14836)),
        _ => None,
    };
    if let Some((x, y, rgb)) = mark {
        let [r, g, b, _] = pixels[y * width + x].to_le_bytes();
        assert_eq!(u32::from_be_bytes([0, r, g, b]), rgb, "{name} scene mark");
    }
    let mut differences = 0;
    layers.rows(ops, |y, row| {
        for (x, rgb) in row.chunks_exact(3).enumerate() {
            let actual = pixels[y * width + x];
            let expected = u32::from_le_bytes([rgb[0], rgb[1], rgb[2], 255]);
            if actual != expected {
                if differences == 0 {
                    eprintln!("{name} first difference at ({x}, {y}) expected {expected:08x}, got {actual:08x}");
                }
                differences += 1;
            }
        }
    });
    if let Some(dir) = std::env::var_os("ANOMALOUS_RADEON_CAPTURE") {
        let path = PathBuf::from(dir).join(format!("{name}.ppm"));
        let mut output = std::io::BufWriter::new(std::fs::File::create_new(path).unwrap());
        output.write_all(b"P6\n1024 768\n255\n").unwrap();
        for packed in pixels {
            output.write_all(&packed.to_le_bytes()[..3]).unwrap();
        }
        output.flush().unwrap();
    }
    println!(
        "{name} commands={} blur={blur} differences={differences}",
        ops.len()
    );
    if differences != 0 {
        super::finish(1);
    }
}
