//! The player's Nintendo Switch packages, read with their own keys: an .xci (game card) or .nsp (eShop) of the game and
//! the .nsp of its update (or a merged .nsp/.xci containing both base and update), unpacked to the exefs/ and romfs/
//! folders the rest of `setup` takes (hlbuild setup --dump <file> [--update <file>] --keys <prod.keys>). Only what that
//! needs: PFS0 and HFS0 containers, NCA3 headers (AES-XTS), the key area or a ticket's title key (AES-ECB), sections in
//! AES-CTR, the update's RomFS through its BKTR tables (AES-CTR-EX, and the relocation table onto the game's own RomFS),
//! and the RomFS file tree. Layouts as hactool (github.com/SciresM/hactool) reads them. No keys are shipped or kept: the
//! player's file is read where it is.

use aes::cipher::{generic_array::GenericArray, BlockDecrypt, BlockEncrypt, KeyInit};
use aes::Aes128;
use rayon::prelude::*;
use std::collections::HashMap;
use std::fs::{self, File};
use std::io::Write;
use std::path::Path;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

type R<T> = Result<T, String>;

fn u32le(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes(b[o..o + 4].try_into().unwrap())
}
fn u64le(b: &[u8], o: usize) -> u64 {
    u64::from_le_bytes(b[o..o + 8].try_into().unwrap())
}
fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{:02x}", x)).collect()
}

// ---------------------------------------------------------------------------------------------- keys
/// `name = hex` lines (prod.keys), or `rights ID = title key` lines (title.keys)
fn hex_lines(text: &str) -> HashMap<String, Vec<u8>> {
    let mut m = HashMap::new();
    for l in text.lines() {
        if let Some((k, v)) = l.split_once('=') {
            let v = v.trim();
            if v.len() % 2 == 0 && v.bytes().all(|c| c.is_ascii_hexdigit()) {
                let b = (0..v.len()).step_by(2).map(|i| u8::from_str_radix(&v[i..i + 2], 16).unwrap()).collect();
                m.insert(k.trim().to_lowercase(), b);
            }
        }
    }
    m
}

/// prod.keys, and the title keys of title.keys by rights ID (for a package whose ticket is personalised or missing)
pub struct Keys(HashMap<String, Vec<u8>>, HashMap<String, Vec<u8>>);

impl Keys {
    pub fn read(p: &Path) -> R<Keys> {
        let text = fs::read_to_string(p).map_err(|e| format!("{}: {}", p.display(), e))?;
        let m = hex_lines(&text);
        if !m.contains_key("header_key") {
            return Err(format!("{}: no header_key in it; give your console's prod.keys", p.display()));
        }
        Ok(Keys(m, HashMap::new()))
    }
    /// title.keys: `given` (--title-keys) alone, else a title.keys in the folder of any of `beside` when there is one
    fn read_titles(&mut self, given: Option<&Path>, beside: &[&Path]) -> R<()> {
        if let Some(g) = given {
            let text = fs::read_to_string(g).map_err(|e| format!("--title-keys {}: {}", g.display(), e))?;
            self.1 = hex_lines(&text);
            return Ok(());
        }
        for d in beside.iter().filter_map(|p| p.parent()) {
            if let Ok(text) = fs::read_to_string(d.join("title.keys")) {
                self.1.extend(hex_lines(&text));
            }
        }
        Ok(())
    }
    fn get(&self, name: &str, len: usize) -> R<&[u8]> {
        match self.0.get(name) {
            Some(k) if k.len() == len => Ok(k),
            _ => Err(format!("your keys file has no {} (dumped from an older console firmware?)", name)),
        }
    }
}

// ---------------------------------------------------------------------------------------------- AES
fn aes(key: &[u8]) -> Aes128 {
    Aes128::new(GenericArray::from_slice(key))
}

fn ecb_decrypt(key: &[u8], data: &mut [u8]) {
    let c = aes(key);
    data.chunks_exact_mut(16).for_each(|b| c.decrypt_block(GenericArray::from_mut_slice(b)));
}

/// AES-XTS with the Switch's tweak: the sector number big-endian (the standard one is little-endian)
fn xts_decrypt(key: &[u8], data: &mut [u8], sector_size: usize) {
    let (k1, k2) = (aes(&key[..16]), aes(&key[16..32]));
    for (n, sector) in data.chunks_mut(sector_size).enumerate() {
        let mut t = GenericArray::clone_from_slice(&(n as u128).to_be_bytes());
        k2.encrypt_block(&mut t);
        for b in sector.chunks_exact_mut(16) {
            b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
            k1.decrypt_block(GenericArray::from_mut_slice(b));
            b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
            let mut carry = 0;
            for x in t.iter_mut() {
                let c = *x >> 7;
                *x = (*x << 1) | carry;
                carry = c;
            }
            if carry != 0 {
                t[0] ^= 0x87;
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------- storages
trait Storage: Send + Sync {
    fn read(&self, off: u64, buf: &mut [u8]) -> R<()>;
}

/// a part of the package file, from `base`
struct Slice {
    f: Arc<File>,
    base: u64,
}

impl Storage for Slice {
    fn read(&self, off: u64, mut buf: &mut [u8]) -> R<()> {
        let mut at = self.base + off;
        while !buf.is_empty() {
            #[cfg(unix)]
            let n = std::os::unix::fs::FileExt::read_at(&*self.f, buf, at);
            #[cfg(windows)]
            let n = std::os::windows::fs::FileExt::seek_read(&*self.f, buf, at);
            match n {
                Ok(0) => return Err("the package ends early: an incomplete or damaged file".into()),
                Ok(n) => {
                    buf = &mut buf[n..];
                    at += n as u64;
                }
                Err(e) => return Err(e.to_string()),
            }
        }
        Ok(())
    }
}

/// an NCA section in AES-CTR: the counter is the section's 8 bytes and the offset in the NCA / 16, big-endian. CTR-EX
/// (an update's RomFS): `ex` lists from which section offset the counter's second word is another value.
struct Ctr {
    inner: Slice,
    cipher: Aes128,
    nca_off: u64,
    iv: [u8; 8],
    ex: Vec<(u64, u32)>,
}

impl Storage for Ctr {
    fn read(&self, off: u64, buf: &mut [u8]) -> R<()> {
        let start = off & !15;
        let end = (off + buf.len() as u64 + 15) & !15;
        let mut data = vec![0u8; (end - start) as usize];
        self.inner.read(start, &mut data)?;
        let mut ks: Vec<GenericArray<u8, _>> = Vec::with_capacity(data.len() / 16);
        let mut i = self.ex.partition_point(|e| e.0 <= start);
        for n in 0..data.len() as u64 / 16 {
            let at = start + n * 16;
            while i < self.ex.len() && self.ex[i].0 <= at {
                i += 1;
            }
            let mut b = [0u8; 16];
            b[..8].copy_from_slice(&self.iv);
            if i > 0 {
                b[4..8].copy_from_slice(&self.ex[i - 1].1.to_be_bytes());
            }
            b[8..].copy_from_slice(&((self.nca_off + at) >> 4).to_be_bytes());
            ks.push(GenericArray::from(b));
        }
        self.cipher.encrypt_blocks(&mut ks);
        for (d, k) in data.chunks_exact_mut(16).zip(&ks) {
            d.iter_mut().zip(k.iter()).for_each(|(x, y)| *x ^= y);
        }
        let skip = (off - start) as usize;
        buf.copy_from_slice(&data[skip..skip + buf.len()]);
        Ok(())
    }
}

/// an update's RomFS section as the game sees it: runs of the update's own data and of the game's RomFS section
struct Indirect {
    base: Arc<dyn Storage>,
    patch: Arc<dyn Storage>,
    map: Vec<(u64, u64, bool)>, // virtual offset, physical offset, from the update
    end: u64,
}

impl Storage for Indirect {
    fn read(&self, mut off: u64, mut buf: &mut [u8]) -> R<()> {
        while !buf.is_empty() {
            let i = self.map.partition_point(|e| e.0 <= off);
            if i == 0 || off >= self.end {
                return Err(format!("the update's RomFS has no data at {:#x}", off));
            }
            let (virt, phys, patch) = self.map[i - 1];
            let next = self.map.get(i).map(|e| e.0).unwrap_or(self.end);
            let n = buf.len().min((next - off) as usize);
            let (now, rest) = buf.split_at_mut(n);
            if patch { &self.patch } else { &self.base }.read(phys + (off - virt), now)?;
            buf = rest;
            off += n as u64;
        }
        Ok(())
    }
}

/// a storage seen from `base` on
struct Sub(Arc<dyn Storage>, u64);

impl Storage for Sub {
    fn read(&self, off: u64, buf: &mut [u8]) -> R<()> {
        self.0.read(self.1 + off, buf)
    }
}

// ---------------------------------------------------------------------------------------------- containers
/// a PFS0 (.nsp, an ExeFS) or HFS0 (the partitions of an .xci): name, offset in `s`, size
fn container(s: &dyn Storage, at: u64) -> R<Vec<(String, u64, u64)>> {
    let mut h = [0u8; 16];
    s.read(at, &mut h)?;
    let size = match &h[..4] {
        b"PFS0" => 0x18,
        b"HFS0" => 0x40,
        _ => return Err("not an .nsp or .xci (no PFS0 or HFS0 header)".into()),
    };
    let (n, strings) = (u32le(&h, 4) as usize, u32le(&h, 8) as usize);
    if n > 100_000 || strings > 1 << 24 {
        return Err("a damaged package (its file table is too large)".into());
    }
    let mut t = vec![0u8; n * size + strings];
    s.read(at + 16, &mut t)?;
    let data = at + 16 + t.len() as u64;
    (0..n)
        .map(|i| {
            let e = &t[i * size..];
            let name = &t[n * size + u32le(e, 16) as usize..];
            let name = String::from_utf8_lossy(&name[..name.iter().position(|&c| c == 0).unwrap_or(name.len())]).into_owned();
            Ok((name, data + u64le(e, 0), u64le(e, 8)))
        })
        .collect()
}

/// the files of an .nsp, or of an .xci's secure partition (where its NCAs are), with their offsets in the file
fn package_files(f: &Arc<File>) -> R<Vec<(String, u64, u64)>> {
    let s = Slice { f: f.clone(), base: 0 };
    let mut h = [0u8; 4];
    s.read(0, &mut h)?;
    if &h == b"PFS0" {
        return container(&s, 0);
    }
    for skip in [0, 0x1000] {
        // a card image with its key area in front starts 0x1000 later
        let mut x = [0u8; 0x40];
        s.read(skip + 0x100, &mut x)?;
        if &x[..4] == b"HEAD" {
            let root = skip + u64le(&x, 0x30);
            let secure = container(&s, root)?
                .into_iter()
                .find(|p| p.0 == "secure")
                .ok_or("the .xci has no secure partition")?;
            return container(&s, secure.1);
        }
    }
    Err("not an .nsp or .xci (no PFS0 or HFS0 header)".into())
}

// ---------------------------------------------------------------------------------------------- NCA
struct Nca {
    f: Arc<File>,
    at: u64, // in the package file
    header: Vec<u8>,
    key: [u8; 16], // the sections' AES-CTR key
}

impl Nca {
    fn finish_open(f: &Arc<File>, at: u64, header: Vec<u8>, keys: &Keys, tickets: &HashMap<String, Vec<u8>>) -> R<Nca> {
        let rev = header[0x206].max(header[0x220]).saturating_sub(1);
        let rights = &header[0x230..0x240];
        let mut key = [0u8; 16];
        if rights.iter().any(|&b| b != 0) {
            let tik = tickets.get(&hex(rights));
            let common = tik.and_then(|tik| {
                let body = 4 + match u32le(tik, 0) {
                    0x10000 | 0x10003 => 0x200 + 0x3C,
                    0x10001 | 0x10004 => 0x100 + 0x3C,
                    _ => 0x3C + 0x40,
                };
                (tik.len() >= body + 0x150 && tik[body + 0x141] == 0).then(|| &tik[body + 0x40..body + 0x50])
            });
            // a personalised ticket's key is encrypted for one console: title.keys has it the way a common ticket does
            match common.or_else(|| keys.1.get(&hex(rights)).filter(|k| k.len() == 16).map(|k| &k[..])) {
                Some(k) => key.copy_from_slice(k),
                None if tik.is_none() => {
                    return Err(format!(
                        "the package has no ticket {}.tik for its title key, and no title.keys has it (--title-keys <title.keys>)",
                        hex(rights)
                    ))
                }
                None => {
                    return Err("the ticket is personalised (tied to one console): give your console's title.keys (--title-keys <title.keys>, or beside prod.keys), or a package with a common ticket".into())
                }
            }
            ecb_decrypt(keys.get(&format!("titlekek_{:02x}", rev), 16)?, &mut key);
        } else {
            let kind = ["application", "ocean", "system"].get(header[0x207] as usize).ok_or("an unknown key area")?;
            let mut area = header[0x300..0x340].to_vec();
            ecb_decrypt(keys.get(&format!("key_area_key_{}_{:02x}", kind, rev), 16)?, &mut area);
            key.copy_from_slice(&area[0x20..0x30]);
        }
        Ok(Nca { f: f.clone(), at, header, key })
    }

    fn size(&self) -> u64 {
        u64le(&self.header, 0x208)
    }

    fn title_id(&self) -> u64 {
        u64le(&self.header, 0x210)
    }

    fn sdk_version(&self) -> u32 {
        u32le(&self.header, 0x21C)
    }

    /// True if any RomFS section uses AES-CTR-EX (BKTR patch against a base game).
    fn is_bktr_patch(&self) -> bool {
        (0..4).any(|i| {
            u32le(&self.header, 0x244 + i * 0x10) != 0
                && self.header[0x402 + i * 0x200] == 0
                && self.header[0x404 + i * 0x200] == 4
        })
    }

    /// True if this Program NCA is an update/patch rather than a base game.
    fn is_patch(&self) -> bool {
        self.is_bktr_patch() || (self.title_id() & 0xFFF) == 0x800
    }

    /// section i's header (0x200 bytes) and its storage, decrypted as its header says
    fn section(&self, i: usize, ex: Vec<(u64, u32)>) -> R<(&[u8], Arc<dyn Storage>)> {
        let start = u32le(&self.header, 0x240 + i * 0x10) as u64 * 0x200;
        let h = &self.header[0x400 + i * 0x200..0x600 + i * 0x200];
        let inner = Slice {
            f: self.f.clone(),
            base: self.at + start,
        };
        let s: Arc<dyn Storage> = match h[4] {
            1 => Arc::new(inner),
            3 | 4 => {
                let mut iv = [0u8; 8];
                iv.iter_mut().zip(h[0x140..0x148].iter().rev()).for_each(|(a, b)| *a = *b);
                Arc::new(Ctr {
                    inner,
                    cipher: aes(&self.key),
                    nca_off: start,
                    iv,
                    ex,
                })
            }
            e => return Err(format!("section {} is in an encryption this does not read ({})", i, e)),
        };
        Ok((h, s))
    }

    /// the section of the given kind (0 RomFS, 1 PFS0) that holds the program's ExeFS / RomFS
    fn find(&self, fs_type: u8) -> R<usize> {
        (0..4)
            .filter(|&i| u32le(&self.header, 0x244 + i * 0x10) != 0 && self.header[0x402 + i * 0x200] == fs_type)
            .find(|&i| fs_type == 0 || self.exefs(i).map(|v| v.iter().any(|f| f.0 == "main")).unwrap_or(false))
            .ok_or_else(|| format!("the program has no {}", if fs_type == 0 { "RomFS" } else { "ExeFS" }))
    }

    fn exefs(&self, i: usize) -> R<Vec<(String, u64, u64)>> {
        let (h, s) = self.section(i, vec![])?;
        container(&*s, u64le(h, 0x40)) // the PFS0's offset in the section, after its hash table
    }
}

/// the RomFS level of a section's IVFC header (its last level)
fn romfs_level(h: &[u8]) -> R<u64> {
    if &h[8..12] != b"IVFC" {
        return Err("the RomFS section has no IVFC header".into());
    }
    Ok(u64le(h, 0x18 + 5 * 0x18))
}

/// the BKTR table at section offset `table` (offset, size, its entry size), flattened over its buckets
fn bktr_entries(s: &dyn Storage, h: &[u8], entry: usize) -> R<(Vec<Vec<u8>>, u64)> {
    let (off, size) = (u64le(h, 0), u64le(h, 8));
    if &h[0x10..0x14] != b"BKTR" || size > 1 << 30 {
        return Err("the update's RomFS has no BKTR tables".into());
    }
    let mut t = vec![0u8; size as usize];
    s.read(off, &mut t)?;
    let (buckets, total) = (u32le(&t, 4) as usize, u64le(&t, 8));
    let mut out = Vec::new();
    for b in 0..buckets {
        let k = &t.get(0x4000 + b * 0x4000..0x8000 + b * 0x4000).ok_or("a damaged BKTR table")?;
        let n = u32le(k, 4) as usize;
        out.extend((0..n.min((0x4000 - 0x10) / entry)).map(|i| k[0x10 + i * entry..0x10 + (i + 1) * entry].to_vec()));
    }
    Ok((out, total))
}

/// Best-effort read of a Meta NCA (.cnmt.nca, or a Meta .nca in an .xci) to map each listed `<nca_id>.nca`
/// to its PackagedContentMeta title version. Used to pick the newest update when a merged package has more than one.
fn cnmt_versions(nca: &Nca, out: &mut HashMap<String, u32>) {
    let Ok((h, s)) = nca.section(0, vec![]) else { return };
    if h[2] != 1 {
        return; // section 0 is PFS0
    }
    let Ok(entries) = container(&*s, u64le(h, 0x40)) else { return };
    for (name, off, size) in entries {
        if !name.to_ascii_lowercase().ends_with(".cnmt") || size < 0x20 || size > 1 << 20 {
            continue;
        }
        let mut buf = vec![0u8; size as usize];
        if s.read(off, &mut buf).is_err() {
            continue;
        }
        let version = u32le(&buf, 8);
        let ext = u16::from_le_bytes([buf[0x0E], buf[0x0F]]) as usize;
        let count = u16::from_le_bytes([buf[0x10], buf[0x11]]) as usize;
        let base_off = 0x20 + ext;
        for i in 0..count {
            let e = base_off + i * 0x38;
            if e + 0x38 > buf.len() {
                break;
            }
            let nca_name = format!("{}.nca", hex(&buf[e + 0x20..e + 0x30]));
            out.entry(nca_name).and_modify(|v| *v = (*v).max(version)).or_insert(version);
        }
    }
}

/// the base and/or update program NCAs of a package (merged .nsp/.xci packages carry both; DLC and control NCAs are skipped)
fn package_programs(path: &Path, keys: &Keys) -> R<(Option<Nca>, Option<Nca>)> {
    let p = package_contents(path, keys)?;
    Ok((p.base, p.patch))
}

struct Package {
    base: Option<Nca>,
    patch: Option<Nca>,
    guides: Vec<Nca>, // HtmlDocument contents: the pages of the pause menu's Guide
}

fn package_contents(path: &Path, keys: &Keys) -> R<Package> {
    let f = Arc::new(File::open(path).map_err(|e| format!("{}: {}", path.display(), e))?);
    let files = package_files(&f)?;
    let mut tickets = HashMap::new();
    for (n, o, l) in &files {
        let low = n.to_ascii_lowercase();
        if let Some(id) = low.strip_suffix(".tik") {
            let mut t = vec![0u8; (*l).min(0x1000) as usize];
            Slice { f: f.clone(), base: *o }.read(0, &mut t)?;
            tickets.insert(id.to_string(), t);
        }
    }
    let mut versions = HashMap::new();
    let mut bases: Vec<Nca> = Vec::new();
    let mut patches: Vec<(String, Nca)> = Vec::new();
    let mut guides = Vec::new();
    let header_key = keys.get("header_key", 32)?;
    for (n, o, _) in &files {
        let low = n.to_ascii_lowercase();
        if !low.ends_with(".nca") {
            continue;
        }
        let mut header = vec![0u8; 0xC00];
        Slice { f: f.clone(), base: *o }
            .read(0, &mut header)
            .map_err(|e| format!("{}: {}: {}", path.display(), n, e))?;
        xts_decrypt(header_key, &mut header, 0x200);
        if &header[0x200..0x204] != b"NCA3" {
            return Err(format!(
                "{}: {}: an NCA header does not decrypt (another console's keys, or a damaged package)",
                path.display(),
                n
            ));
        }
        match header[0x205] {
            0 => {
                let nca = Nca::finish_open(&f, *o, header, keys, &tickets).map_err(|e| format!("{}: {}: {}", path.display(), n, e))?;
                if nca.is_patch() {
                    patches.push((low, nca));
                } else {
                    bases.push(nca);
                }
            }
            1 => {
                // Meta (.cnmt.nca in .nsp, or <hash>.nca in .xci): best-effort version lookup
                if let Ok(meta) = Nca::finish_open(&f, *o, header, keys, &tickets) {
                    cnmt_versions(&meta, &mut versions);
                }
            }
            3 => guides.extend(Nca::finish_open(&f, *o, header, keys, &tickets)), // best effort: a legal notice or the guide
            _ => {} // control, data, or DLC public data
        }
    }
    let base = bases.into_iter().max_by_key(|n| n.size());
    let patch = if patches.is_empty() {
        None
    } else {
        let matching: Vec<(String, Nca)> = match &base {
            Some(b) => {
                let app = b.title_id() & !0xFFF;
                if patches.iter().any(|(_, p)| (p.title_id() & !0xFFF) == app) {
                    patches.into_iter().filter(|(_, p)| (p.title_id() & !0xFFF) == app).collect()
                } else {
                    patches
                }
            }
            None => patches,
        };
        matching
            .into_iter()
            .max_by_key(|(name, p)| (versions.get(name).copied().unwrap_or(0), p.sdk_version(), p.size()))
            .map(|(_, p)| p)
    };
    Ok(Package { base, patch, guides })
}

// ---------------------------------------------------------------------------------------------- RomFS
/// the files of a RomFS: path, offset in `s`, size
fn romfs_files(s: &dyn Storage) -> R<Vec<(String, u64, u64)>> {
    let mut h = [0u8; 0x50];
    s.read(0, &mut h)?;
    if u64le(&h, 0) != 0x50 {
        return Err("the RomFS header is not readable (wrong keys, or the update does not belong to this game)".into());
    }
    let table = |o: usize| -> R<Vec<u8>> {
        let (off, size) = (u64le(&h, o), u64le(&h, o + 8));
        if size > 1 << 28 {
            return Err("a damaged RomFS".into());
        }
        let mut t = vec![0u8; size as usize];
        s.read(off, &mut t)?;
        Ok(t)
    };
    let (dirs, files, data) = (table(0x18)?, table(0x38)?, u64le(&h, 0x48));
    let name = |t: &[u8], e: usize, at: usize| -> R<String> {
        let n = u32le(t, e + at - 4) as usize;
        t.get(e + at..e + at + n)
            .map(|b| String::from_utf8_lossy(b).into_owned())
            .ok_or_else(|| "a damaged RomFS".to_string())
    };
    let mut out = Vec::new();
    let mut todo = vec![(0usize, String::new())];
    let mut seen = 0;
    while let Some((d, path)) = todo.pop() {
        seen += 1;
        if seen > 1_000_000 || d + 0x18 > dirs.len() {
            return Err("a damaged RomFS directory table".into());
        }
        let mut c = u32le(&dirs, d + 8);
        while c != u32::MAX {
            let c_ = c as usize;
            todo.push((c_, format!("{}{}/", path, name(&dirs, c_, 0x18)?)));
            c = u32le(&dirs, c_ + 4);
        }
        let mut f = u32le(&dirs, d + 12);
        while f != u32::MAX {
            let f_ = f as usize;
            if f_ + 0x20 > files.len() || out.len() > 1_000_000 {
                return Err("a damaged RomFS file table".into());
            }
            out.push((
                format!("{}{}", path, name(&files, f_, 0x20)?),
                data + u64le(&files, f_ + 8),
                u64le(&files, f_ + 16),
            ));
            f = u32le(&files, f_ + 4);
        }
    }
    Ok(out)
}

fn write_out(s: &dyn Storage, at: u64, size: u64, to: &Path) -> R<()> {
    if let Some(p) = to.parent() {
        fs::create_dir_all(p).map_err(|e| format!("{}: {}", p.display(), e))?;
    }
    let mut w = std::io::BufWriter::with_capacity(1 << 20, File::create(to).map_err(|e| format!("{}: {}", to.display(), e))?);
    let mut buf = vec![0u8; 8 << 20];
    let mut done = 0;
    while done < size {
        let n = (size - done).min(buf.len() as u64) as usize;
        s.read(at + done, &mut buf[..n])?;
        w.write_all(&buf[..n]).map_err(|e| format!("{}: {}", to.display(), e))?;
        done += n as u64;
    }
    w.flush().map_err(|e| format!("{}: {}", to.display(), e))
}

/// the RomFS of a content: the game's, or its update's view of it
fn patched_romfs(base: &Nca, upd: Option<&Nca>, upd_label: &str) -> R<Arc<dyn Storage>> {
    let (bh, bs) = base.section(base.find(0)?, vec![])?;
    let Some(u) = upd else { return Ok(Arc::new(Sub(bs, romfs_level(bh)?))) };
    let whole = (u.title_id() & 0xFFF) == 0x800;
    let p = match u.find(0) {
        Ok(p) => p,
        Err(_) if whole => return Ok(Arc::new(Sub(bs, romfs_level(bh)?))),
        Err(e) => return Err(e),
    };
    let (ph, plain) = u.section(p, vec![])?;
    if ph[4] == 4 {
        let (subs, _) = bktr_entries(&*plain, &ph[0x120..0x140], 0x10)?;
        let mut ex: Vec<(u64, u32)> = subs.iter().map(|e| (u64le(e, 0), u32le(e, 12))).collect();
        ex.push((u64le(ph, 0x100), u32le(ph, 0x140))); // the tables themselves: the section's own counter
        let (_, patch) = u.section(p, ex)?;
        let (rel, end) = bktr_entries(&*patch, &ph[0x100..0x120], 0x14)?;
        let map = rel.iter().map(|e| (u64le(e, 0), u64le(e, 8), u32le(e, 16) != 0)).collect();
        Ok(Arc::new(Sub(Arc::new(Indirect { base: bs, patch, map, end }), romfs_level(ph)?)))
    } else if whole {
        Ok(Arc::new(Sub(plain, romfs_level(ph)?)))
    } else {
        Err(format!("{}: not an update of a game (its RomFS has no BKTR patch)", upd_label))
    }
}

/// a game out of its packages: the ExeFS and the RomFS as the update leaves them
pub struct Game {
    program: Nca,
    romfs: Arc<dyn Storage>,
    files: Vec<(String, u64, u64)>,
}

/// `game` (.xci or .nsp, standalone or merged with its update) and optional `update` (.nsp). say: a line for the log.
/// title_keys: the player's title.keys (--title-keys); without it, a title.keys beside prod.keys or the packages is read.
pub fn open(game: &Path, update: Option<&Path>, keys_file: &Path, title_keys: Option<&Path>, say: &(dyn Fn(String) + Sync)) -> R<Game> {
    let mut keys = Keys::read(keys_file)?;
    keys.read_titles(title_keys, &[keys_file, game, update.unwrap_or(game)])?;
    let (base, embedded_upd) = package_programs(game, &keys)?;
    let (upd, upd_label) = match update {
        Some(u) => {
            let (u_base, u_patch) = package_programs(u, &keys)?;
            let chosen = u_patch.or(u_base).ok_or_else(|| {
                format!("{}: no program in it (an .nsp of a DLC, or not a game?)", u.display())
            })?;
            (Some(chosen), u.display().to_string())
        }
        None => (embedded_upd, game.display().to_string()),
    };
    let base = base.ok_or_else(|| {
        if upd.is_some() {
            format!(
                "{}: this package only contains an update (no base game); pass the base game as --dump and this file as --update",
                game.display()
            )
        } else {
            format!("{}: no program in it (an .nsp of a DLC, or not a game?)", game.display())
        }
    })?;
    if update.is_none() && upd.is_some() {
        say("  merged package: applying embedded update".into());
    }
    let romfs = patched_romfs(&base, upd.as_ref(), &upd_label)?;
    let files = romfs_files(&*romfs)?;
    // the ExeFS: the update's when there is one (an update's program is whole), else the game's
    Ok(Game { program: upd.unwrap_or(base), romfs, files })
}

impl Game {
    /// the size of every file of the RomFS
    pub fn sizes(&self) -> HashMap<String, u64> {
        self.files.iter().map(|(n, _, l)| (n.clone(), *l)).collect()
    }

    /// a (small) file of the RomFS
    pub fn read(&self, name: &str) -> R<Vec<u8>> {
        let (_, o, l) = self.files.iter().find(|f| f.0 == name).ok_or_else(|| format!("{}: not in the package", name))?;
        let mut data = vec![0u8; *l as usize];
        self.romfs.read(*o, &mut data)?;
        Ok(data)
    }

    /// to out/exefs, as an extracted dump has it
    pub fn write_exefs(&self, out: &Path) -> R<()> {
        let i = self.program.find(1)?;
        let (_, s) = self.program.section(i, vec![])?;
        let pfs = u64le(&self.program.header[0x400 + i * 0x200..], 0x40);
        for (n, o, l) in container(&*s, pfs)? {
            write_out(&*s, o, l, &out.join("exefs").join(&n))?;
        }
        Ok(())
    }

    /// to out/romfs, for an update of another kind to be laid over it (about 7.5 GB: `say` tells how far it is)
    pub fn write_romfs(&self, out: &Path, say: &(dyn Fn(String) + Sync)) -> R<()> {
        let total: u64 = self.files.iter().map(|f| f.2).sum();
        say(format!("  unpacking {} RomFS files, {:.1} GB", self.files.len(), total as f64 / 1e9));
        let done = AtomicUsize::new(0);
        self.files.par_iter().try_for_each(|(n, o, l)| -> R<()> {
            write_out(&*self.romfs, *o, *l, &out.join("romfs").join(n))?;
            let d = done.fetch_add(1, Ordering::Relaxed) + 1;
            if d % 40 == 0 {
                say(format!("  {} of {} RomFS files", d, self.files.len()));
            }
            Ok(())
        })
    }
}

/// the pages of the pause menu's Guide, out of `game` and its `update`, to `out`; the number of files, 0 when the packages have none
pub fn guide(game: &Path, update: Option<&Path>, keys_file: &Path, title_keys: Option<&Path>, out: &Path) -> R<usize> {
    let mut keys = Keys::read(keys_file)?;
    keys.read_titles(title_keys, &[keys_file, game, update.unwrap_or(game)])?;
    let mut all = package_contents(game, &keys)?.guides;
    if let Some(u) = update {
        all.extend(package_contents(u, &keys)?.guides);
    }
    let (patches, bases): (Vec<Nca>, Vec<Nca>) = all.into_iter().partition(Nca::is_patch);
    for base in &bases {
        let romfs = patched_romfs(base, None, "")?;
        let own = romfs_files(&*romfs)?;
        if !own.iter().any(|f| f.0.starts_with("html-document/")) {
            continue; // the legal notices
        }
        // a patch of the notices does not read as one of the guide
        let patched = patches.iter().filter_map(|p| {
            let r = patched_romfs(base, Some(p), "the update").ok()?;
            let files = romfs_files(&*r).ok()?;
            files.iter().any(|f| f.0.starts_with("html-document/")).then_some((r, files))
        });
        let (romfs, files) = patched.last().unwrap_or((romfs, own));
        for (n, o, l) in &files {
            write_out(&*romfs, *o, *l, &out.join(n))?;
        }
        return Ok(files.len());
    }
    Ok(0)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// the whole game to out/, as an extracted dump has it
    fn unpack(game: &Path, update: Option<&Path>, keys: &Path, titles: Option<&Path>, out: &Path, say: &(dyn Fn(String) + Sync)) -> R<()> {
        let g = open(game, update, keys, titles, say)?;
        g.write_exefs(out)?;
        g.write_romfs(out, say)
    }

    struct Mem(Vec<u8>);
    impl Storage for Mem {
        fn read(&self, off: u64, buf: &mut [u8]) -> R<()> {
            let o = off as usize;
            buf.copy_from_slice(self.0.get(o..o + buf.len()).ok_or("past the end")?);
            Ok(())
        }
    }

    #[test]
    fn pfs0_and_romfs_tree() {
        // PFS0: two files, "a" (3 bytes) and "bc" (2 bytes)
        let mut p = b"PFS0".to_vec();
        p.extend(2u32.to_le_bytes());
        p.extend(8u32.to_le_bytes());
        p.extend(0u32.to_le_bytes());
        for (off, size, name) in [(0u64, 3u64, 0u32), (3, 2, 2)] {
            p.extend(off.to_le_bytes());
            p.extend(size.to_le_bytes());
            p.extend(name.to_le_bytes());
            p.extend(0u32.to_le_bytes());
        }
        p.extend(b"a\0bc\0\0\0\0xyzuv");
        let v = container(&Mem(p), 0).unwrap();
        assert_eq!(v, vec![("a".into(), 0x10 + 0x30 + 8, 3), ("bc".into(), 0x10 + 0x30 + 8 + 3, 2)]);

        // RomFS: / holds f (4 bytes) and d/, and d/ holds g (2 bytes)
        let entry = |words: &[u32], name: &str| {
            let mut e: Vec<u8> = words.iter().flat_map(|w| w.to_le_bytes()).collect();
            e.extend((name.len() as u32).to_le_bytes());
            e.extend(name.as_bytes());
            while e.len() % 4 != 0 {
                e.push(0);
            }
            e
        };
        let none = u32::MAX;
        let mut dirs = entry(&[0, none, 0x18, 0, 0], ""); // root: child dir at 0x18, child file at 0
        dirs.extend(entry(&[0, none, none, 0x24, 0], "d")); // g follows f, whose name is padded to 4
        let file = |data: u64, size: u64, name: &str| {
            let mut e = [0u32, none].iter().flat_map(|w| w.to_le_bytes()).collect::<Vec<u8>>();
            e.extend(data.to_le_bytes());
            e.extend(size.to_le_bytes());
            e.extend(0u32.to_le_bytes());
            e.extend((name.len() as u32).to_le_bytes());
            e.extend(name.as_bytes());
            while e.len() % 4 != 0 {
                e.push(0);
            }
            e
        };
        let mut files = file(0, 4, "f");
        files.extend(file(4, 2, "g"));
        let (d_at, f_at, data_at) = (0x50u64, 0x50 + dirs.len() as u64, 0x50 + (dirs.len() + files.len()) as u64);
        let mut img = Vec::new();
        for v in [0x50, 0, 0, d_at, dirs.len() as u64, 0, 0, f_at, files.len() as u64, data_at] {
            img.extend((v as u64).to_le_bytes());
        }
        img.extend(&dirs);
        img.extend(&files);
        img.extend(b"ffffgg");
        let mut got = romfs_files(&Mem(img)).unwrap();
        got.sort();
        assert_eq!(got, vec![("d/g".into(), data_at + 4, 2), ("f".into(), data_at, 4)]);
    }

    /// a real package, against an extracted dump of it (diff -r them after):
    /// HL_NX_GAME=<.xci|.nsp> [HL_NX_UPDATE=<.nsp>] HL_NX_KEYS=<prod.keys> [HL_NX_TITLE_KEYS=<title.keys>] HL_NX_OUT=<folder> cargo test --release real_package -- --ignored
    #[test]
    #[ignore]
    fn real_package() {
        let v = |n: &str| std::env::var(n).ok();
        let update = v("HL_NX_UPDATE");
        unpack(
            Path::new(&v("HL_NX_GAME").unwrap()),
            update.as_deref().map(Path::new),
            Path::new(&v("HL_NX_KEYS").unwrap()),
            v("HL_NX_TITLE_KEYS").as_deref().map(Path::new),
            Path::new(&v("HL_NX_OUT").unwrap()),
            &|l| println!("{}", l),
        )
        .unwrap();
    }

    #[test]
    fn xts_round_trip_with_the_big_endian_tweak() {
        // encrypt two sectors by hand (the definition), then decrypt with xts_decrypt
        let key: Vec<u8> = (0..32).collect();
        let plain: Vec<u8> = (0..0x400).map(|i| (i * 7) as u8).collect();
        let (k1, k2) = (aes(&key[..16]), aes(&key[16..]));
        let mut data = plain.clone();
        for (n, sector) in data.chunks_mut(0x200).enumerate() {
            let mut t = GenericArray::clone_from_slice(&(n as u128).to_be_bytes());
            k2.encrypt_block(&mut t);
            for b in sector.chunks_exact_mut(16) {
                b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
                k1.encrypt_block(GenericArray::from_mut_slice(b));
                b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
                let carry = t[15] >> 7;
                for j in (1..16).rev() {
                    t[j] = (t[j] << 1) | (t[j - 1] >> 7);
                }
                t[0] = (t[0] << 1) ^ if carry != 0 { 0x87 } else { 0 };
            }
        }
        xts_decrypt(&key, &mut data, 0x200);
        assert_eq!(data, plain);
    }

    // ---- synthetic NCA3 / PFS0 / BKTR test builders ----
    fn xts_encrypt(key: &[u8], data: &mut [u8], sector_size: usize) {
        let (k1, k2) = (aes(&key[..16]), aes(&key[16..32]));
        for (n, sector) in data.chunks_mut(sector_size).enumerate() {
            let mut t = GenericArray::clone_from_slice(&(n as u128).to_be_bytes());
            k2.encrypt_block(&mut t);
            for b in sector.chunks_exact_mut(16) {
                b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
                k1.encrypt_block(GenericArray::from_mut_slice(b));
                b.iter_mut().zip(t.iter()).for_each(|(x, y)| *x ^= y);
                let carry = t[15] >> 7;
                for j in (1..16).rev() {
                    t[j] = (t[j] << 1) | (t[j - 1] >> 7);
                }
                t[0] = (t[0] << 1) ^ if carry != 0 { 0x87 } else { 0 };
            }
        }
    }

    fn ecb_encrypt(key: &[u8], data: &mut [u8]) {
        let c = aes(key);
        data.chunks_exact_mut(16).for_each(|b| c.encrypt_block(GenericArray::from_mut_slice(b)));
    }

    fn ctr_xor(key: &[u8], nca_off: u64, iv: [u8; 8], ex: &[(u64, u32)], data: &mut [u8]) {
        let cipher = aes(key);
        let mut i = 0;
        for (idx, chunk) in data.chunks_mut(16).enumerate() {
            let at = idx as u64 * 16;
            while i < ex.len() && ex[i].0 <= at {
                i += 1;
            }
            let mut b = [0u8; 16];
            b[..8].copy_from_slice(&iv);
            if i > 0 {
                b[4..8].copy_from_slice(&ex[i - 1].1.to_be_bytes());
            }
            b[8..].copy_from_slice(&((nca_off + at) >> 4).to_be_bytes());
            let mut ks = GenericArray::from(b);
            cipher.encrypt_block(&mut ks);
            for (d, k) in chunk.iter_mut().zip(ks.iter()) {
                *d ^= *k;
            }
        }
    }

    fn build_pfs0(entries: &[(&str, &[u8])]) -> Vec<u8> {
        let mut strtab = Vec::new();
        let mut name_offs = Vec::new();
        for (name, _) in entries {
            name_offs.push(strtab.len() as u32);
            strtab.extend_from_slice(name.as_bytes());
            strtab.push(0);
        }
        while strtab.len() % 16 != 0 {
            strtab.push(0);
        }
        let mut out = Vec::new();
        out.extend_from_slice(b"PFS0");
        out.extend_from_slice(&(entries.len() as u32).to_le_bytes());
        out.extend_from_slice(&(strtab.len() as u32).to_le_bytes());
        out.extend_from_slice(&0u32.to_le_bytes());
        let mut off = 0u64;
        for ((_, data), name_off) in entries.iter().zip(&name_offs) {
            out.extend_from_slice(&off.to_le_bytes());
            out.extend_from_slice(&(data.len() as u64).to_le_bytes());
            out.extend_from_slice(&name_off.to_le_bytes());
            out.extend_from_slice(&0u32.to_le_bytes());
            off += data.len() as u64;
        }
        out.extend_from_slice(&strtab);
        for (_, data) in entries {
            out.extend_from_slice(data);
        }
        out
    }

    fn build_romfs(files: &[(&str, &[u8])]) -> Vec<u8> {
        let mut dirs = Vec::new();
        for w in [0u32, u32::MAX, u32::MAX, if files.is_empty() { u32::MAX } else { 0 }, 0] {
            dirs.extend_from_slice(&w.to_le_bytes());
        }
        dirs.extend_from_slice(&0u32.to_le_bytes()); // root name len = 0
        let mut ftab = Vec::new();
        let mut data = Vec::new();
        let mut f_offsets = Vec::new();
        let mut cur = 0u32;
        for (name, _) in files {
            f_offsets.push(cur);
            let padded = (name.len() + 3) & !3;
            cur += (0x20 + padded) as u32;
        }
        for (idx, (name, body)) in files.iter().enumerate() {
            let sibling = f_offsets.get(idx + 1).copied().unwrap_or(u32::MAX);
            ftab.extend_from_slice(&0u32.to_le_bytes()); // parent
            ftab.extend_from_slice(&sibling.to_le_bytes());
            ftab.extend_from_slice(&(data.len() as u64).to_le_bytes());
            ftab.extend_from_slice(&(body.len() as u64).to_le_bytes());
            ftab.extend_from_slice(&0u32.to_le_bytes()); // hash
            ftab.extend_from_slice(&(name.len() as u32).to_le_bytes());
            ftab.extend_from_slice(name.as_bytes());
            while ftab.len() % 4 != 0 {
                ftab.push(0);
            }
            data.extend_from_slice(body);
        }
        let d_at = 0x50u64;
        let f_at = d_at + dirs.len() as u64;
        let data_at = f_at + ftab.len() as u64;
        let mut img = Vec::new();
        for v in [0x50u64, 0, 0, d_at, dirs.len() as u64, 0, 0, f_at, ftab.len() as u64, data_at] {
            img.extend_from_slice(&v.to_le_bytes());
        }
        img.extend_from_slice(&dirs);
        img.extend_from_slice(&ftab);
        img.extend_from_slice(&data);
        img
    }

    fn build_bktr_table(entries: &[Vec<u8>], total: u64) -> Vec<u8> {
        let mut t = vec![0u8; 0x8000];
        t[4..8].copy_from_slice(&1u32.to_le_bytes()); // 1 bucket
        t[8..16].copy_from_slice(&total.to_le_bytes());
        let bucket = &mut t[0x4000..0x8000];
        bucket[4..8].copy_from_slice(&(entries.len() as u32).to_le_bytes());
        let mut pos = 0x10;
        for e in entries {
            bucket[pos..pos + e.len()].copy_from_slice(e);
            pos += e.len();
        }
        t
    }

    fn build_nca(
        header_key: &[u8; 32],
        kak: &[u8; 16],
        sec_key: &[u8; 16],
        content_type: u8,
        title_id: u64,
        sdk_ver: u32,
        sections: &[(u8, u8, Vec<u8>, Option<([u8; 0x20], [u8; 0x20], u32)>)],
        pad_size: usize,
    ) -> Vec<u8> {
        let mut hdr = vec![0u8; 0xC00];
        hdr[0x200..0x204].copy_from_slice(b"NCA3");
        hdr[0x205] = content_type;
        hdr[0x206] = 1; // rev 0
        hdr[0x210..0x218].copy_from_slice(&title_id.to_le_bytes());
        hdr[0x21C..0x220].copy_from_slice(&sdk_ver.to_le_bytes());
        let mut key_area = [0u8; 0x40];
        key_area[0x20..0x30].copy_from_slice(sec_key);
        ecb_encrypt(kak, &mut key_area);
        hdr[0x300..0x340].copy_from_slice(&key_area);

        let mut body = Vec::new();
        let mut cur_media = 0xC00u32 / 0x200;
        for (idx, (fs_type, crypt_type, raw, bktr)) in sections.iter().enumerate() {
            let mut sec_data = raw.clone();
            let aligned = (sec_data.len() + 0x1FF) & !0x1FF;
            sec_data.resize(aligned.max(0x200), 0);
            let start_media = cur_media;
            let end_media = start_media + (sec_data.len() / 0x200) as u32;
            cur_media = end_media;

            hdr[0x240 + idx * 0x10..0x244 + idx * 0x10].copy_from_slice(&start_media.to_le_bytes());
            hdr[0x244 + idx * 0x10..0x248 + idx * 0x10].copy_from_slice(&end_media.to_le_bytes());

            let sh = &mut hdr[0x400 + idx * 0x200..0x600 + idx * 0x200];
            sh[2] = *fs_type;
            sh[4] = *crypt_type;
            if *fs_type == 0 {
                sh[8..12].copy_from_slice(b"IVFC");
                // romfs_level = 0
            }
            let iv_le = (idx as u64 + 1).to_le_bytes();
            sh[0x140..0x148].copy_from_slice(&iv_le);
            let mut iv = [0u8; 8];
            iv.iter_mut().zip(iv_le.iter().rev()).for_each(|(a, b)| *a = *b);

            if *crypt_type == 3 {
                ctr_xor(sec_key, start_media as u64 * 0x200, iv, &[], &mut sec_data);
            } else if *crypt_type == 4 {
                let (rel_hdr, sub_hdr, sub_ctr) = bktr.as_ref().unwrap();
                sh[0x100..0x120].copy_from_slice(rel_hdr);
                sh[0x120..0x140].copy_from_slice(sub_hdr);
                let rel_off = u64le(rel_hdr, 0);
                let own_ctr = u32le(sh, 0x140);
                // encrypt section with CTR-EX: data uses sub_ctr, BKTR tables from rel_off use own_ctr
                let ex = vec![(0u64, *sub_ctr), (rel_off, own_ctr)];
                ctr_xor(sec_key, start_media as u64 * 0x200, iv, &ex, &mut sec_data);
            }
            body.extend_from_slice(&sec_data);
        }
        let total_size = (0xC00 + body.len()).max(pad_size);
        hdr[0x208..0x210].copy_from_slice(&(total_size as u64).to_le_bytes());
        xts_encrypt(header_key, &mut hdr, 0x200);
        let mut nca = hdr;
        nca.extend_from_slice(&body);
        nca.resize(total_size, 0);
        nca
    }

    fn build_patch_nca(
        header_key: &[u8; 32],
        kak: &[u8; 16],
        sec_key: &[u8; 16],
        title_id: u64,
        sdk_ver: u32,
        main_bytes: &[u8],
        base_romfs_len: u64,
        patched_romfs: &[u8],
        keep_from_base_tail: u64,
        pad_size: usize,
    ) -> Vec<u8> {
        let exefs = build_pfs0(&[("main", main_bytes)]);
        // Put the patched prefix in the patch section, and relocate the tail from base RomFS
        let patch_prefix_len = (patched_romfs.len() as u64 - keep_from_base_tail) as usize;
        let mut romfs_sec = patched_romfs[..patch_prefix_len].to_vec();
        let pad_to = (romfs_sec.len() + 0x1FF) & !0x1FF;
        romfs_sec.resize(pad_to.max(0x200), 0);

        let rel_off = romfs_sec.len() as u64;
        let mut rel_entries = Vec::new();
        let mut e0 = Vec::new();
        e0.extend_from_slice(&0u64.to_le_bytes());
        e0.extend_from_slice(&0u64.to_le_bytes());
        e0.extend_from_slice(&1u32.to_le_bytes()); // from patch
        rel_entries.push(e0);
        if keep_from_base_tail > 0 {
            let mut e1 = Vec::new();
            e1.extend_from_slice(&(patch_prefix_len as u64).to_le_bytes());
            e1.extend_from_slice(&(base_romfs_len - keep_from_base_tail).to_le_bytes());
            e1.extend_from_slice(&0u32.to_le_bytes()); // from base
            rel_entries.push(e1);
        }
        let rel_table = build_bktr_table(&rel_entries, patched_romfs.len() as u64);
        romfs_sec.extend_from_slice(&rel_table);

        let sub_off = romfs_sec.len() as u64;
        let sub_ctr = 7u32;
        let mut sub_e = Vec::new();
        sub_e.extend_from_slice(&0u64.to_le_bytes());
        sub_e.extend_from_slice(&0u32.to_le_bytes());
        sub_e.extend_from_slice(&sub_ctr.to_le_bytes());
        let sub_table = build_bktr_table(&[sub_e], rel_off);
        romfs_sec.extend_from_slice(&sub_table);

        let mut rel_hdr = [0u8; 0x20];
        rel_hdr[0..8].copy_from_slice(&rel_off.to_le_bytes());
        rel_hdr[8..16].copy_from_slice(&(rel_table.len() as u64).to_le_bytes());
        rel_hdr[0x10..0x14].copy_from_slice(b"BKTR");
        let mut sub_hdr = [0u8; 0x20];
        sub_hdr[0..8].copy_from_slice(&sub_off.to_le_bytes());
        sub_hdr[8..16].copy_from_slice(&(sub_table.len() as u64).to_le_bytes());
        sub_hdr[0x10..0x14].copy_from_slice(b"BKTR");

        build_nca(
            header_key,
            kak,
            sec_key,
            0,
            title_id,
            sdk_ver,
            &[
                (1, 3, exefs, None),
                (0, 4, romfs_sec, Some((rel_hdr, sub_hdr, sub_ctr))),
            ],
            pad_size,
        )
    }

    fn build_cnmt_nca(
        header_key: &[u8; 32],
        kak: &[u8; 16],
        sec_key: &[u8; 16],
        title_id: u64,
        version: u32,
        program_nca_id: &[u8; 16],
    ) -> Vec<u8> {
        let mut cnmt = vec![0u8; 0x20 + 0x10 + 0x38];
        cnmt[0..8].copy_from_slice(&title_id.to_le_bytes());
        cnmt[8..12].copy_from_slice(&version.to_le_bytes());
        cnmt[0x0C] = 0x81; // Patch
        cnmt[0x0E..0x10].copy_from_slice(&0x10u16.to_le_bytes()); // ext header size
        cnmt[0x10..0x12].copy_from_slice(&1u16.to_le_bytes()); // 1 content entry
        cnmt[0x30 + 0x20..0x30 + 0x30].copy_from_slice(program_nca_id);
        cnmt[0x30 + 0x36] = 1; // Program
        let pfs = build_pfs0(&[("Patch.cnmt", &cnmt)]);
        build_nca(header_key, kak, sec_key, 1, title_id, 0, &[(1, 3, pfs, None)], 0)
    }

    #[test]
    fn merged_nsp_and_update_selection() {
        let header_key = [0x11u8; 32];
        let kak = [0x22u8; 16];
        let sec_key = [0x33u8; 16];
        let tmp = std::env::temp_dir().join(format!("hlbuild_nx_merged_{}", std::process::id()));
        let _ = fs::remove_dir_all(&tmp);
        fs::create_dir_all(&tmp).unwrap();

        let keys_path = tmp.join("prod.keys");
        fs::write(
            &keys_path,
            format!("header_key = {}\nkey_area_key_application_00 = {}\n", hex(&header_key), hex(&kak)),
        )
        .unwrap();

        let base_romfs = build_romfs(&[("a.txt", b"BASE"), ("b.txt", b"KEEP")]);
        let v140_romfs = build_romfs(&[("a.txt", b"V140"), ("b.txt", b"KEEP")]);
        let v120_romfs = build_romfs(&[("a.txt", b"V120"), ("b.txt", b"KEEP")]);
        // Both base and patched RomFS have identical layout so the last 4 bytes ("KEEP") come from base via BKTR
        let base_exefs = build_pfs0(&[("main", b"base-main")]);
        let base_nca = build_nca(
            &header_key,
            &kak,
            &sec_key,
            0,
            0x0100_DCA0_064A_6000,
            0x0007_0300,
            &[(1, 3, base_exefs, None), (0, 3, base_romfs.clone(), None)],
            0x40000, // larger than update NCAs
        );
        let v140_id = [0xAAu8; 16];
        let v120_id = [0xBBu8; 16];
        let v140_nca = build_patch_nca(
            &header_key,
            &kak,
            &sec_key,
            0x0100_DCA0_064A_6800,
            0x0007_0302,
            b"v140-main",
            base_romfs.len() as u64,
            &v140_romfs,
            4,
            0x18000,
        );
        let v120_nca = build_patch_nca(
            &header_key,
            &kak,
            &sec_key,
            0x0100_DCA0_064A_6800,
            0x0007_0302,
            b"v120-main",
            base_romfs.len() as u64,
            &v120_romfs,
            4,
            0x20000, // deliberately larger than v140_nca to verify CNMT version wins over size
        );
        let cnmt_140 = build_cnmt_nca(&header_key, &kak, &sec_key, 0x0100_DCA0_064A_6800, 327_680, &v140_id);
        let cnmt_120 = build_cnmt_nca(&header_key, &kak, &sec_key, 0x0100_DCA0_064A_6800, 131_072, &v120_id);
        // DLC PublicData NCA (content_type == 5) with non-zero rights and no ticket: must be skipped cleanly
        let mut dlc_hdr = vec![0u8; 0xC00];
        dlc_hdr[0x200..0x204].copy_from_slice(b"NCA3");
        dlc_hdr[0x205] = 5; // PublicData
        dlc_hdr[0x230..0x240].fill(0x5A);
        xts_encrypt(&header_key, &mut dlc_hdr, 0x200);

        // 1. Merged NSP with base + two updates (v1.2.0 & v1.4.0) + CNMTs + DLC NCA
        let v140_name = format!("{}.nca", hex(&v140_id));
        let v120_name = format!("{}.nca", hex(&v120_id));
        let merged_nsp = tmp.join("merged.nsp");
        fs::write(
            &merged_nsp,
            build_pfs0(&[
                ("base.nca", &base_nca),
                (&v120_name, &v120_nca),
                (&v140_name, &v140_nca),
                ("c120.cnmt.nca", &cnmt_120),
                ("c140.cnmt.nca", &cnmt_140),
                ("dlc.nca", &dlc_hdr),
            ]),
        )
        .unwrap();

        let out1 = tmp.join("out_merged");
        let msgs = std::sync::Mutex::new(Vec::new());
        unpack(&merged_nsp, None, &keys_path, None, &out1, &|l| msgs.lock().unwrap().push(l)).unwrap();
        assert_eq!(fs::read(out1.join("exefs/main")).unwrap(), b"v140-main");
        assert_eq!(fs::read(out1.join("romfs/a.txt")).unwrap(), b"V140");
        assert_eq!(fs::read(out1.join("romfs/b.txt")).unwrap(), b"KEEP");
        assert!(msgs.lock().unwrap().iter().any(|m| m.contains("merged package")));

        // 2. Explicit --update overrides the embedded update in a merged NSP
        let explicit_upd = tmp.join("v120.nsp");
        fs::write(&explicit_upd, build_pfs0(&[(&v120_name, &v120_nca)])).unwrap();
        let out2 = tmp.join("out_override");
        unpack(&merged_nsp, Some(&explicit_upd), &keys_path, None, &out2, &|_| {}).unwrap();
        assert_eq!(fs::read(out2.join("exefs/main")).unwrap(), b"v120-main");
        assert_eq!(fs::read(out2.join("romfs/a.txt")).unwrap(), b"V120");
        assert_eq!(fs::read(out2.join("romfs/b.txt")).unwrap(), b"KEEP");

        // 3. Update-only NSP passed as --dump produces a clear error
        let err = unpack(&explicit_upd, None, &keys_path, None, &tmp.join("out_bad"), &|_| {}).unwrap_err();
        assert!(err.contains("only contains an update"), "unexpected error: {}", err);

        // 4. Base NSP passed as --update is still rejected
        let base_only = tmp.join("base.nsp");
        fs::write(&base_only, build_pfs0(&[("base.nca", &base_nca)])).unwrap();
        let err = unpack(&base_only, Some(&base_only), &keys_path, None, &tmp.join("out_bad2"), &|_| {}).unwrap_err();
        assert!(err.contains("not an update of a game"), "unexpected error: {}", err);

        let _ = fs::remove_dir_all(&tmp);
    }

    #[test]
    fn title_keys_for_a_personalised_or_missing_ticket() {
        let (header_key, kak, sec_key, kek) = ([0x11u8; 32], [0x22u8; 16], [0x33u8; 16], [0x44u8; 16]);
        let rid = [0xC3u8; 16];
        let tmp = std::env::temp_dir().join(format!("hlbuild_nx_title_keys_{}", std::process::id()));
        let _ = fs::remove_dir_all(&tmp);
        for d in ["keys", "pkg", "picked"] {
            fs::create_dir_all(tmp.join(d)).unwrap();
        }
        let prod = tmp.join("keys").join("prod.keys");
        fs::write(&prod, format!("header_key = {}\ntitlekek_00 = {}\n", hex(&header_key), hex(&kek))).unwrap();
        // a base NCA with a rights ID: its section key comes from a ticket or title.keys, not the key area
        let mut nca = build_nca(
            &header_key,
            &kak,
            &sec_key,
            0,
            0x0100_DCA0_064A_6000,
            0x0007_0300,
            &[
                (1, 3, build_pfs0(&[("main", b"tk-main")]), None),
                (0, 3, build_romfs(&[("a.txt", b"TK")]), None),
            ],
            0,
        );
        xts_decrypt(&header_key, &mut nca[..0xC00], 0x200);
        nca[0x230..0x240].copy_from_slice(&rid);
        xts_encrypt(&header_key, &mut nca[..0xC00], 0x200);
        let mut enc_key = sec_key;
        ecb_encrypt(&kek, &mut enc_key);
        // RSA-2048 ticket (body at 0x140), personalised
        let mut tik = vec![0u8; 0x2C0];
        tik[0..4].copy_from_slice(&0x10004u32.to_le_bytes());
        tik[0x180..0x190].copy_from_slice(&enc_key);
        tik[0x281] = 1;
        let tik_name = format!("{}.tik", hex(&rid));
        let personal = tmp.join("pkg").join("personal.nsp");
        fs::write(&personal, build_pfs0(&[("base.nca", &nca), (&tik_name, &tik)])).unwrap();
        let no_ticket = tmp.join("pkg").join("no_ticket.nsp");
        fs::write(&no_ticket, build_pfs0(&[("base.nca", &nca)])).unwrap();
        let line = |k: &[u8; 16]| format!("{} = {}\n", hex(&rid).to_uppercase(), hex(k));
        let picked = tmp.join("picked").join("my title.keys");
        fs::write(&picked, line(&enc_key)).unwrap();
        let run = |pkg: &Path, tk: Option<&Path>, out: &str| unpack(pkg, None, &prod, tk, &tmp.join(out), &|_| {});

        // no title.keys anywhere: an error that names the option
        assert!(run(&personal, None, "o1").unwrap_err().contains("--title-keys"));
        assert!(run(&no_ticket, None, "o2").unwrap_err().contains("--title-keys"));
        // the file given
        run(&personal, Some(&picked), "o3").unwrap();
        assert_eq!(fs::read(tmp.join("o3/exefs/main")).unwrap(), b"tk-main");
        assert_eq!(fs::read(tmp.join("o3/romfs/a.txt")).unwrap(), b"TK");
        run(&no_ticket, Some(&picked), "o4").unwrap();
        assert_eq!(fs::read(tmp.join("o4/exefs/main")).unwrap(), b"tk-main");
        // one beside prod.keys, when none is given
        fs::write(tmp.join("keys").join("title.keys"), line(&enc_key)).unwrap();
        run(&personal, None, "o5").unwrap();
        assert_eq!(fs::read(tmp.join("o5/romfs/a.txt")).unwrap(), b"TK");
        // the file given wins: a wrong key beside prod.keys is not read then
        fs::write(tmp.join("keys").join("title.keys"), line(&[0x99; 16])).unwrap();
        run(&personal, Some(&picked), "o6").unwrap();
        assert_eq!(fs::read(tmp.join("o6/exefs/main")).unwrap(), b"tk-main");
        // a --title-keys file that is not there
        assert!(run(&personal, Some(&tmp.join("missing.keys")), "o7").unwrap_err().starts_with("--title-keys "));

        let _ = fs::remove_dir_all(&tmp);
    }
}
