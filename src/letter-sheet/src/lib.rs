//! Finds textures by key in the game's texture pools (data\ttdb\**\*.ttpf) and
//! unpacks them to RGBA. It only ever reads the game's files.
//!
//! The pool and picture decoding in `bcpack` is bcpack-rs by Ahmet Dedeler, as
//! kept in VISE. See THIRD_PARTY_NOTICES.md.

mod bcpack;

use bcpack::bc1::{QuadTable, Window};
use bcpack::pixels::{blocks_to_rgba, mode_from_dxgi};
use bcpack::texture::TextureDecoder;
use bcpack::ttpf::{untile_order, Store, Texture};
use std::fs::File;
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

pub struct Picture {
    pub width: u32,
    pub height: u32,
    pub dxgi: u32,
    pub signed: bool,
    pub rgba: Vec<u8>,
}

/// Folders named in the settings of Vodka and its forks, which can keep the game anywhere.
/// Each fork has its own settings folder, so every `launcher-config.json` is read.
fn launcher_folders(settings: &[PathBuf]) -> Vec<PathBuf> {
    fn paths(v: &serde_json::Value, out: &mut Vec<PathBuf>) {
        match v {
            serde_json::Value::String(s) if Path::new(s).is_absolute() => out.push(s.into()),
            serde_json::Value::Array(a) => a.iter().for_each(|v| paths(v, out)),
            serde_json::Value::Object(o) => o.values().for_each(|v| paths(v, out)),
            _ => {}
        }
    }
    let mut out = Vec::new();
    for dir in settings {
        let Ok(list) = std::fs::read_dir(dir) else { continue };
        let mut subs: Vec<PathBuf> = list.flatten().map(|e| e.path()).collect();
        subs.sort();
        for sub in subs {
            let Ok(text) = std::fs::read_to_string(sub.join("launcher-config.json")) else { continue };
            if let Ok(v) = serde_json::from_str(text.trim_start_matches('\u{feff}')) {
                paths(&v, &mut out);
            }
        }
    }
    out
}

/// The game's folders (they hold data\ttdb), likeliest first. Some runners keep the game
/// beside their own folder, so each folder above `starts` and its subfolders are looked at.
pub fn game_folders(starts: &[PathBuf]) -> Vec<PathBuf> {
    let var = |v: &&str| std::env::var_os(v).map(PathBuf::from);
    let mut named: Vec<PathBuf> = ["VISE_GAME_DIR", "LARP_GAME_DIR", "GAME_DIR"].iter().filter_map(var).collect();
    named.extend(std::env::args_os().skip(1).map(PathBuf::from));
    named.extend(std::env::current_dir());
    let settings: Vec<PathBuf> = ["APPDATA", "LOCALAPPDATA"].iter().filter_map(var).collect();
    named.extend(launcher_folders(&settings));
    let mut all = Vec::new();
    for p in named {
        all.extend([p.clone(), p.join("game"), p.join("content")]);
        all.extend(p.parent().map(Path::to_path_buf)); // it may name the game's .exe
    }
    for start in starts {
        for dir in start.ancestors().take(5) {
            all.push(dir.to_path_buf());
            if let Ok(list) = std::fs::read_dir(dir) {
                let mut sub: Vec<PathBuf> = list.flatten().take(200).map(|e| e.path()).collect();
                sub.sort();
                all.extend(sub);
            }
        }
    }
    let mut seen = std::collections::HashSet::new();
    all.retain(|p| p.is_absolute() && seen.insert(p.to_string_lossy().to_lowercase()) && p.join("data").join("ttdb").is_dir());
    all
}

/// Every texture pool of a game folder.
fn pools(game: &Path) -> Vec<PathBuf> {
    fn walk(dir: &Path, depth: u32, out: &mut Vec<PathBuf>) {
        let Ok(list) = std::fs::read_dir(dir) else { return };
        let mut entries: Vec<PathBuf> = list.flatten().map(|e| e.path()).collect();
        entries.sort();
        for p in entries {
            if p.is_dir() {
                if depth < 4 {
                    walk(&p, depth + 1, out);
                }
            } else if p.extension().is_some_and(|e| e.eq_ignore_ascii_case("ttpf")) {
                out.push(p);
            }
        }
    }
    let mut out = Vec::new();
    walk(&game.join("data").join("ttdb"), 0, &mut out);
    out
}

/// Which of `keys` a pool holds, from its index alone.
fn holds(pool: &Path, keys: &[u64]) -> std::io::Result<Vec<bool>> {
    let bad = |m: &str| std::io::Error::new(std::io::ErrorKind::InvalidData, m.to_string());
    let mut f = File::open(pool)?;
    let mut head = [0u8; 20];
    f.read_exact(&mut head)?;
    if &head[..4] != b"RDS5" {
        return Err(bad("not a texture pool"));
    }
    let at = (u32::from_le_bytes(head[16..20].try_into().unwrap()) as u64) << 8;
    f.seek(SeekFrom::Start(at))?;
    let mut index = [0u8; 16];
    f.read_exact(&mut index)?;
    let count = u32::from_le_bytes(index[8..12].try_into().unwrap()) as usize;
    if &index[..4] != b"ETPF" || count > 1 << 21 {
        return Err(bad("no texture index"));
    }
    f.seek(SeekFrom::Current(count as i64 * 16))?;
    let mut raw = vec![0u8; count * 8];
    f.read_exact(&mut raw)?;
    let mut found = vec![false; keys.len()];
    for k in raw.chunks_exact(8) {
        let k = u64::from_le_bytes(k.try_into().unwrap());
        for (i, want) in keys.iter().enumerate() {
            found[i] |= k == *want;
        }
    }
    Ok(found)
}

/// Reads a texture stored as plain RGBA, 4 bytes a pixel, with a single size. The three ways
/// of ordering its pixels take the same room, so the one that gives the smoothest picture
/// is it: the wrong ones cut the letters to pieces.
fn unpack_plain(store: &Store, tex: &Texture) -> std::io::Result<(Vec<u8>, &'static str)> {
    let bad = |m: &str| std::io::Error::new(std::io::ErrorKind::InvalidData, m.to_string());
    if tex.mips != 1 || tex.array_size != 1 {
        return Err(bad("plain pixels in several sizes"));
    }
    let (w, h) = (tex.width as usize, tex.height as usize);
    // Name, order of the pixels inside a tile, tile width and height.
    let ways = [("64K tiles", "xxyyxyyxyxyxyx", 128, 128), ("4K tiles", "xxyyyxyxyx", 32, 32), ("rows", "", 64, 1)];
    let mut best: Option<(u64, Vec<u8>, &'static str)> = None;
    let mut last = bad("no pixels");
    for (name, order, tw, th) in ways {
        let (pw, ph) = (w.next_multiple_of(tw), h.next_multiple_of(th));
        let len = pw * ph * 4;
        let mut raw = Vec::with_capacity(len);
        let read = store.locate(tex.vstart, tex.vstart + len as u64).and_then(|spans| {
            for (chunk, from, to) in spans {
                let bytes = store.plain_chunk(chunk)?;
                raw.extend_from_slice(bytes.get(from as usize..to as usize).ok_or_else(|| bad("short chunk"))?);
            }
            Ok(())
        });
        if let Err(e) = read {
            last = e;
            continue;
        }
        let mut out = vec![0u8; w * h * 4];
        let places = if order.is_empty() { (0..pw * ph).map(Some).collect() } else { untile_order(pw * ph, pw, ph, order) };
        for (from, to) in places.into_iter().enumerate() {
            let Some(to) = to else { continue };
            let (x, y) = (to % pw, to / pw);
            if x < w && y < h {
                out[(y * w + x) * 4..][..4].copy_from_slice(&raw[from * 4..][..4]);
            }
        }
        let gap = |a: usize, b: usize| (0..4).map(|k| out[a * 4 + k].abs_diff(out[b * 4 + k]) as u64).sum::<u64>();
        let mut rough = 0;
        for y in 1..h {
            for x in 1..w {
                rough += gap(y * w + x, y * w + x - 1) + gap(y * w + x, (y - 1) * w + x);
            }
        }
        if best.as_ref().is_none_or(|b| rough < b.0) {
            best = Some((rough, out, name));
        }
    }
    best.map(|(_, rgba, name)| (rgba, name)).ok_or(last)
}

/// Unpacks one texture, at the largest size no wider than `max_width`.
pub fn unpack(pool: &Path, key: u64, max_width: u32) -> std::io::Result<(Picture, String)> {
    let bad = |m: String| std::io::Error::new(std::io::ErrorKind::InvalidData, m);
    let store = Store::open(pool)?;
    let tex = store
        .textures()?
        .into_iter()
        .find(|t| t.hash == key)
        .ok_or_else(|| bad("texture not in the pool".into()))?;
    let about = format!(
        "{}x{}, format {}, {} sizes, layout {}",
        tex.width, tex.height, tex.dxgi, tex.mips, tex.tile_mode
    );
    if matches!(tex.dxgi, 28 | 29) {
        let (rgba, order) = unpack_plain(&store, &tex).map_err(|e| bad(format!("{about}: {e}")))?;
        let picture = Picture { width: tex.width, height: tex.height, dxgi: tex.dxgi, signed: false, rgba };
        return Ok((picture, format!("{about}, plain pixels in {order}")));
    }
    let (mode, signed) =
        mode_from_dxgi(tex.dxgi).ok_or_else(|| bad(format!("{about}: unknown format")))?;
    let mut mip = 0;
    while mip + 1 < tex.mips && (tex.width >> mip) > max_width {
        mip += 1;
    }
    let (window, quads) = (Window::default_table(), QuadTable::default_table());
    let level = TextureDecoder::new(&store, &window, &quads)
        .subresource(&tex, mip, 0)
        .map_err(|e| bad(format!("{about}: {e}")))?;
    let rgba = blocks_to_rgba(
        mode,
        signed,
        &level.blocks,
        level.bw,
        level.bh,
        level.width as usize,
        level.height as usize,
    )?;
    let picture = Picture {
        width: level.width,
        height: level.height,
        dxgi: tex.dxgi,
        signed,
        rgba,
    };
    Ok((picture, about))
}

/// Finds and unpacks every key. `note` gets what happened, for the log.
pub fn load(starts: &[PathBuf], keys: &[u64], max_width: &[u32], note: &mut String) -> Vec<Option<Picture>> {
    let mut out: Vec<Option<Picture>> = keys.iter().map(|_| None).collect();
    let games = game_folders(starts);
    if games.is_empty() {
        note.push_str("no folder with data\\ttdb near the runner\n");
    }
    for game in &games {
        let (mut read, mut unread) = (0, 0);
        for pool in pools(game) {
            let Ok(found) = holds(&pool, keys) else {
                unread += 1;
                continue;
            };
            read += 1;
            for i in 0..keys.len() {
                if !found[i] || out[i].is_some() {
                    continue;
                }
                let name = pool.strip_prefix(game).unwrap_or(&pool).display();
                match unpack(&pool, keys[i], max_width[i]) {
                    Ok((p, about)) => {
                        note.push_str(&format!("{:016X} in {name}: {about}, read at {}x{}\n", keys[i], p.width, p.height));
                        out[i] = Some(p);
                    }
                    Err(e) => note.push_str(&format!("{:016X} in {name}: {e}\n", keys[i])),
                }
            }
            if out.iter().all(Option::is_some) {
                break;
            }
        }
        note.push_str(&format!("{}: looked in {read} texture pools, {unread} unreadable\n", game.display()));
        if out.iter().all(Option::is_some) {
            break;
        }
    }
    out
}

// ---- for the plugin ----

#[repr(C)]
pub struct CPicture {
    pub width: u32,
    pub height: u32,
    pub dxgi: u32,
    pub is_signed: u32,
    /// width * height * 4 bytes, until `letter_sheet_free`. Null when the texture wasn't read.
    pub rgba: *const u8,
}

/// # Safety
/// `starts` is `starts_len` bytes of UTF-8, one folder per line. `keys`, `max_width` and `out`
/// have `count` entries. `note` has room for `note_cap` bytes and ends up null-terminated.
#[no_mangle]
pub unsafe extern "C" fn letter_sheet_load(
    starts: *const u8,
    starts_len: usize,
    keys: *const u64,
    max_width: *const u32,
    out: *mut CPicture,
    count: usize,
    note: *mut u8,
    note_cap: usize,
) {
    let run = || {
        let text = String::from_utf8_lossy(std::slice::from_raw_parts(starts, starts_len)).into_owned();
        let starts: Vec<PathBuf> = text.lines().filter(|l| !l.is_empty()).map(PathBuf::from).collect();
        let keys = std::slice::from_raw_parts(keys, count);
        let widths = std::slice::from_raw_parts(max_width, count);
        let mut said = String::new();
        let got = load(&starts, keys, widths, &mut said);
        (got, said)
    };
    let (got, said) = std::panic::catch_unwind(std::panic::AssertUnwindSafe(run))
        .unwrap_or_else(|_| ((0..count).map(|_| None).collect(), "the reader stopped on a file it can't handle".into()));
    for (i, p) in got.into_iter().enumerate() {
        *out.add(i) = match p {
            Some(p) => CPicture {
                width: p.width,
                height: p.height,
                dxgi: p.dxgi,
                is_signed: p.signed as u32,
                rgba: Box::leak(p.rgba.into_boxed_slice()).as_ptr(),
            },
            None => CPicture { width: 0, height: 0, dxgi: 0, is_signed: 0, rgba: std::ptr::null() },
        };
    }
    if note_cap > 0 {
        let n = said.len().min(note_cap - 1);
        std::ptr::copy_nonoverlapping(said.as_ptr(), note, n);
        *note.add(n) = 0;
    }
}

/// Gives a picture's memory back.
///
/// # Safety
/// `rgba` and `len` are from one `letter_sheet_load`, used no more. Null is fine.
#[no_mangle]
pub unsafe extern "C" fn letter_sheet_free(rgba: *const u8, len: usize) {
    if !rgba.is_null() {
        drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(rgba as *mut u8, len)));
    }
}

/// Saves a picture as PNG, so a sheet that isn't as expected can be looked at.
///
/// # Safety
/// `path` is `path_len` bytes of UTF-8, `rgba` holds width * height * 4 bytes.
#[no_mangle]
pub unsafe extern "C" fn letter_sheet_save(path: *const u8, path_len: usize, rgba: *const u8, width: u32, height: u32) -> bool {
    std::panic::catch_unwind(|| {
        let path = String::from_utf8_lossy(std::slice::from_raw_parts(path, path_len)).into_owned();
        let pixels = std::slice::from_raw_parts(rgba, width as usize * height as usize * 4);
        bcpack::ttpf::png_rgba(pixels, width, height).and_then(|png| std::fs::write(path, png)).is_ok()
    })
    .unwrap_or(false)
}
