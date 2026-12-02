//! glTF 2.0 structure checks on an imported model (#293), the bounds the
//! engine's loader enforces (#267): every index in range, every buffer view
//! inside its buffer, every accessor inside its buffer view, and every
//! external file inside the import. A model that fails is not imported.

use std::collections::BTreeSet;
use std::path::{Path, PathBuf};

use base64::Engine as _;
use serde_json::Value;

use super::super::paths::safe_pack_relative;

const GLB_MAGIC: &[u8; 4] = b"glTF";
const CHUNK_JSON: u32 = 0x4E4F_534A;
const CHUNK_BIN: u32 = 0x004E_4942;
/// Largest element count the checks accept per accessor (the engine's
/// loader refuses more vertices than this per primitive).
const MAX_COUNT: u64 = 1 << 28;

/// A parsed glTF: its JSON and, for GLB, the binary chunk.
struct Doc<'a> {
    json: Value,
    bin: Option<&'a [u8]>,
}

/// Checks the glTF or GLB `bytes` (whose file is `name`, relative to the
/// import root). `file_len` returns the size of another file of the import
/// (by its path relative to the import root), `None` when it is not part of
/// the import. Returns the external files the model references.
///
/// # Errors
/// The reason, naming the first offending element.
pub fn check(
    name: &Path,
    bytes: &[u8],
    file_len: &dyn Fn(&Path) -> Option<u64>,
) -> Result<BTreeSet<PathBuf>, String> {
    let doc = parse(bytes)?;
    let json = &doc.json;
    let version = json["asset"]["version"].as_str().unwrap_or_default();
    if !version.starts_with("2.") {
        return Err(format!("asset.version is `{version}`, not 2.x"));
    }
    let dir = name.parent().unwrap_or_else(|| Path::new(""));
    let mut external = BTreeSet::new();

    // Buffers: their real sizes.
    let buffers = array(json, "buffers");
    let mut buffer_sizes = Vec::with_capacity(buffers.len());
    for (i, b) in buffers.iter().enumerate() {
        let declared = b["byteLength"]
            .as_u64()
            .ok_or_else(|| format!("buffers[{i}] has no byteLength"))?;
        let available = match b.get("uri").and_then(Value::as_str) {
            Some(uri) if uri.starts_with("data:") => {
                data_uri_len(uri).ok_or_else(|| format!("buffers[{i}] has an invalid data: URI"))?
            }
            Some(uri) => {
                let rel = external_file(dir, uri).ok_or_else(|| {
                    format!("buffers[{i}].uri `{uri}` is not a file inside the import")
                })?;
                let len = file_len(&rel).ok_or_else(|| {
                    format!("buffers[{i}].uri `{uri}` names a file the import does not contain")
                })?;
                external.insert(rel);
                len
            }
            None if i == 0 => doc.bin.map(|b| b.len() as u64).ok_or_else(|| {
                "buffers[0] has no uri and the file has no GLB BIN chunk".to_owned()
            })?,
            None => return Err(format!("buffers[{i}] has no uri")),
        };
        if available < declared {
            return Err(format!(
                "buffers[{i}] declares {declared} bytes but only {available} are present"
            ));
        }
        buffer_sizes.push(declared);
    }

    // Buffer views inside their buffers.
    let views = array(json, "bufferViews");
    let mut view_info = Vec::with_capacity(views.len());
    for (i, v) in views.iter().enumerate() {
        let buffer = index(v, "buffer", buffer_sizes.len())
            .ok_or_else(|| format!("bufferViews[{i}].buffer is out of range"))?;
        let offset = v["byteOffset"].as_u64().unwrap_or(0);
        let length = v["byteLength"]
            .as_u64()
            .ok_or_else(|| format!("bufferViews[{i}] has no byteLength"))?;
        if offset
            .checked_add(length)
            .is_none_or(|end| end > buffer_sizes[buffer])
        {
            return Err(format!(
                "bufferViews[{i}] runs past the end of buffers[{buffer}]"
            ));
        }
        let stride = v["byteStride"].as_u64();
        if let Some(s) = stride
            && !(4..=252).contains(&s)
        {
            return Err(format!(
                "bufferViews[{i}].byteStride {s} is outside 4..=252"
            ));
        }
        view_info.push((length, stride));
    }

    // Accessors inside their buffer views.
    let accessors = array(json, "accessors");
    for (i, a) in accessors.iter().enumerate() {
        check_accessor(i, a, &view_info)?;
    }

    // Images: a file of the import or a buffer view.
    for (i, img) in array(json, "images").iter().enumerate() {
        match img.get("uri").and_then(Value::as_str) {
            Some(uri) if uri.starts_with("data:") => {}
            Some(uri) => {
                let rel = external_file(dir, uri).ok_or_else(|| {
                    format!("images[{i}].uri `{uri}` is not a file inside the import")
                })?;
                if file_len(&rel).is_none() {
                    return Err(format!(
                        "images[{i}].uri `{uri}` names a file the import does not contain"
                    ));
                }
                external.insert(rel);
            }
            None => {
                index(img, "bufferView", view_info.len()).ok_or_else(|| {
                    format!("images[{i}] has neither a uri nor a valid bufferView")
                })?;
            }
        }
    }

    check_references(json, accessors.len())?;
    Ok(external)
}

fn parse(bytes: &[u8]) -> Result<Doc<'_>, String> {
    if bytes.len() < 4 || &bytes[..4] != GLB_MAGIC {
        let json =
            serde_json::from_slice(bytes).map_err(|e| format!("not valid glTF JSON: {e}"))?;
        return Ok(Doc { json, bin: None });
    }
    let u32_at = |o: usize| -> Option<u32> {
        bytes
            .get(o..o + 4)
            .map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
    };
    let version = u32_at(4).ok_or("truncated GLB header")?;
    if version != 2 {
        return Err(format!("GLB version {version}, not 2"));
    }
    let total = u32_at(8).ok_or("truncated GLB header")? as usize;
    if total > bytes.len() {
        return Err(format!(
            "GLB header says {total} bytes, the file has {}",
            bytes.len()
        ));
    }
    let mut offset = 12;
    let mut json = None;
    let mut bin = None;
    while offset + 8 <= total {
        let len = u32_at(offset).ok_or("truncated GLB chunk")? as usize;
        let kind = u32_at(offset + 4).ok_or("truncated GLB chunk")?;
        let start = offset + 8;
        let end = start
            .checked_add(len)
            .filter(|e| *e <= total)
            .ok_or("GLB chunk runs past the file")?;
        match kind {
            CHUNK_JSON if json.is_none() => json = Some(&bytes[start..end]),
            CHUNK_BIN if bin.is_none() && json.is_some() => bin = Some(&bytes[start..end]),
            _ => {}
        }
        offset = end;
    }
    let json = json.ok_or("GLB has no JSON chunk")?;
    let json =
        serde_json::from_slice(json).map_err(|e| format!("GLB JSON chunk is invalid: {e}"))?;
    Ok(Doc { json, bin })
}

fn array<'a>(json: &'a Value, key: &str) -> &'a [Value] {
    json[key].as_array().map_or(&[], Vec::as_slice)
}

/// `item[key]` as an index below `len`.
fn index(item: &Value, key: &str, len: usize) -> Option<usize> {
    let i = usize::try_from(item.get(key)?.as_u64()?).ok()?;
    (i < len).then_some(i)
}

/// Decoded length of a base64 `data:` URI.
fn data_uri_len(uri: &str) -> Option<u64> {
    let (meta, data) = uri.split_once(',')?;
    if !meta.ends_with(";base64") {
        return None;
    }
    base64::engine::general_purpose::STANDARD
        .decode(data)
        .ok()
        .map(|b| b.len() as u64)
}

/// A relative glTF URI resolved against the model's directory, if it stays
/// inside the import.
/// The import-relative path a model in `dir` names with `uri`
/// (percent-decoded). `..` may climb within the import (an FBX pack's
/// converted `FBX/x.glb` reads `../Textures/x.png`, #338) but never out of
/// it; the result must still be a safe pack path.
fn external_file(dir: &Path, uri: &str) -> Option<PathBuf> {
    let decoded = percent_encoding::percent_decode_str(uri)
        .decode_utf8()
        .ok()?;
    if decoded.contains(':') || decoded.contains('\\') || decoded.starts_with('/') {
        return None;
    }
    let mut parts: Vec<String> = dir
        .components()
        .map(|c| c.as_os_str().to_string_lossy().into_owned())
        .collect();
    for segment in decoded.split('/') {
        match segment {
            "" | "." => {}
            ".." => {
                parts.pop()?;
            }
            name => parts.push(name.to_owned()),
        }
    }
    safe_pack_relative(&parts.join("/"))
}

fn component_size(component_type: u64) -> Option<u64> {
    match component_type {
        5120 | 5121 => Some(1),
        5122 | 5123 => Some(2),
        5125 | 5126 => Some(4),
        _ => None,
    }
}

fn type_components(kind: &str) -> Option<u64> {
    Some(match kind {
        "SCALAR" => 1,
        "VEC2" => 2,
        "VEC3" => 3,
        "VEC4" | "MAT2" => 4,
        "MAT3" => 9,
        "MAT4" => 16,
        _ => return None,
    })
}

fn check_accessor(at: usize, acc: &Value, views: &[(u64, Option<u64>)]) -> Result<(), String> {
    let component = acc["componentType"]
        .as_u64()
        .and_then(component_size)
        .ok_or_else(|| format!("accessors[{at}].componentType is invalid"))?;
    let comps = acc["type"]
        .as_str()
        .and_then(type_components)
        .ok_or_else(|| format!("accessors[{at}].type is invalid"))?;
    let count = acc["count"]
        .as_u64()
        .filter(|c| (1..=MAX_COUNT).contains(c))
        .ok_or_else(|| format!("accessors[{at}].count is missing or out of range"))?;
    let element = component * comps;
    if let Some(view) = acc.get("bufferView") {
        let v = view
            .as_u64()
            .and_then(|v| usize::try_from(v).ok())
            .filter(|v| *v < views.len())
            .ok_or_else(|| format!("accessors[{at}].bufferView is out of range"))?;
        let (length, stride) = views[v];
        let stride = stride.unwrap_or(element);
        let offset = acc["byteOffset"].as_u64().unwrap_or(0);
        let end = (count - 1)
            .checked_mul(stride)
            .and_then(|s| s.checked_add(offset))
            .and_then(|s| s.checked_add(element));
        if end.is_none_or(|e| e > length) {
            return Err(format!(
                "accessors[{at}] reads past the end of bufferViews[{v}]"
            ));
        }
    }
    if let Some(sparse) = acc.get("sparse") {
        let n = sparse["count"]
            .as_u64()
            .filter(|n| (1..=count).contains(n))
            .ok_or_else(|| format!("accessors[{at}].sparse.count is out of range"))?;
        for (part, size) in [
            (
                "indices",
                sparse["indices"]["componentType"]
                    .as_u64()
                    .and_then(component_size),
            ),
            ("values", Some(element)),
        ] {
            let size = size.ok_or_else(|| format!("accessors[{at}].sparse.{part} is invalid"))?;
            let p = &sparse[part];
            let v = index(p, "bufferView", views.len()).ok_or_else(|| {
                format!("accessors[{at}].sparse.{part}.bufferView is out of range")
            })?;
            let end = p["byteOffset"].as_u64().unwrap_or(0).checked_add(n * size);
            if end.is_none_or(|e| e > views[v].0) {
                return Err(format!(
                    "accessors[{at}].sparse.{part} reads past bufferViews[{v}]"
                ));
            }
        }
    }
    Ok(())
}

/// Indices between top-level arrays (meshes → accessors and materials,
/// nodes → meshes, children and skins, scenes → nodes, textures → images
/// and samplers, skins → accessors and joints).
fn check_references(json: &Value, accessors: usize) -> Result<(), String> {
    let len = |key| array(json, key).len();
    let (meshes, nodes, materials, images, samplers, skins) = (
        len("meshes"),
        len("nodes"),
        len("materials"),
        len("images"),
        len("samplers"),
        len("skins"),
    );
    let check = |value: Option<&Value>, limit: usize, what: &str| -> Result<(), String> {
        match value {
            None => Ok(()),
            Some(v)
                if v.as_u64()
                    .and_then(|i| usize::try_from(i).ok())
                    .is_some_and(|i| i < limit) =>
            {
                Ok(())
            }
            Some(_) => Err(format!("{what} is out of range")),
        }
    };
    for (m, mesh) in array(json, "meshes").iter().enumerate() {
        for (p, prim) in array(mesh, "primitives").iter().enumerate() {
            let at = format!("meshes[{m}].primitives[{p}]");
            for (name, a) in prim["attributes"].as_object().into_iter().flatten() {
                check(Some(a), accessors, &format!("{at}.attributes.{name}"))?;
            }
            check(prim.get("indices"), accessors, &format!("{at}.indices"))?;
            check(prim.get("material"), materials, &format!("{at}.material"))?;
            for (t, target) in array(prim, "targets").iter().enumerate() {
                for (name, a) in target.as_object().into_iter().flatten() {
                    check(Some(a), accessors, &format!("{at}.targets[{t}].{name}"))?;
                }
            }
        }
    }
    for (n, node) in array(json, "nodes").iter().enumerate() {
        check(node.get("mesh"), meshes, &format!("nodes[{n}].mesh"))?;
        check(node.get("skin"), skins, &format!("nodes[{n}].skin"))?;
        for c in array(node, "children") {
            check(Some(c), nodes, &format!("nodes[{n}].children"))?;
        }
    }
    for (s, scene) in array(json, "scenes").iter().enumerate() {
        for n in array(scene, "nodes") {
            check(Some(n), nodes, &format!("scenes[{s}].nodes"))?;
        }
    }
    for (t, tex) in array(json, "textures").iter().enumerate() {
        check(tex.get("source"), images, &format!("textures[{t}].source"))?;
        check(
            tex.get("sampler"),
            samplers,
            &format!("textures[{t}].sampler"),
        )?;
    }
    for (s, skin) in array(json, "skins").iter().enumerate() {
        check(
            skin.get("inverseBindMatrices"),
            accessors,
            &format!("skins[{s}].inverseBindMatrices"),
        )?;
        for j in array(skin, "joints") {
            check(Some(j), nodes, &format!("skins[{s}].joints"))?;
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    fn files(list: &[(&str, u64)]) -> impl Fn(&Path) -> Option<u64> {
        let map: Vec<(PathBuf, u64)> = list.iter().map(|(p, n)| (PathBuf::from(p), *n)).collect();
        move |p: &Path| map.iter().find(|(q, _)| q == p).map(|(_, n)| *n)
    }

    /// A triangle: 3 VEC3 floats (36 bytes) in `tri.bin`, plus a texture.
    fn triangle() -> Value {
        json!({
            "asset": {"version": "2.0"},
            "buffers": [{"uri": "tri.bin", "byteLength": 36}],
            "bufferViews": [{"buffer": 0, "byteLength": 36}],
            "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"}],
            "images": [{"uri": "textures/a%20b.png"}],
            "textures": [{"source": 0}],
            "materials": [{}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "material": 0}]}],
            "nodes": [{"mesh": 0}],
            "scenes": [{"nodes": [0]}]
        })
    }

    fn run(doc: &Value, list: &[(&str, u64)]) -> Result<BTreeSet<PathBuf>, String> {
        check(
            Path::new("model/tri.gltf"),
            doc.to_string().as_bytes(),
            &files(list),
        )
    }

    #[test]
    fn a_valid_model_passes_and_lists_its_files() {
        let ext = run(
            &triangle(),
            &[("model/tri.bin", 36), ("model/textures/a b.png", 9)],
        )
        .unwrap();
        assert!(ext.contains(Path::new("model/tri.bin")));
        assert!(ext.contains(Path::new("model/textures/a b.png")));
    }

    type Edit = Box<dyn Fn(&mut Value)>;

    #[test]
    fn broken_models_are_refused() {
        let ok_files = [("model/tri.bin", 36), ("model/textures/a b.png", 9)];
        let cases: Vec<(&str, Edit)> = vec![
            (
                "version",
                Box::new(|d| d["asset"]["version"] = json!("1.0")),
            ),
            (
                "short buffer",
                Box::new(|d| d["buffers"][0]["byteLength"] = json!(48)),
            ),
            (
                "view past buffer",
                Box::new(|d| d["bufferViews"][0]["byteOffset"] = json!(4)),
            ),
            (
                "accessor past view",
                Box::new(|d| d["accessors"][0]["count"] = json!(4)),
            ),
            (
                "bad component",
                Box::new(|d| d["accessors"][0]["componentType"] = json!(1)),
            ),
            (
                "bad stride",
                Box::new(|d| d["bufferViews"][0]["byteStride"] = json!(2)),
            ),
            (
                "view index",
                Box::new(|d| d["accessors"][0]["bufferView"] = json!(5)),
            ),
            (
                "attribute index",
                Box::new(|d| d["meshes"][0]["primitives"][0]["attributes"]["POSITION"] = json!(9)),
            ),
            ("node mesh", Box::new(|d| d["nodes"][0]["mesh"] = json!(3))),
            (
                "scene node",
                Box::new(|d| d["scenes"][0]["nodes"] = json!([7])),
            ),
            (
                "texture source",
                Box::new(|d| d["textures"][0]["source"] = json!(2)),
            ),
            (
                "escaping uri",
                Box::new(|d| d["buffers"][0]["uri"] = json!("../../tri.bin")),
            ),
            (
                "uri to a file the import lacks",
                Box::new(|d| d["buffers"][0]["uri"] = json!("../tri.bin")),
            ),
            (
                "absolute uri",
                Box::new(|d| d["buffers"][0]["uri"] = json!("/etc/passwd")),
            ),
            (
                "remote uri",
                Box::new(|d| d["images"][0]["uri"] = json!("https://evil.test/a.png")),
            ),
            (
                "missing file",
                Box::new(|d| d["buffers"][0]["uri"] = json!("other.bin")),
            ),
        ];
        for (what, edit) in cases {
            let mut doc = triangle();
            edit(&mut doc);
            assert!(run(&doc, &ok_files).is_err(), "{what} passed");
        }
        assert!(check(Path::new("a.gltf"), b"not json", &files(&[])).is_err());
    }

    #[test]
    fn uris_may_climb_within_the_import() {
        // A converted FBX pack: FBX/m.gltf next to Textures/ (#338).
        let mut doc = triangle();
        doc["images"][0]["uri"] = json!("../shared/a%20b.png");
        let refs = run(&doc, &[("model/tri.bin", 36), ("shared/a b.png", 9)]).unwrap();
        assert!(refs.contains(Path::new("shared/a b.png")), "{refs:?}");
        doc["images"][0]["uri"] = json!("./../../a.png");
        assert!(run(&doc, &[("model/tri.bin", 36)]).is_err());
    }

    #[test]
    fn glb_with_bin_chunk() {
        let json = json!({
            "asset": {"version": "2.0"},
            "buffers": [{"byteLength": 12}],
            "bufferViews": [{"buffer": 0, "byteLength": 12}],
            "accessors": [{"bufferView": 0, "componentType": 5126, "count": 1, "type": "VEC3"}]
        })
        .to_string();
        let mut json = json.into_bytes();
        while !json.len().is_multiple_of(4) {
            json.push(b' ');
        }
        let bin = [0u8; 12];
        let total = 12 + 8 + json.len() + 8 + bin.len();
        let mut glb = Vec::new();
        glb.extend_from_slice(b"glTF");
        glb.extend_from_slice(&2u32.to_le_bytes());
        glb.extend_from_slice(&u32::try_from(total).unwrap().to_le_bytes());
        glb.extend_from_slice(&u32::try_from(json.len()).unwrap().to_le_bytes());
        glb.extend_from_slice(&CHUNK_JSON.to_le_bytes());
        glb.extend_from_slice(&json);
        glb.extend_from_slice(&12u32.to_le_bytes());
        glb.extend_from_slice(&CHUNK_BIN.to_le_bytes());
        glb.extend_from_slice(&bin);
        assert!(
            check(Path::new("m.glb"), &glb, &files(&[]))
                .unwrap()
                .is_empty()
        );
        // Truncated: the header claims more than the file has.
        assert!(check(Path::new("m.glb"), &glb[..glb.len() - 4], &files(&[])).is_err());
    }
}
