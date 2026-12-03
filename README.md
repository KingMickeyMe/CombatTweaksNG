# CombatTweaksNG v1.0

A rebuild of **cpast's GTA Combat Tweaks** for **GTA V Enhanced**, building on **iammrmikeman's** earlier Enhanced port, with all of the original modules working again, plus a store-robbery police system, an in-game settings menu and update-proof patching.

It changes how the police and other AI fight, search and respond. Almost everything is on by default and can be switched off individually.

---

## Requirements

- **GTA V Enhanced** (story mode). Tested on game version 1.0.1158.x.
- **Script Hook V for GTA V Enhanced** by Alexander Blade. It includes the ASI loader (`xinput1_4.dll`) that loads this mod.
  - The core tweaks only need the ASI loader.
  - The in-game menu and the store-robbery features need Script Hook V itself. (`ScriptHookV.dll`)
- **A DirectStorage fix** to make sure file are writable and settings get saved.
- I personally recommend using **TweaksV** as it also has other great features too.

## Installation

1. Install Script Hook V for GTA V Enhanced if you haven't already.
2. Copy `CombatTweaksNG.asi` and `CombatTweaksNG.ini` into your game folder, next to `GTA5_Enhanced.exe`.
3. Start the game. Press **F7** to open the menu.

Each launch writes `CombatTweaksNG.log` next to the game. It records which features were applied, what the store-robbery system did, and hook statistics when you quit.

**Uninstall:** delete `CombatTweaksNG.asi`, `CombatTweaksNG.ini` and `CombatTweaksNG.log`. Nothing else in the game files is changed.

---

## Features

All of these are on by default unless noted. Each one can be turned on or off in `CombatTweaksNG.ini` or live in the F7 menu.

### Wanted level and police search

| Feature | INI setting |
|---|---|
| **GTA IV-style search area.** When you're out of sight, the police search a circle on the map instead of homing in on you. | `[WantedRadius] Enabled` |
| **Grey search area.** The circle (and your stars) go grey while the police can't see you, and red/blue when they can. With no police within 150 m (750 m for a helicopter), nobody can see you, even if a witness just reported you. | `[WantedRadius] FlashGrayWhenNotSeen`, `OutOfSightFlashRate` |
| **Escape timing.** Once the police can't see you, your stars go after the base game's times: 30 / 45 / 60 / 75 / 90 seconds for 1 to 5 stars, inside the circle or not. Being seen again, or new stars, starts the count over. | `[PoliceSearch] NormalEscapeSecondsStar1` to `5` |
| **Smart Cops Mode** (off by default). The police search the grey circle thoroughly: while you hide inside it, they keep looking for 3 minutes at 1 star, plus 1 minute per extra star. Slip out of the circle unseen and the normal escape times apply. Police also arrive 10% faster. Happy hiding. | `[PoliceSearch] SmartCopsMode`, `SmartCopsHiddenEscapeSeconds`, `SmartCopsExtraSecondsPerStar`, `SmartCopsSpawnTimeMultiplier` |
| **Search area size per star.** Set your own radius in metres for each wanted level (0 = game default). | `[WantedRadius] SearchRadiusStar1` to `SearchRadiusStar5` |
| **No psychic police.** The search area stays where they last saw you instead of quietly drifting towards your real position. | `[Police] DisableCopSixthSense` |
| **Optional search hints.** The police occasionally get a rough idea of where you are. Off by default. | `[PoliceSearch]` section |
| **Arrests above one star.** Police can arrest you at higher wanted levels, not only at one star. See the note below. | `[Police] ArrestsAboveOneStar` |

### Police weapons and loadouts

| Feature | INI setting |
|---|---|
| **Normal weapon choice.** Cops, SWAT and army pick weapons normally instead of always pulling their best one. | `[Police] NormalLawWeaponSelection` |
| **Ambient cops keep their own loadouts** (from `pedpersonality.meta`) instead of being forced to the standard cop loadout. | `[Police] DisableForcedAmbientCopLoadout` |
| **Dispatch crews keep their own loadouts:** SWAT cars, helicopters and police boats. | `[Police] DisableForcedDispatchLoadouts` |

### Dispatch and roadblocks

| Feature | INI setting |
|---|---|
| Dispatched police cars and boats don't need the law-enforcement vehicle flag, so add-on police vehicles can be dispatched. | `[Dispatch] DisablePoliceAutomobileFlagRequirement` |
| Any vehicle in the SWAT dispatch list can be used, not only the default models. | `[Dispatch] RemoveSwatAutomobileRestriction` |
| **SWAT seating:** mode 0 = officers hang off the sides of every eligible vehicle, 1 = only FBI2/SHERIFF2 carry side-hangers, 2 = everyone seated inside. | `[Dispatch] SwatSeatingOverride`, `SwatStraphangerMode` |
| Four SWAT officers per car (seated layout). | `[Dispatch] FourManSwatCars` |
| Ambient vehicles pick a random occupant from `vehicles.meta` instead of always the first. | `[Dispatch] RandomizeVehicleOccupants` |
| Roadblocks can spawn on dirt roads, and never on water. | `[Dispatch] EnableDirtRoadRoadblocks` |
| Custom roadblock prop lists don't need to include a traffic cone. | `[Dispatch] AllowAlternativeRoadblockProps` |

### Vehicles

| Feature | INI setting |
|---|---|
| Boats can use mounted weapons. | `[Vehicles] BoatWeapons` |
| Armed submarines switch between underwater and surface weapons automatically. | `[Vehicles] SubWeaponsAutoSwitch` |
| Submarine searchlights work in daylight too. | `[Vehicles] SubDaytimeSearchlights` |
| **Experimental, off by default:** armed subs and boats chasing you actually use their weapons. cpast never finished this one. | `[Vehicles] SubAiWeaponUse` |
| AI doesn't smash out bullet-resistant windows for drive-bys. | `[Vehicles] DontBreakBulletResistantWindows` |
| Police on ATVs and quad bikes can get off them. | `[Vehicles] LetAtvCopsDismount` |

### Other

| Feature | INI setting |
|---|---|
| Peds wearing gas masks ignore tear-gas clouds. | `[GasMaskPeds] IgnoreSmokeClouds` |
| Scenarios respect their "prop required" settings. | `[Misc] AllowForcedPropsInScenarios` |

---

## Store robberies (new)

CombatTweaksNG notices when you start robbing one of the game's robbable shops, by aiming at someone inside or by hurting, knocking out or killing someone inside. It then changes how the police respond.

- **Police timer.** A "POLICE IN" countdown appears (`PoliceResponseSeconds`, default 120). Stars the game gives you during the robbery are held back until it runs out. If a cop actually sees you, they come at once. The countdown stops while the game is paused.
- **Silent alarm.** If things turn violent (shots fired, the clerk fights back, someone is hurt or killed), a silent alarm goes off. The countdown is cut to `SilentAlarmSeconds` (default 60) and turns red.
- **The police respond to the store.** When the countdown runs out, you get the stars with the search circle centred on the shop, and the stars start grey because nobody has seen you yet. Police units drive straight to the store with sirens on. Once the first one gets there and finds nobody, they spread out and search the circle, and only then does your escape countdown start. If anyone sees you on the way, it becomes a normal police chase: more stars come the usual way, and the search follows you instead of the store.
- **The stars stay put.** Until you've genuinely lost the police, nothing else can quietly drop or clear the stars a robbery gave you.

Everything else about the robbery (the clerk, the cash, the till, the shop closing afterwards) is left to the game.

Settings are in `[StoreRobberies]`. Set `PinSearchToStore = 0` to turn the whole system off, or `StarsStartGrey = 0` to have the stars start solid.

### StoreRobberyEnhanced compatibility

If you use **StoreRobberyEnhanced** by FastBurst, CombatTweaksNG detects it automatically (`[Compatibility] StoreRobberyEnhanced = auto`; set `1` or `0` to force it on or off). It then:

- also recognises StoreRobberyEnhanced's extra shops;
- gives its robberies the same police response: search circle on the store, police driving to the store, grey stars until they see you.

StoreRobberyEnhanced has its own police timer, so CombatTweaksNG switches its own timer off when it finds `scripts\StoreRobberyEnhanced.dll`. You'll never see two timers. The two mods don't need to talk to each other: CombatTweaksNG detects the robbery itself.

When the game loads, a notification tells you CombatTweaksNG is running and whether StoreRobberyEnhanced was found.

---

## In-game menu

Press **F7**. You can change the key with `[Menu] Key`.

| Key | Action |
|---|---|
| Up / Down | Select |
| Left / Right | Change a value |
| Enter | Toggle |
| Backspace / Esc | Close |

A panel next to the menu explains the highlighted setting in plain language.

"Save settings to INI" writes your changes back to `CombatTweaksNG.ini`.

---

## Notes

- **Game updates.** Every patch is found by searching for the game code it needs, rather than using fixed addresses, so the mod has a good chance of surviving small game updates. If something can't be found after an update, only that feature is disabled. The log and the menu say which one, and the rest keep working.
- **Arrests above one star** only works fully if you also edit two of the game's data files yourself: the hostility levels in `combattasks.ymt`, and the `BF_CanBust` flag on the SWAT combat behaviours in `combatbehaviour.meta`. cpast's original mod needed the same edits and didn't include edited files either, and neither does this one. Without them, the police mostly won't try to arrest you above one star.
- **Gas-mask peds:** `SmokeExplosionVisualRangeOverride` has to match the tear-gas settings in `explosion.ymt`. Leave it alone unless you've changed that file.

## Troubleshooting

- **Nothing happens / no F7 menu:** check that `CombatTweaksNG.log` exists next to the game. If it doesn't, the ASI loader isn't installed. If the log says Script Hook V wasn't found, install it.
- **A feature shows "not available in this game version":** a game update moved that code. Please report it, and include your `CombatTweaksNG.log`.

---

## Credits

- **cpast** created the original **GTA Combat Tweaks** and **Boat Weapons Enabler**. This mod is a rebuild of his work and wouldn't exist without his original mod and the source code he released.
- **iammrmikeman** made the earlier GTA V Enhanced port of Combat Tweaks ("GTA V Enhanced port, expansion, fixes and additional features"), which this project started from. These features come from his port: dispatch crews keeping their own loadouts, normal weapon choice for law peds, roadblock prop lists without a traffic cone, the optional search hints, and the reworked "no psychic police" behaviour.
- **Alexander Blade** made Script Hook V and the ASI loader.
- **FastBurst** made StoreRobberyEnhanced, which the compatibility option supports.

## Source code

The full source is in the `source` folder, in the same spirit as cpast's original release. See `source/BUILD.txt` for build instructions.

## Changelog

**v1.0**
- All of cpast's original modules, plus iammrmikeman's additions from his Enhanced port, rebuilt for GTA V Enhanced.
- Patches located by code signatures, so they don't break on every game update.
- In-game F7 settings menu that can save to the INI.
- Search radius per wanted level.
- Hook statistics written to the log when you quit.
- Store robberies: police timer (pauses with the game), silent alarm, search circle centred on the store, police units driving to the store before they search.
- StoreRobberyEnhanced compatibility, detected automatically.
- Grey stars and search circle whenever the police can't see you; escape after the base game's 30/45/60/75/90 seconds unseen, inside the circle or not.
- Smart Cops Mode (optional): a thorough search of the grey circle, 3 minutes plus 1 per extra star.
- Info panel in the F7 menu, and a startup notification.
