// Updates a release in place from the latest GitHub release: checked at start, installed when the player asks. The
// archive (or AppImage on Linux) is downloaded with the system's curl and checked against the SHA-256 digest GitHub
// lists for it (hlbuild sha256). An archive is unpacked with the system's tar (Windows 10 and 11 ship curl and tar)
// and its files moved over this folder's, keeping config/ (replaced files go to build/update and are deleted at the
// next start); a writable AppImage replaces itself atomically in place and re-execs. The build then redoes the steps
// the new sources feed (tools/hlbuild/src/setup.rs REDO_ON_UPDATE).
#pragma once
#include "config.h"
#include <string>

namespace update {

enum class State { none, checking, available, working, failed, done };   // checking: check() has not heard from GitHub yet

// whether config/launcher.ini allows update checks (default on)
bool enabled(const Paths& paths);
// in the background (State::checking until GitHub answers, at most 20 s); only in a release build (HL_VERSION vX.Y.Z)
void check(const Paths& paths);
// clears a pending or found update when the player turns checks off (leaves an active or finished install alone)
void cancel();
// downloads and installs the release check() found, in the background
void start(const Paths& paths);
// where it is: the release's tag, and a line for the screen
State state(std::string& tag, std::string& message);
// starts this program again (the new one); on Windows it waits for it, so whatever started this launcher sees it run on
void restart(const Paths& paths);

}
