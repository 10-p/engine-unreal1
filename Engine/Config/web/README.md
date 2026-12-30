# Engine/Config/web — the web build's boot config

`Default.ini` and `DefUser.ini` here are the web build's boot config: the Emscripten link preloads them into `/System`
(`Source/Unreal/CMakeLists.txt`, which also relinks when they change), and `appInit` derives `Unreal.ini` and `User.ini`
from them at boot. `Default.ini` carries the web's settings, among them the `[WebRTCDrv.WebRTCNetDriver]` and
`[ProxyNetDrv.ProxyNetDriver]` sections a native install's inis do not have, the web's client and HUD defaults, and no
save-slot names. Its render device is XOpenGLDrv, as in the native and Android inis; the launcher's other renderers
pass their `-*RENDERER` switch.

`../Default.ini` and `../DefUser.ini` are the native pair, which `tools/dev/sync-native-ini.py` writes from this one with
the differences the script lists and the native release archives ship in `System/`; `tools/dev/sync-android-ini.py`
writes the Android pair, `../android/`, from the native one. The web ships neither. The frontend's asset manifest leaves
`System/Unreal.ini` and `System/User.ini` out, so a game install's copies cannot shadow the ones derived from these
files. Change a default here and run both scripts (CI runs them with `--check`); the web config is not in an asset tree.

## Config version

Every default ini this repo ships opens with a section of its own:

```ini
[ConfigVersion]
Version=9
```

`appInit` makes a player's `Unreal.ini` as a byte copy of `Default.ini` on the first run and never refreshes it, so the
`Version` it keeps says which defaults it was copied from. A live ini without the section was made before the number.
Right after the config cache starts, before the `-ini:` overrides, `appInit` adds `Version=0` to the live ini
(`Unreal.ini`, or the file `INI=` names) when it has no `[ConfigVersion] Version` key and writes that file alone, as any
save writes it (comment lines left out), logging `Config: <file> has no [ConfigVersion]: Version=0 added`; the section
then comes last in the file, and a `Version` that is there is never changed. That marker is the only thing the engine
writes into a player's ini for the config version: nothing reads the number to change anything, and a player's ini is
never migrated. No class owns the section, so no `SaveConfig` or `ResetConfig` touches it and the config cache writes it
back as it is. The files here and the generated `../` and `../android/` pairs (the generators keep the
section first) carry the same number.

The rule: a commit that adds a default, changes a default value or removes a key in one of these inis, or adds or
changes a compiled or script default of a setting the engine saves to the ini, bumps `Version` by one in all of them
and adds the new number's row below, saying what a player on the version before lacks. Comment-only and
whitespace-only changes do not bump. The frontend's `ini-config-version` pre-commit gate checks the inis; its
`docs/CONVENTIONS.md` § Ini config version has the rule in full.

| Version | What a player on the version before lacks |
|---------|-------------------------------------------|
| 1 | The defaults when the number was introduced: an `Unreal.ini` without the section may lack any of them. |
| 2 | The community master servers in `[Engine.GameEngine] ServerActors` and `[UBrowserAll]`, and `[ProxyNetDrv.ProxyNetDriver]`. |
| 3 | `[ufront.Servers]`, the original rules for servers. Without the section all of them are off. |
| 4 | `[XOpenGLDrv.XOpenGLRenderDevice]` and `[OpenGLDrv.OpenGLRenderDevice]`, the settings of XOpenGL and UTGLR. Without them each takes its compiled defaults: UTGLR without antialiasing, trilinear and anisotropic filtering. |
| 5 | `GameRenderDevice` in `[Engine.Engine]` names XOpenGL: an ini from before keeps its renderer. |
| 6 | On the web, `Console=UMenu.UnrealConsole` in `[Engine.Engine]` and UMenu's sections: Unreal Gold's menus. An ini from before keeps the classic menu. |
| 7 | On the web, `LANTabName=UBrowserLAN` in `[UBrowser.UBrowserMainClientWindow]`: Find LAN Games opens the LAN page. |
| 8 | Natively, what 6 and 7 brought to the web: the desktop is the default menu. An install without `UMenu.u` (v226's patch, not Unreal Gold) starts with the classic menu whatever the ini names. |
| 9 | `GUIScale=2` in `[UMenu.UMenuRootWindow]`: the menus and their text twice as large (the Video menu's Font Size). An ini from before keeps 1. |
