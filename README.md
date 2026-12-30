<div align="center">

![Maze Wheels](cover.jpg)

# 🛞 Maze Wheels 🌴

**43 new rims. Zero good taste.**

![Version](https://img.shields.io/badge/version-1.1.0-ff4fb4)
![Game build](https://img.shields.io/badge/game_build-1.0.2.1-12bdbb)
![Add-on for](https://img.shields.io/badge/add--on_for-Maze_Speedworks-ffb84d)
![Licence](https://img.shields.io/badge/licence-MIT-7c3a9c)

[📥 Download](../../releases/latest) · [🔧 Installation](#-installation) · [🐞 Report a bug](../../issues)

</div>

---

> ## 🏁 An add-on for Maze Speedworks that also works on its own
> Maze Wheels belongs to the [Maze Speedworks](https://github.com/rfg533/MazeSpeedworks) family, but you don't need Maze Speedworks or [Maze Engines](https://github.com/rfg533/MazeEngines) to use it. Together they work too.

A bear. A koala. A dragon that bites kerbs. Maze Wheels adds **43 rims made from scratch** to the workshop, on a page of their own next to the game's rims. You buy, paint and change them the way you already know.

## ✨ What you get

- 🛞 **43 new rims**, from Main Squeeze ($350) to Dirty Money ($15,000)
- 🎨 **Every wheel paint of the game works on them**, with a chrome, gold or black accent
- 🖼️ A picture, a name and a price for each one in the workshop
- 📏 They follow the wheel size and the tyres you pick
- 💾 They are saved with the car, like the game's own rims
- 🔄 Updates itself when you say yes, and downloads only what changed

![From Bare Minimum to Dirty Money](images/2-bare-minimum-to-dirty-money.jpg)
![Straight from the game](images/3-in-game.jpg)
![Paint them any colour](images/6-any-colour.jpg)
![8 new rims](images/4-eight-new-rims.jpg)
![Now a real brand](images/5-now-a-real-brand.jpg)
![All 43 rims](images/8-all-43-rims.jpg)

## 🆕 New in 1.1.0

- 8 new rims in old-school styles, 43 in all: Bloc Party, One Star Review, Crazy Eights, Moral Compass, High Five, Plot Twist, Group Therapy and Old Money.
- All 43 rims now carry the Maze Performance name, engraved small on the lip.
- 38 of them also have our maze disc logo in the middle.
- New shop pictures to match.
- The first 35 rims keep their names, prices and colours. Rims you already bought get the new look by themselves.

## 📋 Requirements

- 🎮 Game build **1.0.2.1**. On any other build the mod turns itself off
- 🪝 [**ViceHook**](https://github.com/0x000NULL/vicehook/releases) 0.32.0 or newer
- 📦 **VISE** 1.0.1 or newer, which loads the models
- 💽 About 70 MB of free space
- 🏁 Recommended: [**Maze Speedworks**](https://github.com/rfg533/MazeSpeedworks/releases/latest). From 1.3.9 its start banner also shows "+ Maze Wheels"

Made with VODKA 0.9.2, ViceHook 0.35.0 and VISE 1.0.1. Other setups are untested, so reports are welcome.

## 🔧 Installation

1. 📥 Close the game and download the ZIP from [Releases](../../releases/latest).
2. 📂 Copy everything from the `mods` folder of the ZIP into the folder that contains `ViceHook.dll`: `MazeWheels.asi` and `stream`. Let Windows merge the folders. This is your launcher's mods folder, not the game folder.
3. 🏎️ Start the game, drive into a workshop and open the rims under **Wheels**. The new ones are on the page **Maze Wheels**.

Removing the mod? See [INSTALL.txt](INSTALL.txt).

## 🔄 Updates

When the game starts, the mod asks GitHub for the newest release. It sends no information about you or your game, but GitHub sees your IP address, as with any website. If there is a newer version, a window asks what to do. Hold the button for a moment:

| Answer | Gamepad | Keyboard |
|---|---|---|
| Download | A | Enter |
| Not now | B | Backspace |
| Skip this version | X | Delete |

Nothing is downloaded without your yes. Only the files that changed are downloaded, and each one is checked against its SHA-256 before it replaces the old one. The new version starts with the next game.

To turn the check off, add a line `[Updates]` and under it `CheckAtStart=0` to `MazeWheels.ini`, next to the mod. The mod then never goes online.

## 💡 Good to know

- Rims you buy are part of the car, so they are in your save. Before you remove the mod, fit rims of the game to those cars.
- It changes nothing in the game's files.
- The prices here are base prices. The workshop adds a little for the wheel size.
- You can change the base prices in `MazeWheels.ini`, which the mod makes at the first start.
- Single-player only.

## 🐞 Something doesn't work?

[Open an issue](../../issues) with the car's name, the rim and your `MazeWheels.log` and `MazeWheels.previous.log`, which are next to the mod.

## 🛠️ For developers: building from source

**Players don't need this.** Just download the ZIP.

You need Visual Studio with C++ and the ViceHook SDK. In the x64 Native Tools prompt, run:

```bat
source\build.cmd C:\path\to\ViceHook\SDK
```

## ❤️ Credits

- 👤 **maze179**: author
- 🔩 **Tokochev23**: the way to add shop items comes from [Engine n' Drivetrain Swaps](https://github.com/Tokochev23/engine-n-drivetrain-swaps) (MIT)
- 📦 **letilav0**: the way to make textures comes from VISE (MIT)
- 🪝 **Ethan Aldrich**: [ViceHook](https://github.com/0x000NULL/vicehook) and its SDK (MIT)
- 🤖 The code, models and images were made with AI (Claude)

Released under the [MIT licence](LICENSE.txt).

---

<div align="center">
<sub>Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive. Contains no game files.</sub>
</div>
