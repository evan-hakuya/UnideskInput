# Per-game instructions

## Arknights: Endfield

**Fix the crash about a minute after launch**: open the Bypass settings and
enable `Prevent usleep call spamming`.

## Lumin: Echo of Spacetime

**Fix a crash on launch**:

```bash
EXECUTABLE=~/Library/Containers/io.playcover.PlayCover/Applications/com.zhuziplay.lvmengnew.op.app/Frameworks/UnityFramework.framework/UnityFramework
FUNC_ADDR=$(otool -oV $EXECUTABLE | awk '/o0_ooo0o0/{found=1} found && /o0_oaoao0/{f=1} f && /imp/{print $2; exit}')
printf '\xC0\x03\x5F\xD6' | dd of=$EXECUTABLE bs=1 seek=$(($FUNC_ADDR)) conv=notrunc
codesign -fs- $EXECUTABLE
```

## NIKKE

**Fix the launch freeze and the landscape orientation problems**: download
`nikke_playcover_patch.sh` from the
[gist](https://gist.github.com/viatearz/fdf62d210eb722a2f055f550d9ff3cc1) into
your Downloads folder, then run:

```bash
sh ~/Downloads/nikke_playcover_patch.sh
```

## Punishing: Gray Raven (CN)

**Enable the plugin**: open the in-game settings and turn on the keyboard and
mouse control. The key tips only show while it is on.

**Move the camera with the mouse**: the game defaults to dragging with a mouse
button held down. Press the camera control key listed in the in-game key
settings during a battle to switch to free look. The game remembers the choice.

**Share a mouse from another computer**: set the keyboard and mouse sources to
AppKit in the plugin settings. The plugin keeps the cursor inside the window
while the game hides it.

**Window buttons**: with PlayCover's "Hide title bar" option on, the plugin hides
the traffic lights, which would otherwise cover the top left corner of the game.
Use the menu bar or the `Control` + `Command` + `F` shortcut instead, or turn
the option off to get the title bar back.

## Zenless Zone Zero

**Fix the viewport not filling the window**:

Method 1: right-click the game → Graphics settings → Resolution → select
`Resizable`.

Method 2: set `UIRequiresFullScreen` in the app's `Info.plist`; pick the
command matching your server.

CN ver.

```bash
/usr/libexec/PlistBuddy -c "Set :UIRequiresFullScreen true" ~/Library/Containers/io.playcover.PlayCover/Applications/com.miHoYo.Nap.app/Info.plist
```

Global ver.

```bash
/usr/libexec/PlistBuddy -c "Set :UIRequiresFullScreen true" ~/Library/Containers/io.playcover.PlayCover/Applications/com.HoYoverse.Nap.app/Info.plist
```

**Enable the plugin**: open the in-game settings and set the UI layout to
"Keyboard & Mouse".

**Disable the plugin**: set the UI layout back to "Touch", then remove the
plugin in PlayCover's Misc settings. If that does not work, right-click the
game → Show App Data, open `Zenless Zone Zero/Data/Documents/LocalStorage` and
delete `GENERAL_DATA.bin` to restore the touch layout.
