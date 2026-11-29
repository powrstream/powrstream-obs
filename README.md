# Powrstream for OBS

Go live everywhere from OBS with [Powrstream](https://powr.stream). Sign in, choose a channel, and press **Go live**.
The plugin:
1. starts your Powrstream channel;
2. fills in OBS's stream settings;
3. starts streaming.

Stopping can stop the channel too. It can also add your channel's chat to your scene as an overlay.

**Status:** beta, Windows, macOS and Linux. The builds are not signed yet. Download and install
steps: [powr.stream/help/obs-plugin](https://powr.stream/help/obs-plugin).

## Install

- **Windows** (`powrstream-obs-<version>-windows-x64.zip`): close OBS and copy the zip's `powrstream-obs` folder into
  `C:\ProgramData\obs-studio\plugins\`, so that `...\plugins\powrstream-obs\bin\64bit\powrstream-obs.dll` exists.
- **macOS 12+**, Apple silicon or Intel (`powrstream-obs-<version>-macos-universal.pkg`): open the package; it installs
  for the current user in `~/Library/Application Support/obs-studio/plugins/`. It isn't signed yet: if macOS refuses to
  open it, use **System Settings → Privacy & Security → Open Anyway**.
- **Ubuntu 24.04+** with OBS from the official PPA (`powrstream-obs-<version>-x86_64-linux-gnu.deb`):
  `sudo apt install ./powrstream-obs-<version>-x86_64-linux-gnu.deb`. Flatpak and Snap OBS are not supported yet.

## Use

1. Install the plugin and restart OBS. Open **Docks → Powrstream**.
2. **Sign in to Powrstream.** Your browser opens powr.stream: sign in, or create your account, then **Allow** Powrstream for OBS.
3. Choose a channel, or **New channel**. Then use **Destinations…** to add where it streams.
4. **Go live.** The channel starts, which takes about a minute and is billed while it runs, and OBS starts streaming.
   - OBS's own **Start Streaming** button works too, once the plugin has set up the stream.
5. **Stop.** With **Stop the Powrstream channel when I stop streaming** ticked, the channel stops too.
6. **Add chat to my scene** adds a "Powrstream chat" Browser source showing your platforms' chat. **Open chat** opens the chat window, where you can reply and moderate.

**Disconnecting:** use **Sign out** in the dock, or **Profile → Connected apps** on powr.stream.

## How it signs in

OAuth 2.0 for native apps (RFC 8252) with PKCE:
- the plugin opens Powrstream's `/connect` page in your browser;
- it waits for the answer on a local address (`127.0.0.1`, a random port);
- it exchanges the code for tokens.

The plugin holds no secret. Its tokens act as you, with your role, in the one account you chose. They can only see and run channels; they can't change billing, members or your login. The refresh token is kept in the plugin's config folder in OBS's settings, until a system keychain store is added.

## Build

From [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate). It needs CMake 3.28+, Qt 6 (Core, Widgets, Network, Gui) and OBS 30+.

```
cmake --preset windows-x64      # or macos, ubuntu-x86_64
cmake --build --preset windows-x64
```

**On Ubuntu, with OBS from the official PPA:**

```
sudo apt install cmake ninja-build g++ qt6-base-dev libqt6svg6
cmake -S . -B build_x86_64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -Dlibobs_DIR=/usr/lib/x86_64-linux-gnu/cmake/libobs \
  -Dobs-frontend-api_DIR=/usr/lib/x86_64-linux-gnu/cmake/obs-frontend-api
cmake --build build_x86_64
P=~/.config/obs-studio/plugins/powrstream-obs
mkdir -p $P/bin/64bit $P/data && cp -r data/* $P/data/
install -m 755 build_x86_64/powrstream-obs.so $P/bin/64bit/powrstream-obs.so
```

- **Installing:** use `install`, not `cp`. `cp` writes into the file OBS has loaded and crashes a running OBS.
- **The `-D…_DIR` options** are needed only when an old OBS build left files in `/usr/local/lib/cmake`.

**GitHub Actions** builds Windows, macOS and Ubuntu packages on each push to `main`, and creates a release with them
for a version tag such as `0.1.0` (`.github/workflows`).

## Licence

GPL-2.0-or-later, like OBS (see LICENSE).
