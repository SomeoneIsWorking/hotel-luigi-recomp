//! The game this checkout builds: what hlbuild knows about one game only. The dump it accepts, the addresses the lifter
//! patches or sends to host functions (../runtime/game_shim_eh.c), and the runtime sources only this game needs.
//! tools/hlbuild/src/main.rs includes this file as `crate::game`.
//!
//! Luigi's Mansion 3.

use crate::lifter::Image;
use crate::util::{u16_at, u32_at, u64_at};

/// the folder under games/
pub const NAME: &str = "lm3";

/// this game's own runtime sources (../runtime), built into the host runtime after the shared ones
pub const RUNTIME_SOURCES: &[&str] = &["lm3_imports.c", "prompts.c", "port_pages.c", "xbox_art.c", "webdoc.c", "guide.c", "port_screens.c", "debug_menu.c", "presence.c"];

/// data the game library exports to the runtime besides the tables every game has (../runtime/game_shim_eh.c)
pub const EXPORTS: &[&str] = &[
    "game_fsr_w",
    "game_fsr_h",
    "game_fsr_phases",
    "game_mv_pairs",
    "game_xbox_pad",
    "game_rs_sx",
    "game_rs_sy",
    "game_cam_ring",
    "game_cam_seq",
    "game_hide_hud",
    "game_hud_obj",
    "game_port_pages",
    "game_hints",
    "game_hints_turn",
    "game_ss_timer_off",
    "game_ss_traps_off",
];

// ---- the one version this port handles
pub const VERSION: &str = "Luigi's Mansion 3 version 1.4.0, the latest update (0100DCA0064A6000), the build with main build ID 79e5950ffa85acf6 (nnSdk 7.3.2)";
/// the dump's exefs files: name, size, sha256, NSO build id. The first is main
pub const EXEFS: &[(&str, u64, &str, Option<&str>)] = &[
    ("main", 11830677, "0689854bc8af51316daaa1978a8aceecd45bb2ba19a4c39496739201946c6283", Some("79e5950ffa85acf63e28c9aec051eac27d6f7f8d")),
    ("sdk", 5310646, "754cf4b581d749fbe3d457cf66497b141ef994cf592d247919d64a37dcc30d27", Some("fcf93a41b08c5193a1410d262602dc621617c56f")),
    // multimedia.nss (nn::movie): main imports from it
    ("subsdk1", 3558582, "1778b9934561f24cbdae72314add6236645b906a411787f58f7cc328c7648c55", Some("95501e203c3f39918fcc7c25fee7cc84fe494a92")),
    ("rtld", 7435, "4e77d3fb96ed4808d4ede7a8680cdfdbdaf3a85b99f5971ad43cd1bbf5179986", Some("0b30bee8500b0002a171757e16f1e754ba0216a5")),
    ("main.npdm", 1508, "605570894f4d4d9c0491262d14cf91776cb4c0b1ce01b457aa1131f7b04cf1b9", None),
];
/// the files of EXEFS a dump must have
pub const REQUIRED: &[&str] = &["main", "sdk", "subsdk1", "main.npdm"];
/// a few RomFS files checked one by one: path, size, sha256
pub const ROMFS_FILES: &[(&str, u64, &str)] = &[
    ("init.dict", 3203, "d579362a9e6f4fb082f710cbc55c742660507a712af21975fcd07702120c2255"),
    ("flow.data", 7888, "ffe44cd87beb4977bd5423bdd1c449003036c9efbcbb3f917cfb1fc9a39f48bc"),
];
/// the whole RomFS: file count, bytes, sha256 of its manifest (the verify step prints the one it found)
pub const ROMFS_MANIFEST: (usize, u64, &str) = (239, 7551759103, "6852c4dee25d50d2ac582aceed3afda64f038696858965956cb72fe70b98a155");

/// the module path at the start of main's rodata (the second PT_LOAD) names the project
pub fn is_game(img: &[u8]) -> bool {
    let phoff = u64_at(img, 0x20) as usize;
    let ro = (0..u16_at(img, 0x38) as usize).map(|i| phoff + i * 0x38).filter(|&p| u32_at(img, p) == 1).nth(1);
    let Some(p) = ro else { return false };
    let off = u64_at(img, p + 8) as usize;
    let len = (u32_at(img, off + 4) as usize).min(0x200);
    img.get(off + 8..off + 8 + len).map_or(false, |s| s.ends_with(b"\\NeoPlumNX64_dist.nss"))
}

/// game functions whose direct calls (BL) go to a host function instead: (address, name) calls h_<name>(Ctx *c)
pub const HOST_OVERRIDES: &[(i64, &str)] = &[
    // the screen's width / height as a float (reached through a pointer only): graphics.ini aspect_ratio
    (0x7100067be0, "aspect"),
    // FrameTimer::Update (reached through a pointer only): at 60 fps and above the time a hitch takes is still stepped
    (0x710079f320, "frame_timer"),
    // Archive::Unload (reached through vtable 0x7101692190+0x18 only): drain deferred entity deletions before a synchronous unload frees their assets
    (0x710001e6f0, "archive_unload"),
    // TAA Halton(2,3) NDC jitter (0x442a40, called by camera projection 0x67b454 and TemporalAAResolve 0x443998):
    // scale by the active upscaler render size/phase count when upscaling is on, or divide by live scene render scale (#94)
    (0x7100442a40, "taa_jitter"),
    // RenderCamera::Update (f_710067b130): publish the main 3D scene camera's matrices to game_cam_ring for upscaling and frame generation
    (0x710067b130, "cam_update"),
    // the HUD's two "which state now" functions (reached through pointers only): graphics.ini hud = off sends story play
    // to the state the game itself uses before the save's mbHUDUnlocked is set (#118)
    (0x71000cf8f0, "hud_state_a"),
    (0x71000cf9d0, "hud_state_b"),
    // a part of a 2D scene (menus, HUD) takes its key: Settings > Controls' lines go to an Xbox pad's buttons
    (0x71007f8fb0, "ui_key"),
    // the port's pages in the game's Settings (../runtime/settings_pages.c): the page's states and the list's
    (0x71000a4a20, "page_enter"),
    (0x71000a49d0, "page_closed"),
    (0x71000a4be0, "page_run"),
    (0x71000a4ef0, "page_move"),
    (0x71000a5160, "page_event"),
    (0x71000a5480, "page_refresh"),
    (0x71001629e0, "list_open"),
    (0x7100161630, "list_run_opening"),
    (0x7100161820, "list_run_open"),
    (0x7100161f50, "list_run_away_a"),
    (0x7100162150, "list_run_away_b"),
    (0x71001623d0, "list_run_closing"),
    (0x7100161ab0, "list_move"),
    (0x7100161be0, "list_event"),
    (0x7100163870, "list_stands_a"),
    (0x7100163e60, "list_two_a"),
    (0x7100164b90, "list_stands_b"),
    (0x71001651c0, "list_two_b"),
    (0x71001660a0, "list_stands_c"),
    (0x7100166a00, "list_two_c"),
    (0x7100167850, "list_stands_d"),
    (0x7100167de0, "list_two_d"),
    // the co-op dialog asks for a second controller itself (../runtime/coop_dialog.c): its opening, its frames, a press
    (0x71000a38a0, "coop_open"),
    (0x71000a19c0, "dialog_run"),
    (0x71000a1df0, "dialog_event"),
    // the reading of a language's text table (reached through a pointer only): ../runtime/pc_texts.h
    (0x7100802250, "text_table"),
    // the ScareScraper floor manager's per-frame update (one direct call, from 0x710073cd28): graphics.ini
    // scarescraper_timer = off gives back what its countdown takes, so the floor clock stands still (#188)
    (0x71006a6f90, "tt_update"),
    // scarescraper_traps = off: with one player on this PC, ScareScraper traps let go at once (#188)
    (0x71003a65d0, "trap_release_secs"),
    (0x7100207920, "mimic_spit"),
    // the job system's "try to run one job" (0x71007a4354, 0x71007a9184, 0x71007a963c, 0x71007a9d0c): a try that ran
    // nothing but says "try again now" is a poll, and back-to-back polls go through the idle backoff
    (0x71007a91e0, "job_try"),
    // not a function: the target of the bl patched in at 0x71007a9d4c (JobGroup wait's last spin), see patches()
    (0x71007a9d50, "group_wait"),
];

/// instruction patches of main, checked against the words the binary has (im.patches), and its frame counters
pub fn patches(im: &mut Image) -> Result<(), String> {
    if !im.game {
        return Ok(());
    }
    const PATCHES: &[(i64, u32, u32, &str)] = &[
        // dynamic resolution scaling: skip the per-frame scale update in f_710045d420 so the scale float at
        // 0x71017cec88 stays at its initial 1.0 (b.hi 0x710045df58 -> b 0x710045df58)
        (0x710045daac, 0x54002568, 0x1400012b, "dynamic resolution branch"),
        // JobGroup wait f_71007a9b90: once every job of the group is taken it spins with no yield until the last one
        // finishes (add x8, x19, #8; ldar w8, [x8]; cbnz w8, 0x71007a9d4c), a whole host core while other workers run
        // them. The add becomes a bl whose target is only a key for HOST_OVERRIDES (h_group_wait waits for the same
        // word with os_threads.c's idle backoff) and the load and branch become nops (Linux high CPU temps)
        (0x71007a9d4c, 0x91002268, 0x94000001, "job group wait spin: bl h_group_wait"),
        (0x71007a9d50, 0x88dffd08, 0xd503201f, "job group wait spin: nop"),
        (0x71007a9d54, 0x35ffffc8, 0xd503201f, "job group wait spin: nop"),
    ];
    for &(addr, want, repl, desc) in PATCHES {
        let got = (addr >= im.base && addr + 4 <= im.text_end()).then(|| im.raw_word(addr));
        if got != Some(want) {
            return Err(format!(
                "main: patch {} at {:#x}: expected {:08x}, got {}",
                desc,
                addr,
                want,
                got.map_or_else(|| "out of range".to_string(), |w| format!("{:08x}", w))
            ));
        }
        im.patches.insert(addr, repl);
    }
    im.fps_counters = counters();
    Ok(())
}

/// ../lifter/fps_counters.txt: the store address of every site of main whose add counts the game time due
pub fn counters() -> std::collections::HashSet<i64> {
    include_str!("../lifter/fps_counters.txt")
        .lines()
        .filter_map(|l| l.split_whitespace().next())
        .filter(|w| !w.starts_with('#'))
        .map(|w| i64::from_str_radix(w, 16).expect("fps_counters.txt: a hex store address"))
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::{HashMap, HashSet};

    fn fake_image(game: bool, word_at_drs: u32) -> Image {
        let base = 0x7100000000i64;
        let off = (0x710045daac - base) as usize;
        let spin = (0x71007a9d54 - base) as usize;
        let mut img = vec![0u8; 0x1000 + spin + 4];
        img[0x1000 + off..0x1000 + off + 4].copy_from_slice(&word_at_drs.to_le_bytes());
        for (i, w) in [0x91002268u32, 0x88dffd08, 0x35ffffc8].iter().enumerate() {
            img[0x1000 + spin - 8 + 4 * i..0x1000 + spin - 4 + 4 * i].copy_from_slice(&w.to_le_bytes());
        }
        Image {
            img,
            base,
            file_off: 0x1000,
            text_size: (spin + 4) as i64,
            orig_text_size: (spin + 4) as i64,
            rela: 0,
            relasz: 0,
            jmprel: 0,
            pltrelsz: 0,
            symtab: 0,
            strtab: 0,
            patches: HashMap::new(),
            fps_counters: HashSet::new(),
            game,
        }
    }

    #[test]
    fn drs_patch_applies_and_lifts_to_unconditional_branch() {
        let (orig, _) = crate::lifter::lift_word(0x54002568, 0x710045daac, 0x710045d420, 0x7100460000);
        assert_eq!(orig, "if (cond(c, 8)) goto L_710045df58;");
        let (patched, _) = crate::lifter::lift_word(0x1400012b, 0x710045daac, 0x710045d420, 0x7100460000);
        assert_eq!(patched, "goto L_710045df58;");

        let mut im = fake_image(true, 0x54002568);
        patches(&mut im).unwrap();
        assert_eq!(im.patches.get(&0x710045daac), Some(&0x1400012b));
        assert_eq!(im.patches.get(&0x71007a9d4c), Some(&0x94000001));
        let (bl, _) = crate::lifter::lift_word(0x94000001, 0x71007a9d4c, 0x71007a9b90, 0x71007a9f80);
        assert!(bl.contains("f_71007a9d50(c);"), "{}", bl);       // FullEnv turns this target into h_group_wait

        let mut bad = fake_image(true, 0xd503201f);
        assert!(patches(&mut bad).is_err());

        let mut other = fake_image(false, 0xd503201f);
        patches(&mut other).unwrap();
        assert!(other.patches.is_empty());
    }
}
