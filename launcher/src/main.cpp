// The launcher (see app.h). hotel-luigi-game [--play] [--returned <exit code>]: --play starts the game at once and
// ends when it does (a Steam shortcut, Playnite, a desktop entry), unless an update is out (when check_updates is on)
// or the game needs a build;
// --returned is how the launcher starts itself again after the game ended in its window (game_host.cpp).
// hotel-luigi-game --prepare --dump=<folder>: the build alone, with no window (RecompLauncher's setup step, prepare_build).
// --data <folder> (or HL_DATA): everything the game writes goes there instead of this folder (config.h, Paths).
#include "app.h"
#include "platform.h"
#include <cstdio>
#include <cstring>

namespace {

constexpr const char* HELP = APP_NAME " " HL_VERSION R"(
  (nothing)               the launcher
  --play                  start the game at once
  --prepare --dump=<file or folder> [--update=<file>] [--keys=<file>] [--title-keys=<file>]
                          build the game from your own copy, with no window
  --data <folder>         keep the build, the settings and the saves in this folder
  --help                  this text
)";

} // namespace

int main(int argc, char** argv)
{
	std::vector<char*> args;                     // without --data, which is passed on as HL_DATA
	for (int i = 0; i < argc; i++)
		if (!std::strcmp(argv[i], "--data") && i + 1 < argc)
			set_env("HL_DATA", argv[++i], true);
		else if (!std::strncmp(argv[i], "--data=", 7))
			set_env("HL_DATA", argv[i] + 7, true);
		else if (!std::strcmp(argv[i], "+connect_lobby") && i + 1 < argc)
			set_env("HL_JOIN_LOBBY", argv[++i], true);
		else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h"))
			return std::fputs(HELP, stdout) < 0;
		else
			args.push_back(argv[i]);
	const int n = int(args.size());
	args.push_back(nullptr);
	if (n > 1 && !std::strcmp(args[1], "--prepare"))
		return prepare_build(args[0], std::vector<std::string>(args.begin() + 2, args.end() - 1));
	App app;
	if (!app.init(n, args.data()))
		return 1;
	return app.run();
}
