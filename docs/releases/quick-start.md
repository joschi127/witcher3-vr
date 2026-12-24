<!-- Appended to every release note (release skill, step 2). Keep in sync with the README section
     "Quick start (step by step)"; links here point to GitHub because release notes are shown there. -->

## Quick start (step by step)

The launcher sets up the game settings for VR for you; follow these steps once. Details and
optional parts are in the [README](https://github.com/joschi127/witcher3-vr#installation).

1. **Prepare the game.** Install The Witcher 3 (GOG or Steam), start it once normally and quit.
   Then turn off automatic game updates, so a game patch cannot switch the mod off:
   - GOG Galaxy: game page > settings icon > Manage installation > Configure > turn off auto-updates.
   - Steam: right-click the game > Properties > Updates > "Only update this game when I launch it".
2. **Download** `Witcher3VR-<version>-Main.zip` below (under *Assets*) or from
   [Nexus Mods](https://www.nexusmods.com/witcher3/mods/16378).
3. **Open the game folder.** GOG Galaxy: game page > settings icon > Manage installation > Show
   folder. Steam: right-click the game > Manage > Browse local files. You see the folders `bin`,
   `content` and `mods`.
4. **Extract the downloaded archive into this folder** (for example with 7-Zip or Windows Explorer:
   open the archive, select everything, drag it into the game folder). If Windows asks, choose
   *Replace the files*.
5. **Start the launcher:** open `bin` > `x64_dx12` and double-click **Witcher3VRLauncher.exe**. Tip:
   right-click it > Send to > Desktop (create shortcut). If Windows Defender or SmartScreen blocks
   the mod, see [Troubleshooting](https://github.com/joschi127/witcher3-vr#windows-defender-or-smartscreen-blocks-a-file).
6. **Set up the game for VR** (only needed once):
   - in the launcher, pick the anti-aliasing: **FSR per eye (5.x)** works on every graphics card,
     **DLSS per eye (5.x)** is for NVIDIA, **FXAA (5.x)** if unsure;
   - click **Configure Settings for VR** and, on Remastered 5.x, choose the graphics preset
     **VR High** (VR Medium if the game stutters). On Next-Gen 4.04 the button applies the tested
     4.04 profile.

   Your previous game settings are saved; **Restore Original Settings** brings them back at any time.
7. **Connect your headset:** start **Virtual Desktop** (or SteamVR, or another OpenXR runtime) so
   that the headset shows your PC.
8. **Click "Save & Launch".** The game starts in the headset. Take your gamepad.
9. **In the game:** look straight ahead and press the **recenter key** (F9 by default; you can pick
   another key in the launcher). The HUD and cutscene screen appear in that direction. Press
   **F11** to switch between third and first person.

To play again later, just start the launcher (step 5) and click **Save & Launch**.
