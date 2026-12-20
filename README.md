# NTvector (OPEN_NTVECTOR)

web : https://www.vtbot.cn/
Official Documentation Link : https://www.vtbot.cn/api-docs/

**NetEase Minecraft Bedrock Edition Bot Client (Vector)** — built in **C++17 with CMake**, embedding **Python 3.12.2** to run plugins (migrated from Python 2.7). Primary platform: **Windows (MSVC)**; Linux x86_64 / Android (Termux) were previously supported (see `docs/`).

All third-party C/C++ dependencies are bundled and compiled from source — **no external package manager or network required at build time**.

## Features

- **Minecraft Bedrock protocol client**: login / auth / packet encode-decode
- **Multiple network backends**:
  - **SLikeNet** (RakNet fork) — online communication
  - **libwebsockets** — WebSocket protocol
  - **libdatachannel** — WebRTC DataChannel (libjuice / libsrtp / usrsctp)
  - **NetherNet** connection mode (`--start_nethernet`)
- **Embedded Python 3.12.2 runtime**: registers 15 built-in modules (`engine`, `setting`, `mod_log`, `utility`, `pkt`, `aes`, `_chacha`, `_websocket`, `rotor`, `fop`, `_client`, `client_instance`, `easy_utils`, `_raknet`, `tan_lobby_game_clicpp_wrapper`)
- **Plugin hot-reload**: in `source` mode, scans `scripts/` every 1.5s — changes apply on save
- **Crypto & auth**: AES-GCM / AES-CTR / AES-ECB, ChaCha20, Rotor, ECC/ECDSA key exchange, Base64
- **MCP filesystem mode**: toggled via `no_launch_mcp` in `client_cfg.json` (legacy feature)
- **Skin system**: skin data parsing, skin/model file loading & conversion

## Environment

| Platform | Requirement |
|---|---|
| Windows (primary) | Visual Studio 2026 (MSVC 14.51), CMake 4.x, Python 3.12.2 dev install (for linking) |
| Linux x86_64 | Legacy (clang/gcc); pending build-script update after Py3 migration |
| Android ARM64 | Legacy (Termux native); pending update |

Python 3.12 dev install path (for linking): `C:/Users/admin/AppData/Local/Programs/Python/Python312`.

## Build (Windows)

Source files and documentation use UTF-8. MSVC builds enable `/utf-8`.
Run `python tools/convert_encoding.py --check` to check project text files.

```bash
cmake -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

> Output: `build/application/Release/Program.exe`
>
> **Build pitfall**: after changing headers, MSBuild incremental won't recompile dependents — `touch` to force; if behavior breaks, `rm -rf build` and reconfigure.

## Deployment

Runtime location: `D:/Game/Minecraft/Vector/` — copy new `Program.exe` with the Python runtime:

```
D:/Game/Minecraft/Vector/
├── Program.exe            ← Py3 (new)
├── python312.dll          ← Python 3.12 DLL (import-lib loaded)
├── python3.dll, vcruntime140*.dll
├── python312/             ← 27MB trimmed standard library
│   ├── Lib/               ← stdlib (no __pycache__/test/tkinter)
│   ├── Lib/site-packages/ ← umsgpack.py, RC4.py, chacha/, raknet/, *.pyi stubs
│   └── DLLs/              ← all .pyd modules
├── source/                ← framework (init.py, proton.py, redirect.py)
├── scripts/               ← plugins (one dir each)
└── Program_py27.exe       ← old Py2 backup
```

## Dependencies (compiled from source, build offline)

| Library | Version | Build |
|---|---|---|
| Python | 3.12.2 | link `python312.lib`; deploy `python312/` beside exe |
| OpenSSL | 3.5.0 | auto-built at configure; falls back to bundled `.lib` |
| jsoncpp | 1.9.6 | `add_subdirectory` |
| libdatachannel | latest | `add_subdirectory` (libjuice, libsrtp, usrsctp) |
| libwebsockets | 4.5 | `add_subdirectory` |
| SLikeNet | custom (RakNet fork) | `add_subdirectory` |
| zlib | 1.3.1 | `add_subdirectory` |

## Config Files

- `mc.cfg` — startup config (room_info for server IP/port, player_info for account/nickname/token, misc for auth server/engine version/SID, skin_info for skin/model paths)
- `client_cfg.json` — client config (`no_launch_mcp`)
- `skin_data.json` — skin data

## CLI Arguments

- **Startup**: `--config`, `--start_nethernet`, `--do_main`, `--start_from_launcher`
- **Account / Auth**: `--UserID`, `--DisplayName`, `--MD5Token`, `--xuid`, `--operator_name`, `--operator_uid`, `--AuthServerUrl`, `--auto_auth_input`
- **Server**: `--ServerIP`, `--ServerPort`, `--NeteaseServerID`, `--HostNethernetId`, `--FromNethernetId`
- **Version**: `--protocol`, `--EngineVersion`, `--PatchVersion`, `--ExpandParams`
- **Skin**: `--skin_image_path`, `--skin_model_path`, `--operator_client_data`
- **Debug / Behavior**: `--logger`, `--disout`, `--script_mcp`, `--no_request_chunk`, `--g79`, `--pause`

## License

Licensed under the **Vector License v1.3** (see [LICENSE](LICENSE)) — a restricted, permission-required license, **not** an open-source license. 中文要点见 [LICENSE](LICENSE) ANNEX B。

- **Prior verbal permission required.** You must first obtain the express verbal permission of the original author before using, copying, reproducing, modifying, merging, publishing, distributing, sublicensing, selling, renting, hosting or otherwise exploiting the Software (in whole or in part) for any purpose. Silence, no reply, public availability of the code, or attribution alone is **not** permission; permission is valid only for the project, purpose and scope the author has verbally approved.
- **Original author's right to know.** Before any release or distribution, you must inform the author of: who you are and how to contact you; your product/project name and distribution channels; whether the use is commercial; whether and how you modified the Software; the scope and term of distribution. Any material change must be reported to the author again before it takes effect. Keep a written record of the notification where possible.
- **Original author's right to supervise.** The author may at any time inquire about, request information on, or review the manner, purpose, scope and effects of the use; you must cooperate truthfully and promptly.
- **No illegal use; no harm to NetEase's interests.** The Software may not be used for any illegal or criminal purpose, nor in any way that harms the interests of NetEase (网易) or any third party — including cheating, cracking, modifying game data, attacking or disrupting NetEase games, servers or services, infringing NetEase's intellectual property, or violating NetEase's terms of service or game rules.
- **Uninformed use is infringement.** If prior verbal permission has not been obtained, or the author has not been informed as required, the use is deemed infringement once discovered by the author — even if the source is attributed, the use is non-commercial, or no profit is made. The author may immediately terminate the authorization, demand that the use stop, that the Software and all derivative works be taken down and removed from every distribution channel, and that all copies be deleted, and hold the user accountable. Where the author reasonably considers the use to be illegal or harmful to NetEase's interests, the author may terminate the authorization immediately.
- **Attribution (where use is permitted).** Every copy, modified build, derivative work and redistribution (free or paid) must visibly mark its origin with `编辑于：Vector - vtbot.cn / Adapted from Vector - vtbot.cn`, keep the original copyright notice, and must not imply that the original author endorses the modified version. Commercial use must be expressly covered by the verbal permission; white-label distribution without the mark requires a separate written license from the copyright holder.

## Disclaimer

For learning and research purposes only. Use in compliance with the game's terms of service and applicable laws. Nothing in this repository grants permission to cheat, crack, tamper with game data, attack or disrupt NetEase games, servers or services, or otherwise harm the interests of NetEase (网易) or any third party; any such use is prohibited, and the author may immediately terminate authorization and pursue accountability.
