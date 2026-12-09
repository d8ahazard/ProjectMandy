//! Identity-only readers of the early-pipeline journal must discard the run
//! generation written by GPU `library::EarlyBook`, not treat it as key bytes.
//! The writer already ages membership; readers do not reinterpret the suffix
//! as a priority, weight or time, or apply a second retention policy.

/// A legacy bare 128-bit key, or `<key> <u64 run generation>` from EarlyBook.
/// Unknown suffixes, extra fields and malformed keys are not observations.
pub fn early_key(line: &str) -> Option<&str> {
    let mut fields = line.split_whitespace();
    let key = fields.next()?;
    if key.len() != 32 || !key.bytes().all(|b| b.is_ascii_hexdigit()) { return None; }
    if fields.next().is_some_and(|generation|
        !generation.bytes().all(|b| b.is_ascii_digit()) || generation.parse::<u64>().is_err()) {
        return None;
    }
    fields.next().is_none().then_some(key)
}

#[cfg(test)]
mod tests {
    use super::early_key;

    #[test]
    fn bare_and_run_aged_rows_identify_the_same_pipeline() {
        let key = "0123456789abcdef0123456789abcdef";
        assert_eq!(early_key(key), Some(key));
        assert_eq!(early_key(&format!("{key} 5")), Some(key));
        assert_eq!(early_key(&format!("  {key}\t0\r\n")), Some(key));
        assert_eq!(early_key(&format!("{key} {}", u64::MAX)), Some(key));
    }

    #[test]
    fn unknown_or_malformed_suffixes_do_not_guess_observations() {
        let key = "0123456789abcdef0123456789abcdef";
        for suffix in ["unknown", "5 extra", "-1", "+1", "1.5", "18446744073709551616"] {
            assert!(early_key(&format!("{key} {suffix}")).is_none(), "{suffix}");
        }
        for line in ["", " \t", "# comment", "0123456789abcdef", "g123456789abcdef0123456789abcdef"] {
            assert!(early_key(line).is_none(), "{line}");
        }
    }
}
