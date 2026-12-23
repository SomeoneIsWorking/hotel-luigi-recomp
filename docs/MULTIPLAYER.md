# Online & LAN Multiplayer

Hotel-Luigi bridges *Luigi's Mansion 3*'s built-in **ScareScraper Local Wireless** netcode (`nn::ldn` + Nintendo PIA over UDP `nn::socket`) onto **Steamworks** (Steam Lobbies + Valve Steam Datagram Relay) and **LAN / localhost UDP**.

---

## ScareScraper Online Multiplayer (Implemented)

### How it works

On Nintendo Switch, ScareScraper Local Wireless supports up to **4 consoles (8 players)** over an ad-hoc virtual LAN (`nn::ldn`) carrying PIA UDP datagrams (`nn::socket`). Hotel-Luigi implements this layer natively in the runtime:

- **Steamworks transport (`runtime/steam_flat.h`, `runtime/mp_net.c`):**
  - Dynamically loads `libsteam_api.so` (Linux), `steam_api64.dll` (Windows), or `libsteam_api.dylib` (macOS) at runtime via the flat C API (`SteamAPI_ManualDispatch_*`) — no proprietary Steamworks binaries or headers are bundled in this GPL-3.0 repository.
  - Defaults to Steam AppID **480 (Spacewar)**, configurable via `steam_appid` in `config/graphics.ini` or `HL_STEAM_APPID`.
  - Uses `ISteamMatchmaking` lobbies filtered by `hl_game = lm3_140` (so Hotel-Luigi rooms never mix with other Spacewar lobbies) and stores a compact Base64 snapshot of `nn::ldn::NetworkInfo` + `AdvertiseData` in lobby metadata.
  - Routes `nn::ldn` control packets (join handshake, passphrase validation, `NodeInfo` table updates, `AdvertiseData` sync, reject/kick, heartbeats) on `ISteamNetworkingMessages` channel 0 (reliable) and PIA virtual-LAN UDP packets (`10.114.0.0/16`) on channel 1 (unreliable, no-Nagle) over Valve's SDR relay — **no port forwarding required**.
  - Supports Steam Rich Presence (`+connect_lobby`), native Steam Friends **Invite Friends** overlay, **Join Game** requests (`GameLobbyJoinRequested_t`), shareable `HL-XXXXXXXX` lobby codes, and automatically uses your Steam display name (`ISteamFriends::GetPersonaName`) as your in-game username (`HL_NICKNAME` still overrides it).
- **LAN / Localhost transport (`multiplayer = lan`):**
  - Discovers hosts via UDP broadcast (`255.255.255.255:<lan_port>`, default `39876`) and localhost port range (`127.0.0.1:39876..39883`) so multiple instances on the same PC or local network find each other automatically.
  - Supports direct IP connections (`lan_host = ip[:port]`, or `HL_LAN_HOST`) for VPNs such as Tailscale or ZeroTier.
- **Offline fallback (`multiplayer = off`, or Steam unavailable):**
  - Keeps solo offline `nn::ldn` (`127.0.0.1`, `Scan` returns 0 rooms) so the game always boots and plays cleanly even without Steam.

### Setup (Steam)

1. Have the Steam desktop client running and logged in (launching Hotel-Luigi directly or as a Non-Steam Game both work).
2. Hotel-Luigi **automatically discovers** Valve's 64-bit Steamworks library (`steam_api64.dll` / `libsteam_api.so` / `libsteam_api.dylib`, SDK 1.50+) from your local Steam library folders (`libraryfolders.vdf` -> `steamapps/common`) and caches the path for fast startup.
   - If you have no 64-bit Steam games installed yet, you can either install Spacewar (`steam://install/480`) or drop `steam_api64.dll` / `libsteam_api.so` / `libsteam_api.dylib` manually into your main Hotel-Luigi folder (beside `hotel-luigi-game.exe` / `hotel-luigi-game`, or inside `build/`, or set `HL_STEAM_API=/path/to/lib`).
3. Ensure `multiplayer = steam` in `config/graphics.ini` (the default; the pause menu's **Settings → PC Settings → ScareScraper** changes it while the game runs).
   - Steamworks initializes lazily when you enter **ScareScraper → Local Wireless**, join with a room code in the settings, or launch with a Steam invite (`+connect_lobby` / `HL_JOIN_LOBBY`), so Steam does not attach during normal Story Mode play.
   - **Windows controllers & Steam Input:** Once Steam attaches on AppID `480` (Spacewar), Valve's Spacewar Steam Input profile can intercept Xbox or other controllers on Windows. If your controller stops responding in ScareScraper while `multiplayer = steam` is active, open **Spacewar → Properties → Controller** in Steam (run `steam://install/480` if Spacewar is not in your library) and set **Override for Spacewar** to **Disable Steam Input**.

### Hosting and Joining ScareScraper

- **Host:**
  1. In-game, open **ScareScraper → Local Wireless → Create Room** (works with 1 or 2 local players on your PC).
  2. Hotel-Luigi automatically creates a Steam lobby (respecting `steam_lobby_privacy = friends | public | private`).
  3. With `steam_lobby_privacy = private` the room's `HL-...` code is copied to the clipboard as soon as the room exists. **Settings → PC Settings → ScareScraper** shows and copies the code of any room, and invites Steam friends.
- **Join:**
  - **Via Steam Invite / Join Game:** Accept a friend's Steam invite or right-click **Join Game** on their profile (works both while the game is running and when launching via `+connect_lobby`), then open **ScareScraper → Local Wireless → Join Room** — the invited room appears at the top of the list.
  - **Via Lobby Code:** Copy the host's `HL-...` code (or `steam://joinlobby/...` URL), choose **Join with a Code** in **Settings → PC Settings → ScareScraper**, then open **ScareScraper → Local Wireless → Join Room**.
  - **Via Public Browse / LAN:** Open **ScareScraper → Local Wireless → Join Room** directly; `nn::ldn::Scan` lists public Steam lobbies or LAN hosts.

### Configuration (`config/graphics.ini` and Environment Variables)

| Key | Default | Env Override | Description |
|---|---|---|---|
| `multiplayer` | `steam` | `HL_MULTIPLAYER` | `steam`, `lan`, or `off` (applies live) |
| `steam_lobby_privacy` | `friends` | — | `friends`, `public`, or `private` (applies live) |
| `steam_appid` | `480` | `HL_STEAM_APPID` | Steam AppID (`480` = Spacewar; applies at next start) |
| `lan_port` | `39876` | `HL_LAN_PORT` | Base UDP port for LAN discovery & transport |
| `lan_host` | *(empty)* | `HL_LAN_HOST` | Optional direct LAN host (`ip` or `ip:port`) |
| — | — | `HL_STEAM_API` | Explicit path to `libsteam_api.so` / `steam_api64.dll` |
| — | — | `HL_JOIN_LOBBY` | Pre-queue a Steam lobby code / ID at startup |

### Automated Verification

Run the standalone unit and 2-process end-to-end LAN LDN + virtual UDP test (no game dump required):

```sh
clang -O2 -Wall -Wextra -Werror -D_GNU_SOURCE -DMP_NET_STANDALONE -D'__declspec(x)=' \
  -Iruntime/posix -Iruntime tests/mp_net_test.c runtime/mp_net.c runtime/plat_posix.c \
  -lpthread -ldl -o /tmp/mp_net_test && /tmp/mp_net_test
```

---

## Story Co-op & ScreamPark Online Plan (Roadmap)

Unlike ScareScraper, *Luigi's Mansion 3*'s **Story Co-op** (Luigi + Gooigi, 2P) and **ScreamPark** (2–8P) contain **no built-in netcode** in the Switch binary: both modes render a single shared screen and read local controllers through `nn::hid::GetNpadState` (`runtime/nnhid.c`) after `ShowControllerSupport`.

Because `mp_net` now provides Steam Lobbies, invites, and Valve SDR peer messaging, online support for Story Co-op and ScreamPark splits cleanly into two tiers:

### Tier 1: Seamless Remote Co-op (Shared-Screen Stream + Virtual Steam Pads)

Best fit for **ScreamPark (2–8P)** and **drop-in Story Co-op (2P)** with zero gameplay desync risk:

1. **Virtual Remote Npad Injection (`runtime/nnhid.c` + `runtime/mp_net.c`):**
   - Add a `MP_STEAM_CH_HID` (channel 2) unreliable-no-nagle stream carrying compact 40-byte `NpadFullKeyState` + gyro/accel snapshots at the host's frame rate (~60–120 Hz) plus rumble feedback back to the client.
   - Register each joined Steam lobby peer as a virtual controller slot in `nnhid.c` so `ShowControllerSupport` (Story Co-op 2P and ScreamPark 2–8P) immediately sees remote players as connected pads.
2. **Low-Latency Frame & Audio Stream (reusing linked FFmpeg + Steam SDR):**
   - Host captures the finished Vulkan swapchain frame (`runtime/nvn_vk.c` post-present hook) and the SDL mixed audio buffer (`runtime/nnaudio.c`), encodes low-latency H.264/HEVC via FFmpeg (`libavcodec`, already linked by the runtime; hardware NVENC/VAAPI/VideoToolbox with `ultrafast` software fallback), and streams frames to lobby peers over `ISteamNetworkingSockets`.
   - Client instances in "Join Story / ScreamPark" mode display the decoded video/audio stream in the Hotel-Luigi window and forward their local pad/keyboard input on `MP_STEAM_CH_HID`.
   - *(Note: Steam Remote Play Together also works out-of-the-box today when Hotel-Luigi is launched via Steam with `--play`.)*

### Tier 2: True Dual-Instance Seamless Story Co-op (Independent Native Rendering)

Long-term goal for **2-PC Story Co-op** where both PCs run the full simulation natively (zero video compression, independent aspect ratios/resolutions/HUDs, and optional independent camera):

1. **Phase A — Actor & Input Replication (`games/lm3/runtime/`):**
   - Reverse-engineer the Story Mode Luigi and Gooigi actor tables from `main.elf` (similar to the ScareScraper manager hooks already in `games/lm3/runtime/game_shim_eh.c`).
   - Run Host as authoritative simulation: Client forwards Player 2's `NpadFullKeyState` to Host; Host streams authoritative Luigi/Gooigi transforms, velocities, animation IDs, Poltergust states, and current floor/room ID back to Client over `mp_net`.
2. **Phase B — World, Ghost & Puzzle Sync:**
   - Replicate ghost spawns, HP, stun/slam/capture states, door/elevator transitions, switches, money/gems, and boss phases from Host to Client.
   - Audit shared `cogNet*` serialization classes already present in `main.elf` for ScareScraper to reuse existing ghost/actor state packing wherever possible.
3. **Phase C — Camera Freedom & Save Sync:**
   - Relax Story Mode's 2P shared-camera tether constraint so each player can follow their own character (or toggle shared vs. free camera).
   - Mirror host save-point progression (`nn::fs` save writes) to Client so both players keep co-op progress.
