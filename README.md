# StrongholdFinder

A native LeviLauncher mod for Android that estimates Minecraft Bedrock stronghold locations from Eye of Ender throws.

## Requirements

Minecraft Bedrock 1.26.71, LeviLauncher for Android, ARM64 device.

## Installation

Download `StrongholdFinder.mcmod` from Releases, import it in LeviLauncher, and enable the Stronghold module.

## Usage

1. Tap Reset (R) to clear old data.
2. Tap Eye, then throw one Eye of Ender.
3. Move sideways (perpendicular to the Eye's flight), about 200 blocks recommended.
4. Repeat step 2 and read the result on the panel.

Manual record button (pin icon): tap to record your position and view direction, hold to remove the last throw.

## Settings

Language, text size, button and panel opacity, Nether Y, and manual input. Move the panel with LeviLauncher's HUD editor.

## Limitations

- Results are estimates. Accuracy depends on how far you move sideways, and the error value shown is an estimate too.
- The target is the starting staircase area, not the portal room.
- Throws are not saved after the game closes. Reset when switching worlds.
- Many servers forbid client mods. Check the rules first.

## Build

Run the `Build` workflow from the Actions tab.

## Credits and license

Made by CBrusMC. Built on [BedrockTools](https://github.com/QYCottage/BedrockTools) (MIT license), whose license text is included in the mod package.
