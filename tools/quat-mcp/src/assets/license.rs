//! Asset licences: the free-text names sources use, mapped to SPDX ids, and
//! whether an import may proceed (#293). Open licences must allow use and
//! redistribution in a shipped game; attribution licences add a line to the
//! project's credits. A commercial licence (#338: a store pack the owner
//! bought) is only ever declared by the user, for a local file: the asset may
//! ship inside a game in cooked form, but its source files are not
//! redistributable, so they never enter a repository or a package.

use serde::Serialize;

use super::import::one_line;

/// Longest commercial licence name kept.
pub const MAX_LICENSE_NAME_CHARS: usize = 100;
/// Longest proof of purchase kept (an order id or a receipt's file name).
pub const MAX_PROOF_CHARS: usize = 200;

/// A licence the owner declared for an asset they bought (#338).
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Commercial {
    /// The store's licence, as the owner names it ("Fab Standard License").
    pub name: String,
    /// An order id or receipt reference, recorded as given.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub proof: Option<String>,
}

impl Commercial {
    /// The declaration made safe to record: one line each, clamped.
    ///
    /// # Errors
    /// An empty name.
    pub fn new(name: &str, proof: Option<&str>) -> Result<Self, String> {
        let name = one_line(name, MAX_LICENSE_NAME_CHARS);
        if name.is_empty() {
            return Err(
                "a commercial licence needs its `name` (for example \"Fab Standard License\")"
                    .to_owned(),
            );
        }
        let proof = proof
            .map(|p| one_line(p, MAX_PROOF_CHARS))
            .filter(|p| !p.is_empty());
        Ok(Self { name, proof })
    }
}

/// A licence an import may land under.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub enum License {
    /// Public domain dedication.
    Cc0,
    CcBy3,
    CcBy4,
    CcBySa3,
    CcBySa4,
    /// `OpenGameArt`'s attribution licence.
    OgaBy3,
    /// A store licence the owner declared (#338): usable in their games, not
    /// redistributable as files.
    Commercial(Commercial),
}

/// Why a licence is refused.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Refusal {
    /// Non-commercial, no-derivatives, personal-use, editorial or
    /// all-rights-reserved terms: the asset cannot ship in a game.
    NotRedistributable(String),
    /// A licence this importer does not know (or none was given).
    Unknown(String),
}

impl std::fmt::Display for Refusal {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::NotRedistributable(name) => write!(
                f,
                "the licence `{name}` does not allow shipping the asset in a game \
                 (non-commercial, no-derivatives, personal or editorial use). If the user bought \
                 the asset under a store licence that allows use in games (the Fab Standard \
                 License, a \"royalty free\" licence), they can declare it for the downloaded \
                 file: `path` plus `license: {{\"kind\": \"commercial\", \"name\": \"...\"}}`"
            ),
            Self::Unknown(name) if name.is_empty() => {
                write!(
                    f,
                    "the asset's licence is unknown; pass `license` if you know it"
                )
            }
            Self::Unknown(name) => write!(
                f,
                "the licence `{name}` is not one asset_import accepts (CC0-1.0, CC-BY-3.0, \
                 CC-BY-4.0, CC-BY-SA-3.0, CC-BY-SA-4.0, OGA-BY-3.0)"
            ),
        }
    }
}

/// Words that make a licence non-redistributable.
const RESTRICTED: &[&str] = &[
    "nc",
    "noncommercial",
    "nd",
    "noderivatives",
    "noderivs",
    "personal",
    "editorial",
    "standard",
    "st",
    "ed",
    "allrightsreserved",
    "proprietary",
    "royaltyfree",
];

impl License {
    /// The SPDX identifier (`OGA-BY-3.0` is SPDX's id for `OpenGameArt`'s;
    /// a commercial licence is SPDX's `LicenseRef-` form).
    #[must_use]
    pub const fn spdx(&self) -> &'static str {
        match self {
            Self::Commercial(_) => "LicenseRef-Commercial",
            Self::Cc0 => "CC0-1.0",
            Self::CcBy3 => "CC-BY-3.0",
            Self::CcBy4 => "CC-BY-4.0",
            Self::CcBySa3 => "CC-BY-SA-3.0",
            Self::CcBySa4 => "CC-BY-SA-4.0",
            Self::OgaBy3 => "OGA-BY-3.0",
        }
    }

    /// The licence text's canonical URL (none for a store licence).
    #[must_use]
    pub const fn url(&self) -> Option<&'static str> {
        Some(match self {
            Self::Cc0 => "https://creativecommons.org/publicdomain/zero/1.0/",
            Self::CcBy3 => "https://creativecommons.org/licenses/by/3.0/",
            Self::CcBy4 => "https://creativecommons.org/licenses/by/4.0/",
            Self::CcBySa3 => "https://creativecommons.org/licenses/by-sa/3.0/",
            Self::CcBySa4 => "https://creativecommons.org/licenses/by-sa/4.0/",
            Self::OgaBy3 => "https://static.opengameart.org/OGA-BY-3.0.txt",
            Self::Commercial(_) => return None,
        })
    }

    /// Whether a shipped game must credit the author (a store licence's
    /// terms are the owner's to follow; no credits line is written).
    #[must_use]
    pub const fn requires_attribution(&self) -> bool {
        !matches!(self, Self::Cc0 | Self::Commercial(_))
    }

    /// Whether the files may be redistributed as they are (committed to a
    /// repository, shipped uncooked in a package).
    #[must_use]
    pub const fn redistributable(&self) -> bool {
        !matches!(self, Self::Commercial(_))
    }

    /// The declared store licence, if this is one.
    #[must_use]
    pub const fn commercial(&self) -> Option<&Commercial> {
        match self {
            Self::Commercial(c) => Some(c),
            _ => None,
        }
    }

    /// Parses a licence name as sources write it: SPDX ids (`CC-BY-4.0`),
    /// labels (`CC-BY 3.0`, `Attribution 4.0 International`), Sketchfab
    /// slugs (`by`, `by-sa`, `cc0`), Poly Pizza's `CC0 1.0`. Unknown and
    /// non-redistributable licences are refused.
    ///
    /// # Errors
    /// [`Refusal`] with the reason.
    pub fn parse(text: &str) -> Result<Self, Refusal> {
        let raw = text.trim();
        let norm = normalize(raw);
        let refused = || Refusal::NotRedistributable(raw.to_owned());
        if norm.is_empty() {
            return Err(Refusal::Unknown(String::new()));
        }
        // Restrictions first: "CC-BY-NC 4.0" also contains "BY".
        let words: Vec<&str> = norm.split(' ').collect();
        if words.iter().any(|w| RESTRICTED.contains(w)) {
            return Err(refused());
        }
        let version = words.iter().find_map(|w| match *w {
            "3" | "30" | "3.0" => Some(3),
            "4" | "40" | "4.0" => Some(4),
            _ => None,
        });
        let has = |w: &str| words.contains(&w);
        if has("cc0") || has("publicdomain") || norm == "public domain" || has("zero") {
            return Ok(Self::Cc0);
        }
        if has("oga") {
            return if version.is_none_or(|v| v == 3) {
                Ok(Self::OgaBy3)
            } else {
                Err(Refusal::Unknown(raw.to_owned()))
            };
        }
        let attribution = has("by") || has("attribution");
        let share_alike = has("sa") || has("sharealike");
        match (attribution, share_alike, version) {
            // Sketchfab's slugs carry no version; its CC licences are 4.0.
            (true, false, Some(4) | None) => Ok(Self::CcBy4),
            (true, false, Some(3)) => Ok(Self::CcBy3),
            (true, true, Some(4) | None) => Ok(Self::CcBySa4),
            (true, true, Some(3)) => Ok(Self::CcBySa3),
            _ => Err(Refusal::Unknown(raw.to_owned())),
        }
    }
}

/// Lowercase words of `[a-z0-9.]`, with SPDX dashes, `_` and punctuation as
/// separators and the "cc"/"international"/"license" filler dropped:
/// "CC-BY-SA 4.0 International" → "by sa 4.0".
fn normalize(text: &str) -> String {
    let lower = text
        .to_ascii_lowercase()
        .replace("public domain", "publicdomain");
    let lower = lower
        .replace("all rights reserved", "allrightsreserved")
        .replace("royalty free", "royaltyfree")
        .replace("royalty-free", "royaltyfree")
        .replace("personal use", "personal")
        .replace("non-commercial", "noncommercial")
        .replace("no derivatives", "noderivatives")
        .replace("share alike", "sharealike")
        .replace("share-alike", "sharealike");
    lower
        .split(|c: char| !(c.is_ascii_alphanumeric() || c == '.'))
        .map(|w| w.trim_matches('.'))
        .filter(|w| !w.is_empty())
        .filter(|w| {
            !matches!(
                *w,
                "cc" | "international"
                    | "license"
                    | "licence"
                    | "creative"
                    | "commons"
                    | "1.0"
                    | "1"
            )
        })
        .collect::<Vec<_>>()
        .join(" ")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_map_to_spdx() {
        for (text, want) in [
            ("CC0", License::Cc0),
            ("CC0 1.0", License::Cc0),
            ("CC0-1.0", License::Cc0),
            ("cc0", License::Cc0),
            ("Public Domain", License::Cc0),
            ("Creative Commons Zero", License::Cc0),
            ("CC-BY 3.0", License::CcBy3),
            ("CC-BY-3.0", License::CcBy3),
            ("CC-BY 4.0", License::CcBy4),
            ("Attribution 4.0 International", License::CcBy4),
            ("by", License::CcBy4),
            ("CC BY-SA 3.0", License::CcBySa3),
            ("CC-BY-SA-4.0", License::CcBySa4),
            ("by-sa", License::CcBySa4),
            ("OGA-BY 3.0", License::OgaBy3),
            ("OGA-BY-3.0", License::OgaBy3),
        ] {
            assert_eq!(License::parse(text), Ok(want), "{text}");
        }
    }

    #[test]
    fn restricted_licences_are_refused() {
        for text in [
            "CC-BY-NC 4.0",
            "by-nc",
            "by-nc-sa",
            "by-nd",
            "CC BY-ND 4.0",
            "Personal use only",
            "Editorial",
            "ed",
            "st",
            "Standard",
            "All rights reserved",
            "Royalty free",
        ] {
            assert!(
                matches!(License::parse(text), Err(Refusal::NotRedistributable(_))),
                "{text}"
            );
        }
    }

    #[test]
    fn unknown_licences_are_refused() {
        for text in ["", "  ", "GPL 3.0", "MIT", "OGA-BY 4.0", "whatever"] {
            assert!(
                matches!(License::parse(text), Err(Refusal::Unknown(_))),
                "{text}"
            );
        }
    }

    #[test]
    fn commercial_licences_are_declared_not_parsed() {
        // A store licence named as text is refused, with the way to declare it.
        let err = License::parse("Fab Standard License")
            .unwrap_err()
            .to_string();
        assert!(err.contains("\"kind\": \"commercial\""), "{err}");
        let c = License::Commercial(
            Commercial::new("  Fab Standard\nLicense ", Some("order 4711")).unwrap(),
        );
        assert_eq!(c.spdx(), "LicenseRef-Commercial");
        assert_eq!(c.url(), None);
        assert!(!c.requires_attribution());
        assert!(!c.redistributable());
        assert_eq!(c.commercial().unwrap().name, "Fab Standard License");
        assert_eq!(c.commercial().unwrap().proof.as_deref(), Some("order 4711"));
        assert!(Commercial::new(" ", None).is_err());
        assert!(License::Cc0.redistributable());
    }

    #[test]
    fn attribution() {
        assert!(!License::Cc0.requires_attribution());
        assert!(License::CcBy4.requires_attribution());
        assert!(License::OgaBy3.requires_attribution());
        assert_eq!(License::CcBySa4.spdx(), "CC-BY-SA-4.0");
    }
}
