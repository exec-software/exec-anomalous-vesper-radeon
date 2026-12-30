// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! One QEMU peer, one outstanding VRQ1 request and one unshared EGL context.
//! Only copied wire records cross into the scene decoder and GL packetizer.
#![allow(non_camel_case_types, non_upper_case_globals)]
mod renderer;
mod scene;

use raster::{capacity, composition, height, primitive, width};
use std::{
    io::Write,
    ptr::NonNull,
    sync::atomic::{
        AtomicU32,
        Ordering::{Acquire, Relaxed, Release},
    },
    time::Duration,
};

const region_size: usize = 4 * 1024 * 1024;
const magic: u32 = u32::from_le_bytes(*b"VRQ1");
const request: usize = 16;
const completion: usize = 20;
const status: usize = 24;
const header_bytes: usize = if cfg!(vesper_sdma_va) { 152 } else { 96 };
#[cfg(vesper_sdma)]
const request_words: usize = if cfg!(vesper_sdma_va) { 22 } else { 10 };
const transfer_tag: u32 = if cfg!(vesper_sdma_va) {
    u32::from_le_bytes(*b"SDM2")
} else if cfg!(vesper_sdma) {
    u32::from_le_bytes(*b"SDM1")
} else {
    0
};
const records_start: usize = 4096;
const pixels_start: usize = 32768;
// The final paint pass writes RGB8 first, followed by a private alpha
// plane. Only the RGB prefix belongs to VRQ1.
const rgb_words: usize = width * height * 3 / 4;
const _: () = assert!(width % 4 == 0);
const record_size: usize = 12;
const layer_limit: usize = 24;
const _: () = assert!(records_start + (capacity + layer_limit) * record_size <= pixels_start);
const _: () = assert!(pixels_start + width * height * 3 <= region_size);

unsafe extern "C" {
    #[cfg(vesper_sdma)]
    fn exec_anomalous_vesper_radeon_sdma_stopping() -> i32;
    #[cfg(vesper_sdma)]
    #[cfg_attr(
        vesper_sdma_va,
        link_name = "exec_anomalous_vesper_radeon_sdma_prepare_va"
    )]
    fn exec_anomalous_vesper_radeon_sdma_prepare(
        sequence: u32,
        slot: u32,
        words: *const u32,
    ) -> i32;
    #[cfg(vesper_sdma_va)]
    fn exec_anomalous_vesper_radeon_sdma_receipt_va(sequence: u32) -> u64;
    fn exec_anomalous_vesper_radeon_queue_map(fd: i32, size: usize) -> *mut AtomicU32;
    fn exec_anomalous_vesper_radeon_queue_unmap(base: *mut AtomicU32, size: usize);
    fn exec_anomalous_vesper_radeon_queue_wake_valid(fd: i32) -> i32;
    fn exec_anomalous_vesper_radeon_queue_wake(fd: i32);
}

struct queue {
    base: NonNull<AtomicU32>,
    wake_fd: Option<i32>,
}

impl Drop for queue {
    fn drop(&mut self) {
        // SAFETY: map returns one owned mapping of the requested length.
        unsafe { exec_anomalous_vesper_radeon_queue_unmap(self.base.as_ptr(), region_size) }
    }
}

impl queue {
    fn open(fd: i32, wake_fd: Option<i32>) -> Option<Self> {
        // SAFETY: the Linux adapter checks the descriptor, size and seals.
        let base = unsafe { exec_anomalous_vesper_radeon_queue_map(fd, region_size) };
        let shared = Self {
            base: NonNull::new(base)?,
            wake_fd,
        };
        (0..header_bytes)
            .step_by(4)
            .all(|at| shared.load(at) == 0)
            .then_some(shared)
    }

    fn word(&self, at: usize) -> &AtomicU32 {
        assert!(at < region_size && at % 4 == 0);
        // SAFETY: mmap is page aligned and cannot be shrunk. Every access
        // is an aligned atomic word wholly inside this live mapping.
        unsafe { self.base.add(at / 4).as_ref() }
    }

    fn load(&self, at: usize) -> u32 {
        u32::from_le(self.word(at).load(Relaxed))
    }

    fn store(&self, at: usize, value: u32) {
        self.word(at).store(value.to_le(), Relaxed);
    }

    fn next(&self) -> u32 {
        u32::from_le(self.word(request).load(Acquire))
    }

    fn publish(&self, provider: u32) {
        self.store(4, 1);
        self.store(8, region_size as u32);
        self.store(12, provider);
        self.store(28, transfer_tag);
        self.word(0).store(magic.to_le(), Release);
    }

    fn scene(
        &self,
        provider: u32,
        last: u32,
        sequence: u32,
    ) -> Option<(composition, Vec<primitive>)> {
        if last.checked_add(1)? != sequence
            || self.load(0) != magic
            || self.load(4) != 1
            || self.load(8) != region_size as u32
            || self.load(12) != provider
            || self.load(completion) != last
            || self.load(28) != transfer_tag
        {
            return None;
        }
        let [ops, layers, blur, len] = [32, 36, 40, 44].map(|at| self.load(at) as usize);
        if !(1..=capacity).contains(&ops)
            || layers > layer_limit
            || blur > layers
            || len != record_size * (ops + layers)
        {
            return None;
        }
        let mut records = Vec::with_capacity(len);
        for at in (records_start..records_start + len).step_by(4) {
            records.extend_from_slice(&self.load(at).to_le_bytes());
        }
        if self.next() != sequence {
            return None;
        }
        composition::decode_scene(ops, layers, blur, &records)
    }

    #[cfg(vesper_sdma)]
    fn transfer(&self) -> [u32; request_words] {
        // The two existing receipt words at 88 and 92 are host-owned.
        // Copy the VA mapping records following them into private scratch.
        std::array::from_fn(|i| {
            self.load(if i < 10 {
                48 + i * 4
            } else {
                96 + (i - 10) * 4
            })
        })
    }

    #[cfg(vesper_sdma)]
    fn receipt(&self, last: u32, ib: u64) -> bool {
        let prior = if last == 0 { 0 } else { 1 + ((last - 1) & 1) };
        self.load(88) == last
            && self.load(92) == prior
            && (!cfg!(vesper_sdma_va)
                || (self.load(144) == ib as u32 && self.load(148) == (ib >> 32) as u32))
    }

    #[cfg(vesper_sdma)]
    fn prepare(
        &self,
        last: u32,
        ib: u64,
        sequence: u32,
        transfer: &[u32; request_words],
    ) -> Result<(), &'static str> {
        if transfer[0] != sequence || !self.receipt(last, ib) || self.next() != sequence {
            return Err("stale SDMA transfer");
        }
        // SAFETY: This is a private, checked-length snapshot. The adapter
        // checks eight packet words and, in SDM2, twelve mapping words.
        // Both entry points finish synchronously and retain no pointer.
        if unsafe {
            exec_anomalous_vesper_radeon_sdma_prepare(sequence, transfer[1], transfer[2..].as_ptr())
        } != 1
        {
            return Err("invalid SDMA packet");
        }
        Ok(())
    }

    fn complete(&self, sequence: u32, rgb: Option<&[u32]>) {
        if let Some(words) = rgb {
            assert_eq!(words.len(), rgb_words);
            for (i, &word) in words.iter().enumerate() {
                self.store(pixels_start + 4 * i, word);
            }
        }
        #[cfg(vesper_sdma)]
        if rgb.is_some() {
            // Only a finished copy can advance the receipt. Slot numbers
            // here are one-based to distinguish slot zero from no receipt.
            self.store(88, sequence);
            self.store(92, 1 + ((sequence - 1) & 1));
        }
        self.store(status, if rgb.is_some() { 1 } else { 2 });
        self.word(completion).store(sequence.to_le(), Release);
        if let Some(fd) = self.wake_fd {
            // SAFETY: The validated socket stays open for the process lifetime.
            // The adapter attempts one nonblocking send after publication.
            unsafe { exec_anomalous_vesper_radeon_queue_wake(fd) }
        }
    }
}

struct compositor {
    packet: scene::packet,
    pixels: Vec<u32>,
    verify: bool,
}

impl compositor {
    fn render(&mut self, layers: &composition, ops: &[primitive]) -> Result<(), &'static str> {
        // Each 16x16 tile visit can invoke the command for at most 256
        // pixels per paint pass. A single blur can add one more paint pass.
        let budget = scene::budget {
            tile_references: 262_144,
            glyph_words: 1_048_576,
        };
        if !self.packet.build(layers, ops, Some(budget)) {
            return Err("scene exceeds work budget");
        }
        if !renderer::draw(&self.packet, Some(&mut self.pixels)) {
            return Err("scene composition or readback failed");
        }
        if self.verify {
            // Compare the actual packed output with independently rasterized
            // RGB8 rows before publishing a single shared word.
            let (rgb, alpha) = self.pixels.split_at(rgb_words);
            let mut matches = alpha.iter().all(|&word| word == u32::MAX);
            layers.rows(ops, |y, row| {
                const stride: usize = width * 3 / 4;
                matches &= rgb[y * stride..(y + 1) * stride]
                    .iter()
                    .zip(row.chunks_exact(4))
                    .all(|(word, bytes)| word.to_le_bytes() == bytes);
            });
            if !matches {
                return Err("GPU output differs from workspace rasterizer");
            }
        }
        Ok(())
    }
}

fn serve(shared: queue, provider: u32) -> Result<(), &'static str> {
    let mut device = compositor {
        packet: scene::packet::default(),
        pixels: vec![0; width * height],
        verify: std::env::var_os("ANOMALOUS_RADEON_QUEUE_VERIFY").as_deref() == Some("1".as_ref()),
    };
    shared.publish(provider);
    println!("Vesper queue ready");
    std::io::stdout()
        .flush()
        .map_err(|_| "ready signal failed")?;
    let mut last = 0;
    #[cfg(vesper_sdma_va)]
    let mut ib = 0u64;
    #[cfg(all(vesper_sdma, not(vesper_sdma_va)))]
    let ib = 0u64;
    loop {
        // SAFETY: The SDMA bridge reads only its sig_atomic_t stop flag.
        // Finish any in-flight submission before closing the owned mappings.
        #[cfg(vesper_sdma)]
        if unsafe { exec_anomalous_vesper_radeon_sdma_stopping() } != 0 {
            return Ok(());
        }
        let sequence = shared.next();
        if sequence == last {
            std::thread::sleep(Duration::from_millis(1));
            continue;
        }
        #[cfg(vesper_sdma)]
        let transfer = shared.transfer();
        let result = shared
            .scene(provider, last, sequence)
            .ok_or("invalid request")
            .and_then(|(layers, ops)| {
                #[cfg(vesper_sdma)]
                shared.prepare(last, ib, sequence, &transfer)?;
                device.render(&layers, &ops)
            });
        if let Err(reason) = result {
            shared.complete(sequence, None);
            return Err(reason);
        }
        #[cfg(vesper_sdma)]
        if shared.transfer() != transfer
            || shared.load(28) != transfer_tag
            || !shared.receipt(last, ib)
            || shared.load(completion) != last
        {
            shared.complete(sequence, None);
            return Err("SDMA transfer changed during rendering");
        }
        if shared.next() != sequence {
            shared.complete(sequence, None);
            return Err("request changed during rendering");
        }
        #[cfg(vesper_sdma_va)]
        {
            // SAFETY: The single-owner adapter returns a scalar only for
            // the completed ticket after fence, reset and revocation checks.
            ib = unsafe { exec_anomalous_vesper_radeon_sdma_receipt_va(sequence) };
            let requested = u64::from(transfer[18]) | (u64::from(transfer[19]) << 32);
            if ib == 0 || ib != requested {
                shared.complete(sequence, None);
                return Err("wrong SDMA command page");
            }
            shared.store(144, ib as u32);
            shared.store(148, (ib >> 32) as u32);
        }
        shared.complete(sequence, Some(&device.pixels[..rgb_words]));
        if device.verify {
            eprintln!("Vesper queue verified sequence {sequence}");
        }
        last = sequence;
    }
}

fn main() -> Result<(), &'static str> {
    let mut args = std::env::args().skip(1);
    let software = match args.next().as_deref() {
        Some("queue") => false,
        Some("queue-reference") => true,
        _ => return Err("expected queue or queue-reference"),
    };
    let fd = args
        .next()
        .and_then(|s| s.parse().ok())
        .ok_or("expected an inherited queue descriptor")?;
    let wake_fd = match args.next().as_deref() {
        None => None,
        Some("--wake-fd") => {
            let wake = args
                .next()
                .and_then(|s| s.parse().ok())
                .filter(|_| args.next().is_none())
                .ok_or("expected --wake-fd N")?;
            // SAFETY: Check the inherited descriptor before opening any device.
            if wake == fd || unsafe { exec_anomalous_vesper_radeon_queue_wake_valid(wake) } != 1 {
                return Err("--wake-fd requires an unnamed Unix stream socketpair");
            }
            Some(wake)
        }
        _ => return Err("expected optional --wake-fd N"),
    };
    let shared = queue::open(fd, wake_fd).ok_or("expected a fresh, size-sealed 4 MiB queue")?;
    let backend = renderer::open(false, software, true).ok_or("renderer unavailable")?;
    let result = serve(shared, backend as u32 + 2);
    renderer::close();
    result
}
