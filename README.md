# Powrstream for OBS

Go live everywhere from OBS with [Powrstream](https://powr.stream). Sign in, choose a channel, and press **Go live**.
The plugin:
1. starts your Powrstream channel;
2. fills in OBS's stream settings;
3. starts streaming.

Stopping can stop the channel too. It can also add your channel's chat to your scene as an overlay.

**Status:** beta. The builds are not signed yet:
- **macOS:** right-click the installer, choose **Open**, and confirm.
- **Windows:** in the SmartScreen warning, choose **More info**, then **Run anyway**.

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

GitHub Actions builds the Windows and macOS packages on each tag (`.github/workflows`).

## Licence

GPL-2.0-or-later, like OBS (see LICENSE).
