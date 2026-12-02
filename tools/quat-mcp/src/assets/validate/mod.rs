//! Checks on imported files before they land in the project (#293): models
//! must be well-formed glTF ([`gltf`]), images must decode within size
//! limits, and environment maps and audio must carry their format's header.

pub mod gltf;

use std::io::Cursor;
use std::path::Path;

/// Largest texture edge accepted (the engine's upload limit).
pub const MAX_IMAGE_EDGE: u32 = 16_384;
/// Memory the image decoder may allocate for one image.
const MAX_DECODE_ALLOC: u64 = 2 * 1024 * 1024 * 1024;

/// Checks a non-model file by its extension: PNG / JPEG decode fully, KTX2,
/// Radiance HDR and `OpenEXR` headers parse with dimensions within
/// [`MAX_IMAGE_EDGE`], Ogg and WAV carry their signatures. Other types
/// (`.bin`, text) are accepted as they are (a `.bin` is checked through the
/// glTF that references it).
///
/// # Errors
/// The reason the file is refused.
pub fn check_media(ext: &str, bytes: &[u8]) -> Result<(), String> {
    match ext {
        "png" | "jpg" | "jpeg" | "tga" | "bmp" => decode_image(ext, bytes),
        "psd" => psd(bytes),
        "fbx" => fbx(bytes),
        "ktx2" => ktx2(bytes),
        "hdr" => radiance(bytes),
        "exr" => exr(bytes),
        "ogg" => signature(bytes, b"OggS", "Ogg"),
        "wav" => {
            if bytes.len() >= 12 && &bytes[..4] == b"RIFF" && &bytes[8..12] == b"WAVE" {
                Ok(())
            } else {
                Err("not a WAV (RIFF/WAVE) file".to_owned())
            }
        }
        _ => Ok(()),
    }
}

fn signature(bytes: &[u8], magic: &[u8], what: &str) -> Result<(), String> {
    if bytes.starts_with(magic) {
        Ok(())
    } else {
        Err(format!("not an {what} file"))
    }
}

fn edge_check(width: u64, height: u64) -> Result<(), String> {
    let max = u64::from(MAX_IMAGE_EDGE);
    if width == 0 || height == 0 || width > max || height > max {
        Err(format!(
            "{width}x{height} is outside the 1..={MAX_IMAGE_EDGE} pixel limit per edge"
        ))
    } else {
        Ok(())
    }
}

/// FBX (#338): the binary magic, or an ASCII file with its header section
/// near the start. The converter parses it fully, under its own limits.
fn fbx(bytes: &[u8]) -> Result<(), String> {
    const MAGIC: &[u8] = b"Kaydara FBX Binary  \0";
    if bytes.starts_with(MAGIC) {
        return Ok(());
    }
    let head = &bytes[..bytes.len().min(64 * 1024)];
    if head.windows(18).any(|w| w == b"FBXHeaderExtension") {
        Ok(())
    } else {
        Err("not an FBX file (no binary or ASCII FBX header)".to_owned())
    }
}

/// Photoshop: the `8BPS` signature, version 1 (PSD) or 2 (PSB), and the
/// size within [`MAX_IMAGE_EDGE`]. The FBX converter decodes it.
fn psd(bytes: &[u8]) -> Result<(), String> {
    if bytes.len() < 26 || &bytes[..4] != b"8BPS" {
        return Err("not a Photoshop (PSD) file".to_owned());
    }
    let be16 = |o: usize| u16::from_be_bytes([bytes[o], bytes[o + 1]]);
    let be32 = |o: usize| u32::from_be_bytes([bytes[o], bytes[o + 1], bytes[o + 2], bytes[o + 3]]);
    if !matches!(be16(4), 1 | 2) {
        return Err(format!("unsupported Photoshop version {}", be16(4)));
    }
    edge_check(u64::from(be32(18)), u64::from(be32(14)))
}

fn decode_image(ext: &str, bytes: &[u8]) -> Result<(), String> {
    let format = match ext {
        "png" => image::ImageFormat::Png,
        "tga" => image::ImageFormat::Tga,
        "bmp" => image::ImageFormat::Bmp,
        _ => image::ImageFormat::Jpeg,
    };
    let mut reader = image::ImageReader::with_format(Cursor::new(bytes), format);
    let mut limits = image::Limits::default();
    limits.max_image_width = Some(MAX_IMAGE_EDGE);
    limits.max_image_height = Some(MAX_IMAGE_EDGE);
    limits.max_alloc = Some(MAX_DECODE_ALLOC);
    reader.limits(limits);
    let img = reader
        .decode()
        .map_err(|e| format!("does not decode: {e}"))?;
    edge_check(u64::from(img.width()), u64::from(img.height()))
}

fn ktx2(bytes: &[u8]) -> Result<(), String> {
    const ID: [u8; 12] = [
        0xAB, b'K', b'T', b'X', b' ', b'2', b'0', 0xBB, b'\r', b'\n', 0x1A, b'\n',
    ];
    if bytes.len() < 28 || bytes[..12] != ID {
        return Err("not a KTX2 file".to_owned());
    }
    let u32_at =
        |o: usize| u32::from_le_bytes([bytes[o], bytes[o + 1], bytes[o + 2], bytes[o + 3]]);
    edge_check(u64::from(u32_at(20)), u64::from(u32_at(24)).max(1))
}

/// Radiance `.hdr`: the `#?RADIANCE` / `#?RGBE` signature, a header ending
/// in a blank line, then a resolution line such as `-Y 1024 +X 2048`.
fn radiance(bytes: &[u8]) -> Result<(), String> {
    if !(bytes.starts_with(b"#?RADIANCE") || bytes.starts_with(b"#?RGBE")) {
        return Err("not a Radiance HDR file".to_owned());
    }
    let head = &bytes[..bytes.len().min(64 * 1024)];
    let text = String::from_utf8_lossy(head);
    let mut lines = text.split('\n');
    lines
        .by_ref()
        .find(|l| l.trim().is_empty())
        .ok_or("Radiance HDR header has no end")?;
    let res = lines.next().ok_or("Radiance HDR has no resolution line")?;
    let parts: Vec<&str> = res.split_whitespace().collect();
    let num = |i: usize| parts.get(i).and_then(|p| p.parse::<u64>().ok());
    match (parts.first(), num(1), parts.get(2), num(3)) {
        (Some(a), Some(h), Some(b), Some(w)) if a.ends_with('Y') && b.ends_with('X') => {
            edge_check(w, h)
        }
        _ => Err(format!(
            "Radiance HDR resolution line `{}` is not understood",
            res.trim()
        )),
    }
}

/// `OpenEXR`: the magic number and version, then each part's header
/// attributes (`name\0type\0size:i32 value`, ending in an empty name)
/// until `dataWindow` (`box2i`: xMin, yMin, xMax, yMax) gives the size.
/// A multi-part file has one header per part, ending in an empty header;
/// every part is checked. Layout: "The `OpenEXR` File Layout",
/// <https://openexr.com/en/latest/OpenEXRFileLayout.html>.
fn exr(bytes: &[u8]) -> Result<(), String> {
    const MULTI_PART: u32 = 0x1000;
    if bytes.len() < 8 || bytes[..4] != [0x76, 0x2f, 0x31, 0x01] {
        return Err("not an OpenEXR file".to_owned());
    }
    let truncated = || "OpenEXR header is truncated".to_owned();
    let i32_at = |o: usize| -> Result<i32, String> {
        bytes
            .get(o..o + 4)
            .and_then(|b| b.try_into().ok())
            .map(i32::from_le_bytes)
            .ok_or_else(truncated)
    };
    let c_str = |o: usize| -> Result<(&[u8], usize), String> {
        let rest = bytes.get(o..).ok_or_else(truncated)?;
        let end = rest.iter().position(|&b| b == 0).ok_or_else(truncated)?;
        Ok((&rest[..end], o + end + 1))
    };
    let version = u32::from_le_bytes([bytes[4], bytes[5], bytes[6], bytes[7]]);
    let multi_part = version & MULTI_PART != 0;
    let mut at = 8;
    let mut parts = 0;
    loop {
        let mut window = None;
        let mut attributes = 0;
        loop {
            let (name, next) = c_str(at)?;
            at = next;
            if name.is_empty() {
                break;
            }
            let (kind, next) = c_str(at)?;
            let size = usize::try_from(i32_at(next)?).map_err(|_| truncated())?;
            let value = next + 4;
            if bytes.len() < value || bytes.len() - value < size {
                return Err(truncated());
            }
            if name == b"dataWindow" {
                if kind != b"box2i" || size != 16 {
                    return Err("OpenEXR dataWindow is not a box2i".to_owned());
                }
                let [x0, y0, x1, y1] =
                    [0, 4, 8, 12].map(|d| i64::from(i32_at(value + d).unwrap_or(0)));
                window = Some((x1 - x0 + 1, y1 - y0 + 1));
            }
            at = value + size;
            attributes += 1;
        }
        if attributes == 0 && multi_part && parts > 0 {
            return Ok(());
        }
        let (w, h) = window.ok_or("OpenEXR header has no dataWindow")?;
        let edge = |v: i64| u64::try_from(v).unwrap_or(0);
        edge_check(edge(w), edge(h))?;
        parts += 1;
        if !multi_part {
            return Ok(());
        }
    }
}

/// Lowercase extension of `path`, empty when it has none.
#[must_use]
pub fn ext_of(path: &Path) -> String {
    path.extension()
        .and_then(|e| e.to_str())
        .map(str::to_ascii_lowercase)
        .unwrap_or_default()
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    /// A valid `w`×`h` PNG.
    pub(crate) fn png(w: u32, h: u32) -> Vec<u8> {
        let img = image::RgbaImage::from_pixel(w, h, image::Rgba([10, 20, 30, 255]));
        let mut out = Cursor::new(Vec::new());
        img.write_to(&mut out, image::ImageFormat::Png).unwrap();
        out.into_inner()
    }

    /// An `OpenEXR` header (no pixel data) with one part per data window.
    fn exr_header(windows: &[(i32, i32, i32, i32)], multi_part: bool) -> Vec<u8> {
        let mut out = vec![0x76, 0x2f, 0x31, 0x01];
        out.extend_from_slice(&(2u32 | if multi_part { 0x1000 } else { 0 }).to_le_bytes());
        let attr = |out: &mut Vec<u8>, name: &str, kind: &str, value: &[u8]| {
            out.extend_from_slice(name.as_bytes());
            out.push(0);
            out.extend_from_slice(kind.as_bytes());
            out.push(0);
            out.extend_from_slice(&i32::try_from(value.len()).unwrap().to_le_bytes());
            out.extend_from_slice(value);
        };
        for &(x0, y0, x1, y1) in windows {
            attr(&mut out, "compression", "compression", &[0]);
            let window: Vec<u8> = [x0, y0, x1, y1]
                .iter()
                .flat_map(|v| v.to_le_bytes())
                .collect();
            attr(&mut out, "dataWindow", "box2i", &window);
            out.push(0);
        }
        if multi_part {
            out.push(0);
        }
        out
    }

    #[test]
    fn images_must_decode() {
        assert!(check_media("png", &png(4, 4)).is_ok());
        assert!(check_media("png", b"\x89PNG\r\n\x1a\nbroken").is_err());
        assert!(check_media("jpg", b"not a jpeg").is_err());
    }

    #[test]
    fn headers() {
        let mut ktx = vec![
            0xAB, b'K', b'T', b'X', b' ', b'2', b'0', 0xBB, b'\r', b'\n', 0x1A, b'\n',
        ];
        ktx.extend_from_slice(&[0; 8]);
        ktx.extend_from_slice(&512u32.to_le_bytes());
        ktx.extend_from_slice(&512u32.to_le_bytes());
        assert!(check_media("ktx2", &ktx).is_ok());
        ktx[20..24].copy_from_slice(&100_000u32.to_le_bytes());
        assert!(check_media("ktx2", &ktx).is_err());

        assert!(
            check_media(
                "hdr",
                b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 512 +X 1024\n"
            )
            .is_ok()
        );
        assert!(check_media("hdr", b"#?RADIANCE\n\n-Y 0 +X 1024\n").is_err());
        assert!(check_media("hdr", b"P6 not hdr").is_err());
        assert!(check_media("exr", &exr_header(&[(0, 0, 2047, 1023)], false)).is_ok());
        assert!(check_media("exr", &exr_header(&[(-8, -8, 7, 7)], false)).is_ok());
        let err = check_media("exr", &exr_header(&[(0, 0, 20_000, 99)], false)).unwrap_err();
        assert!(err.contains("20001x100"), "{err}");
        assert!(check_media("exr", &exr_header(&[(5, 0, 4, 9)], false)).is_err());
        assert!(check_media("exr", &exr_header(&[(0, 0, 63, 63), (0, 0, 31, 31)], true)).is_ok());
        assert!(
            check_media(
                "exr",
                &exr_header(&[(0, 0, 63, 63), (0, 0, 16_384, 1)], true)
            )
            .is_err()
        );
        let mut cut = exr_header(&[(0, 0, 63, 63)], false);
        cut.truncate(cut.len() - 12);
        assert!(check_media("exr", &cut).is_err());
        assert!(check_media("exr", &[0x76, 0x2f, 0x31, 0x01, 2, 0, 0, 0, 0]).is_err());
        assert!(check_media("exr", b"nope").is_err());
        assert!(check_media("ogg", b"OggS\0\x02").is_ok());
        assert!(check_media("ogg", b"ID3").is_err());
        assert!(check_media("wav", b"RIFF\x24\0\0\0WAVEfmt ").is_ok());
        assert!(check_media("wav", b"RIFF\x24\0\0\0AVI ").is_err());
        assert!(check_media("txt", b"anything").is_ok());
    }
}
