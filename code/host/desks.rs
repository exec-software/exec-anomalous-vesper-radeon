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

#[cfg(test)]
mod tests {
    use super::*;

    const SAMPLE: [i64; 4] = [4804406534186, 378346330664, 156622760586355, 434234372603];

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
