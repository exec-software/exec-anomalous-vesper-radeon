// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! The session owns a display list. The device sees bounded, ordered tile
//! lists and unrounded glyph masks. No part of the guest ABI carries pixels.
use raster::{capacity, composition, height, primitive, width};
use std::collections::HashMap;

const tile: usize = 16;
const columns: usize = width / tile;
const tile_count: usize = columns * (height / tile);
const _: () = assert!(width == 1024 && height == 768 && capacity == 1792);

#[derive(Default)]
pub struct packet {
    // Each record matches the four std430 vectors in paint.comp.
    pub commands: Vec<[u32; 16]>,
    pub tiles: Vec<u32>,
    pub masks: Vec<u32>,
    pub masks_changed: bool,
    pub blur: u32,
    bins: Vec<Vec<u32>>,
    glyphs: HashMap<(u8, i32), u32>,
}

impl packet {
    // Cache each requested outline at a canonical origin across frames
    // with room for the left overhang. Placement and clipping stay on the GPU.
    fn glyph(&mut self, ascii: u8, size: i32) -> u32 {
        *self.glyphs.entry((ascii, size)).or_insert_with(|| {
            let base = self.masks.len();
            let stride = (8 + size) as usize;
            let end = base + stride * (size + 2 * (size / 4)) as usize;
            assert!(end <= capacity * 104 * 144, "Vesper glyph store exhausted");
            self.masks.resize(end, 0);
            for (row, dst) in self.masks[base..].chunks_exact_mut(stride).enumerate() {
                raster::glyph_coverage(
                    8,
                    row as i64 - i64::from(size / 4),
                    i64::from(size),
                    ascii,
                    |left, span| {
                        for (pixel, &area) in dst[left..left + span.len()].iter_mut().zip(span) {
                            *pixel = u32::from(area);
                        }
                    },
                );
            }
            base as u32
        })
    }

    fn record(
        &mut self,
        group: usize,
        clip: [u16; 4],
        opacity: u8,
        tag: u8,
        coords: [i16; 4],
        colour: [u8; 3],
    ) {
        if opacity == 0 {
            return;
        }
        let [x, y, end, bottom] = coords.map(i32::from);
        let mut pos = coords.map(i32::from);
        let mut extra = 0;
        let [left, top, right, low] = match tag {
            0 | 128..=255 => pos,
            1 => {
                let dx = i64::from(end - x);
                let dy = i64::from(bottom - y);
                extra = (16 * (dx * dx + dy * dy)).isqrt() as u32;
                [x.min(end), y, x.max(end) + 1, bottom + 1]
            }
            2 => {
                let rx = (end & 4095) + 1;
                let ry = (bottom & 4095) + 1;
                extra = (((end >> 12) & 15) | ((bottom >> 8) & 240)) as u32;
                pos = [x, y, rx, ry];
                [x - rx + 1, y - ry + 1, x + rx, y + ry]
            }
            3 => [0, 0, width as i32, height as i32],
            32..=126 => {
                let size = end;
                pos = [x - 8, y - size / 4, size + 8, size + 2 * (size / 4)];
                [pos[0], pos[1], x + size, bottom]
            }
            _ => unreachable!("unknown workspace primitive"),
        };
        let [l, t, r, b] = clip.map(i32::from);
        let (left, top, right, low) = (left.max(l), top.max(t), right.min(r), low.min(b));
        if left >= right || top >= low {
            return;
        }
        if (32..=126).contains(&tag) {
            extra = self.glyph(tag, end);
        }
        let index = self.commands.len() as u32;
        let mut cmd = [0; 16];
        cmd[..4].copy_from_slice(&pos.map(|v| v as u32));
        cmd[4..7].copy_from_slice(&colour.map(u32::from));
        cmd[7] = u32::from(tag);
        cmd[8..12].copy_from_slice(&clip.map(u32::from));
        cmd[12..15].copy_from_slice(&[group as u32, u32::from(opacity), extra]);
        self.commands.push(cmd);
        for row in (top as usize / tile)..(low as usize).div_ceil(tile) {
            for col in (left as usize / tile)..(right as usize).div_ceil(tile) {
                self.bins[row * columns + col].push(index);
            }
        }
    }

    pub fn build(&mut self, layers: &composition, ops: &[primitive]) {
        assert!(ops.len() <= capacity);
        self.bins.resize_with(tile_count, Vec::new);
        self.commands.clear();
        // Keep a small session atlas for recurring glyphs. Evict only between
        // frames. Even an all-new list at size 96 must fit after eviction.
        if self.masks.len() > 1024 * 1024 || self.masks.len() > (capacity - ops.len()) * 104 * 144 {
            self.glyphs.clear();
            self.masks.clear();
        }
        let retained = self.masks.len();
        self.blur = layers
            .visit(ops, |g, clip, a, tag, coords, rgb| {
                self.record(g, clip, a, tag, coords, rgb);
            })
            .unwrap_or(0) as u32;
        self.masks_changed = retained == 0 || retained != self.masks.len();
        self.tiles.clear();
        self.tiles.resize(tile_count + 1, 0);
        for (i, bin) in self.bins.iter_mut().enumerate() {
            self.tiles[i] = self.tiles.len() as u32;
            self.tiles.append(bin);
        }
        self.tiles[tile_count] = self.tiles.len() as u32;
    }
}
