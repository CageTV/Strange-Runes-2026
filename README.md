# Strange Runes 2026

An add-on for Strange Runes by powerofthree: https://www.nexusmods.com/skyrimspecialedition/mods/19456
powerofthree made the mod, its runes, meshes and textures. Nothing of those is included here.

## WHAT IT DOES
- Player and NPC rune casting is handled by an SKSE plugin instead of two Papyrus scripts.
- No more PO3_RUNEDetectNPCCasting errors in the Papyrus log.
- NPC runes are removed when the NPC dies; leftover runes in a save are cleared on load.
- Fixed: NPC right hand had no "armour heals" rune.
- Fixed: with permanent runes on, the NPC right hand checked the left hand's rune.
- A delayed removal no longer takes away a rune that was just cast.
- Optional debug log. The mod's own menu keeps working.

## REQUIREMENTS
- Strange Runes and everything it requires
- SKSE and Address Library (VR: VR Address Library)

## INSTALL
Install with a mod manager, after Strange Runes, and let this mod overwrite it. The installer offers SE 1.5.97 to AE 1.6.1130, AE 1.6.1170 and newer (including 1.7.x), and VR.
Updating from nothing but the original: runes already stored in a save are cleared on load.

## DEBUG LOG
SKSE\Plugins\StrangeRunesNG.ini: bLog=1 writes every decision and its reason to
Documents\My Games\Skyrim Special Edition\SKSE\StrangeRunesNG.log; bNotify=1 also shows runes on screen.
Both are off by default and re-read on every load.

## SOURCE
The plugin source is a separate download on the same page ("Strange Runes 2026 1.0.0 source").

## LAYOUT

- `plugin/` is the SKSE plugin source (`build.cmd`; `legacy/build.cmd` for the older runtime and VR).
- `mod/` holds the files that sit beside the DLL.

- `fomod/` is the installer.

Downloads are on the Releases page. Tested in game on 1.7.104; older runtimes and VR have not been tested.

## LICENSE

See `LICENSE.txt` and `NOTICE.txt`.
