// The files the launcher reads and writes: where things are, config/graphics.ini, config/mods.ini, the mods list and
// build/setup_state.json. Everything here is synchronous and small.
#pragma once
#include <string>
#include <vector>

struct Paths {
	std::string repo;          // the checkout: the launcher lives in <repo>/build
	std::string bin;           // <repo>/build: the programs a release ships (this launcher, hlbuild, SDL3)
	// everything the game writes (the build, targets/, config/, mods/, and so saves, caches and logs): HL_DATA (or
	// --data); else <repo>, or the user's data folder when <repo> is read-only (a mounted AppImage)
	std::string data;
	bool fixed = false;        // <repo> cannot be written to (a mounted AppImage or a read-only install)
	std::string appimage;      // this AppImage file on disk when started from one (Linux), else empty
	std::string build, ui, config, mods, run;
	std::string self;          // this program
	static Paths find(const char* argv0);
};

// One key of an ini file; set() keeps every other line, comments included, as the runtime's own writer does.
std::string ini_get(const std::string& file, const std::string& section, const std::string& key, const std::string& def);
bool ini_set(const std::string& file, const std::string& section, const std::string& key, const std::string& value);

// build/setup_state.json, as the build (hlbuild setup) leaves it
struct SetupState {
	std::string dump;                  // the dump folder (or game package) an earlier run used
	std::string update, keys;          // with a package: its update's .nsp and the prod.keys
	std::string mods_dir;              // a mods folder given with --mods (else <repo>/mods)
	std::vector<std::string> done;     // finished steps
	bool has(const std::string& step) const;
	static SetupState read(const std::string& build_dir);
};

// The file or folder of the player's that the game is read from (targets/romfs/source.txt, runtime/rom_source.h) and that is
// not there any more, or empty.
std::string missing_game_file(const Paths& paths);

struct ModEntry {
	std::string key, label, note;
	bool on = true;
	bool code = true;                   // patches code (a change rebuilds); false: data files only, read at start
	bool data = false;                  // also holds data files (romfs)
};
// hlbuild mods-tree: the mods the build would use. error: what went wrong, or empty.
std::vector<ModEntry> list_mods(const Paths& paths, const std::string& mods_dir, std::string& error);

bool file_exists(const std::string& path);
bool writable(const std::string& dir);
// where a program keeps its files for this user: ~/.local/share/<PRODUCT_ID>, %LOCALAPPDATA%/<PRODUCT_ID>, ... (runtime/product.h)
std::string user_data_dir();
// The build tool and the arguments before a command's own: hlbuild (tools/hlbuild; the release ships it in build/).
// Empty in a checkout where it was never built: NO_BUILD_TOOL is what to tell the player. command: "setup", "mods-tree"...
std::vector<std::string> build_command(const std::string& repo, const std::string& command);
#define NO_BUILD_TOOL "The build tool is not built. In this folder, run: cargo build --release --manifest-path tools/hlbuild/Cargo.toml"
std::string run_capture(const std::vector<std::string>& argv, const std::string& cwd, int* exit_code);
