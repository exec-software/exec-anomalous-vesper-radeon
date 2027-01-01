// Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
// SPDX-License-Identifier: MIT

//! Only the linked desktop uses this private workspace binding. The queue
//! renderer never sees preference metadata or infers changes from pixels.

pub fn profile(word: i64) -> Option<u32> {
    let word = u32::try_from(word).ok()?;
    // CA, theme, motion, source, palette, nine phase bits, reserved zero.
    (word & 0xffff_0001 == 0x4341_0000 && word & 0x3000 != 0x3000 && word & 0x0c00 != 0x0c00)
        .then_some(word)
}

pub fn seed(text: Option<&str>) -> u32 {
    text.and_then(|value| value.parse().ok())
        .and_then(profile)
        .unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accepts_exactly_the_packed_canvas_domain() {
        let mut count = 0;
        for bits in 0..=u16::MAX {
            let word = 0x4341_0000 | u32::from(bits);
            if let Some(actual) = profile(i64::from(word)) {
                assert_eq!(word, actual);
                assert_eq!(actual % 2, 0);
                assert!((actual >> 12) % 4 < 3 && (actual >> 10) % 4 < 3);
                count += 1;
            }
        }
        assert_eq!(count, 2 * 2 * 3 * 3 * 512);
        for word in [0, 0x4340_0000, 0x4341_0001, 0x1_4341_0000, -0xbcbf_0000] {
            assert_eq!(profile(word), None);
        }
    }

    #[test]
    fn missing_or_invalid_seed_uses_desktop_defaults() {
        assert_eq!(seed(Some("1128344574")), 0x4341_2bfe);
        for value in [
            None,
            Some("bad"),
            Some("0"),
            Some("1128344575"),
            Some("1128344574\n"),
        ] {
            assert_eq!(seed(value), 0);
        }
    }
}
