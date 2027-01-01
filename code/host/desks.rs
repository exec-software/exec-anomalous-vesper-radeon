// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! Linked Uniscreen snapshots. Validate the complete pair before exposing
//! any word to Ny. Nothing in the GPU queue reads desk settings.

fn rectangle(word: i64) -> bool {
    let x = word & 1023;
    let y = (word >> 10) & 1023;
    let width = (word >> 20) & 1023;
    let height = (word >> 30) & 1023;
    x >= 8 && y >= 56 && width >= 235 && height >= 230 && x + width <= 1016 && y + height <= 712
}

fn desk(left: i64, right: i64) -> bool {
    if left >> 58 != 0 || right >> 40 != 0 || !rectangle(left) || !rectangle(right) {
        return false;
    }
    let kinds = left >> 40;
    if kinds & 3 == (kinds >> 2) & 3 {
        return false;
    }
    let edge = left >> 48;
    match (left >> 44) & 3 {
        0 => edge == 0 && left & (1 << 46) == 0,
        1 => (267..=757).contains(&edge),
        2 => (314..=462).contains(&edge),
        _ => edge == 0,
    }
}

pub fn profile(words: [i64; 4]) -> Option<[i64; 4]> {
    (desk(words[0], words[1]) && desk(words[2], words[3])).then_some(words)
}

pub fn seed(text: Option<&str>) -> Option<[i64; 4]> {
    let mut parts = text?.split(',');
    let mut words = [0; 4];
    for word in &mut words {
        *word = parts.next()?.parse().ok()?;
    }
    if parts.next().is_some() {
        return None;
    }
    profile(words)
}

// A name uses two banks of ten six-bit tokens, each starting at bit zero.
// A zero ends the name and all following fields must be padding.
fn view_name(first: i64, second: i64) -> bool {
    if first >> 60 != 0 || second >> 60 != 0 {
        return false;
    }
    let mut packed = first as u128 | (second as u128) << 60;
    let mut space = true;
    while packed != 0 {
        let token = packed & 63;
        match token {
            1..=26 | 29..=38 => space = false,
            27 if !space => space = true,
            _ => return false,
        }
        packed >>= 6;
    }
    !space
}

fn views_valid(words: &[i64; 24]) -> bool {
    // Only the four child slots form compact, app-local pairs. The two
    // project roots can be named, saved or removed independently.
    for app in words[..16].chunks_exact(8) {
        let first_empty = app[..4] == [0; 4];
        if app[4..] != [0; 4] && (first_empty || app[2..4] == app[6..8]) {
            return false;
        }
    }
    words
        .chunks_exact(4)
        .all(|entry| entry == [0; 4] || (desk(entry[0], entry[1]) && view_name(entry[2], entry[3])))
}

#[allow(non_camel_case_types)]
#[derive(Default)]
pub struct views {
    pub launch: [i64; 24],
    applied: [i64; 24],
    pub pending: Option<[i64; 24]>,
}

impl views {
    pub fn seed(text: Option<&str>) -> Option<Self> {
        let mut parts = text?.split(',');
        let mut launch = [0; 24];
        for word in &mut launch {
            *word = parts.next()?.parse().ok()?;
        }
        if parts.next().is_some() || !views_valid(&launch) {
            return None;
        }
        Some(Self {
            launch,
            applied: launch,
            pending: None,
        })
    }

    pub fn stage(&mut self, slot: i64, words: [i64; 4]) -> bool {
        if self.pending.is_some() || !(0..6).contains(&slot) {
            return false;
        }
        let offset = slot as usize * 4;
        let mut candidate = self.applied;
        if words == [0; 4] && matches!(slot, 0 | 2) {
            candidate.copy_within(offset + 4..offset + 8, offset);
            candidate[offset + 4..offset + 8].fill(0);
        } else {
            candidate[offset..offset + 4].copy_from_slice(&words);
        }
        if !views_valid(&candidate) {
            return false;
        }
        self.pending = Some(candidate);
        true
    }

    pub fn presented(&mut self) -> Option<[i64; 24]> {
        let next = self.pending.take()?;
        if self.applied == next {
            return None;
        }
        self.applied = next;
        Some(next)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const SAMPLE: [i64; 4] = [4804406534186, 378346330664, 156622760586355, 434234372603];

    fn view(name: i64) -> [i64; 4] {
        [SAMPLE[0], SAMPLE[1], name, 0]
    }

    fn join(words: [i64; 24]) -> String {
        words.map(|word| word.to_string()).join(",")
    }

    #[test]
    fn views_reject_malformed_or_partial_libraries() {
        let mut seed = [0; 24];
        seed[..4].copy_from_slice(&view(1));
        seed[4..8].copy_from_slice(&view(2));
        seed[8..12].copy_from_slice(&view(1));
        let text = join(seed);
        assert_eq!(views::seed(Some(&text)).unwrap().launch, seed);
        assert!(views::seed(None).is_none());
        for bad in [
            format!("{text},0"),
            text[..text.rfind(',').unwrap()].to_owned(),
            text.replace("378346330664", "18446744073709551616"),
        ] {
            assert!(views::seed(Some(&bad)).is_none());
        }
        for (index, value) in [(1, -1), (4, 0), (6, 1), (9, 0), (10, 28), (15, 1)] {
            let mut changed = seed;
            changed[index] = value;
            assert!(views::seed(Some(&join(changed))).is_none());
        }
        seed[..4].fill(0);
        assert!(views::seed(Some(&join(seed))).is_none());
    }

    #[test]
    fn views_preserve_names_across_the_tenth_token() {
        let ten = (1_i64 << 60) / 63;
        for code in 0..64 {
            let valid = (1..=26).contains(&code) || (29..=38).contains(&code);
            assert_eq!(view_name(code, 0), valid);
            assert_eq!(view_name(ten, code), valid || code == 0);
        }
        assert!(view_name(ten * 26, ten * 38));
        assert!(view_name(ten, 27 + (29 << 6)));
        assert!(!view_name(ten + (26 << 54), 27 + (29 << 6)));
        for (first, last) in [
            (0, 1),
            (1, 1),
            (27 + 64, 0),
            (1 + (27 << 6), 0),
            (1 + (1 << 12), 0),
            (1 << 60, 0),
            (ten, 1 << 60),
            (ten, -1),
            (-1, 0),
        ] {
            assert!(!view_name(first, last));
        }
    }

    #[test]
    fn views_commit_one_edit_after_presentation_and_compact_only_its_app() {
        let mut state = views::default();
        for slot in [-1, 1, 3, 6, i64::MAX] {
            assert!(!state.stage(slot, view(1)));
        }
        assert_eq!(state.presented(), None);
        for slot in 0..4 {
            let entry = view(1 + slot % 2);
            assert!(state.stage(slot, entry));
            assert!(!state.stage(slot, view(3)));
            let start = slot as usize * 4;
            assert_eq!(state.applied[start..start + 4], [0; 4]);
            assert_eq!(state.presented().unwrap()[start..start + 4], entry);
            assert_eq!(state.presented(), None);
            assert!(state.stage(slot, entry));
            assert_eq!(state.presented(), None);
        }
        assert!(!state.stage(0, view(2)));
        assert!(!state.stage(3, view(1)));
        assert!(state.stage(0, [0; 4]));
        let saved = state.presented().unwrap();
        assert_eq!(saved[..4], view(2));
        assert_eq!(saved[4..8], [0; 4]);
        assert_eq!(saved[8..12], view(1));
        assert_eq!(saved[12..16], view(2));
        assert!(state.stage(3, [0; 4]));
        let final_words = state.presented().unwrap();
        assert_eq!(final_words[..12], saved[..12]);
        assert_eq!(final_words[12..], [0; 12]);
        assert_eq!(state.launch, [0; 24]);
    }

    #[test]
    fn project_roots_are_independent_and_still_require_valid_records() {
        let mut state = views::default();
        assert!(state.stage(5, view(1)));
        let one = state.presented().unwrap();
        assert!(views::seed(Some(&join(one))).is_some());
        assert!(state.stage(4, view(1)));
        state.presented().unwrap();
        assert!(state.stage(0, view(1)));
        state.presented().unwrap();
        assert!(state.stage(4, [0; 4]));
        let compact = state.presented().unwrap();
        assert_eq!(compact[..4], view(1));
        assert_eq!(compact[16..20], [0; 4]);
        assert_eq!(compact[20..], view(1));
        for slot in [4, 5] {
            assert!(!state.stage(slot, view(28)));
            assert!(!state.stage(slot, [0, 0, 1, 0]));
        }
        assert_eq!(state.presented(), None);
    }

    #[test]
    fn seed_requires_both_complete_desks() {
        let text = "4804406534186,378346330664,156622760586355,434234372603";
        assert_eq!(seed(Some(text)), Some(SAMPLE));
        assert_eq!(seed(None), None);
        for bad in [
            format!("{text},0"),
            format!("{text}\n"),
            format!("0,{text}"),
            text[..text.rfind(',').unwrap()].to_owned(),
            text.replace("378346330664", "18446744073709551616"),
            text.replace("434234372603", "-1"),
        ] {
            assert_eq!(seed(Some(&bad)), None);
        }
    }

    #[test]
    fn validate_every_rectangle_and_its_metadata() {
        for index in 0..4 {
            let mut words = SAMPLE;
            for (shift, value) in [
                (0, 7),
                (10, 55),
                (20, 234),
                (30, 229),
                (20, 1016),
                (30, 712),
            ] {
                words[index] = (SAMPLE[index] & !(1023 << shift)) | (value << shift);
                assert_eq!(profile(words), None);
            }
            words[index] = SAMPLE[index] | 1 << if index % 2 == 0 { 58 } else { 40 };
            assert_eq!(profile(words), None);
            words[index] = -1;
            assert_eq!(profile(words), None);
        }
        let smallest = 781 | 482 << 10 | 235 << 20 | 230 << 30;
        let largest = 8 | 56 << 10 | 1008 << 20 | 656 << 30;
        assert!(desk(smallest | 1 << 42, largest));
        assert!(!desk(smallest | 5 << 40, largest));
    }

    #[test]
    fn split_and_home_follow_the_saved_layout() {
        for layout in 0..4 {
            for home in 0..=1 {
                for edge in 0..1024 {
                    let mut words = SAMPLE;
                    words[2] |= layout << 44 | home << 46 | edge << 48;
                    let expected = match layout {
                        0 => home == 0 && edge == 0,
                        1 => (edge - 512_i64).abs() <= 245,
                        2 => (edge - 388_i64).abs() <= 74,
                        _ => edge == 0,
                    };
                    assert_eq!(profile(words).is_some(), expected);
                }
            }
        }
    }
}
