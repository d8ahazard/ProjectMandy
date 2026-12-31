![Project Mandy](assets/projectmandy-banner.png)

# Project Mandy 1.6.0 Beta

I wanted to change Mandy's hair. Apparently that was a pretty big ask. At one point I could give everybody in a bar five stars, make the cops fight each other and fly out of there, but if I backed out of a haircut I couldn't switch back to Mandy.

So I fixed the damn hair menu. Then I sat Jason on the bed, switched to Lucia and found out that pressing Get Up as Lucia made Jason get up. That turned into a whole other project.

[Download the Windows portable ZIP](https://github.com/d8ahazard/ProjectMandy/releases/download/v1.6.0/ProjectMandy-v1.6.0-portable.zip)

[Release notes, source and checksums](https://github.com/d8ahazard/ProjectMandy/releases/tag/v1.6.0)

Project Mandy is an open-source Windows launcher and single-player trainer for a supported GTA VI installation. You supply the game files. The portable includes the runtime, trainer, Python and display catalogs.

## What's new in 1.6.0

- **F4 > Wardrobe > Hairstyles** has 208 actual names. There are 78 styles for Lucia, Mandy and Vicki, 130 for Jason and 70 extra tied variants. Scroll to try one on, use left and right for variants, press Enter to keep it or back out to undo it. Enable Allow experimental live actions in Settings & diagnostics and Live preview in Wardrobe.
- **F4 > Character > Switch Jason / Lucia** changes who you're playing. You can leave one of them seated, switch to the other and walk around. I also fixed the stale Get Up controls and the case where the new character couldn't interact with anything.
- **Mandy and Vicki** can change hair without throwing out the rest of the outfit. Back can load the original hair again if the game unloaded it. I fixed a case where undoing a cut on Lucia left two copies of it in memory and the next switch to Mandy failed. Mandy's face recovery also handles the house changing her outfit.
- **Body shape and the launcher** got some attention. Body sliders share reads while you're browsing. The launcher now handles the connection to a running game.
- **Advanced > GTAMCP** lets a local MCP client inspect the running game, navigate F4 and try commands while you're playing. I got tired of rebuilding the trainer just to see what the hell the game was doing. Access is off by default. Only turn it on for a client you trust. [Setup and supported commands](https://github.com/d8ahazard/ProjectMandy/blob/v1.6.0/docs/GTAMCP.md)

I checked hair previews on Mandy, Vicki, Lucia and Jason. Jason's automatic home outfit can still put his Induction Cut back. Going outside and coming back in regular clothes fixed it in my test.

## Get in the game

1. Back up your saves. Unzip the portable into a fresh folder. Leave `ProjectMandy_Launcher.exe` next to `Data`.
2. Open the launcher, select your game folder and click **Launch**. First setup needs internet for licensed metadata. Let it prepare the known shader and pipeline combinations. The display catalogs already ship with Mandy. There's no separate character selection step to build them.
3. Open **F4** for the trainer. **F2** or pressing both sticks equips powers. Hold jump to climb, double tap jump in the air to fly, then aim at something interesting. If you get lost, check the controls in the corner.
4. **F3** shows rendered FPS and frame generation output. **F10** opens graphics and input settings. If you're reporting performance, include the GPU, resolution, upscaler, both FPS readings and where you were. The difference between standing on the beach and flying across the city matters.

Windows 10 or 11 x64, an x86-64-v3 capable CPU and a Direct3D 12 GPU are required. Leave room for local caches. [Setup and troubleshooting](docs/GETTING_STARTED.md) · [What works and where it gets weird](docs/FEATURE_STATUS.md) · [Known issues](docs/KNOWN_ISSUES.md)

## What can I actually do with this thing?

| In F4 | Things worth trying |
| --- | --- |
| Character behavior | Aim at somebody before opening F4 or use the nearest eligible NPC. Try Transfer Heat, set one to five stars, start a fight, or do both. Pick one person, nearby NPCs, or police and military. Compare Everyone berserk with Everyone berserk + 5 stars. Only the second preset asks for a police response. |
| Character behavior > Police behavior | Check or clear wanted stars and the red police search separately. Clear identification icons, change the wanted cap, turn off random police, have police or everybody ignore you, or take nearby responders off duty. Stop and restore roles tries to put surviving actors back on duty. It can't undo a fight. |
| Character > Movement & powers | Hold jump to gain height, let go to coast, tap in midair to dash or double tap to fly. Hover, climb, steer, dive, boost and double tap again to land. Change jump strength, speed and air control. Free camera and noclip are separate options. |
| Telekinesis | Grab a person, a car or a loose object, pull it closer, change the hold distance, drop it or throw it. Try Force Blast, Force Slam and Lightning Strike. Adjust throw speed, gestures and control hints. A distant target needs streamed collision. |
| Appearance | Try Mandy or Vicki on Lucia, return to the story character, adjust muscle, fat and shape sliders up to 400% (overall size tops out at 125%), search playable models, save favorites or try an animal. The bald eagle is a hell of a way to see the city. Attacks, swimming and mission behavior vary by model. |
| Character > Story stats | Change the criminal profile, set the relationship score from 0 to 100 and adjust strength, cardio and focus for Jason or Lucia where available. Save and reload before judging training changes by appearance. |
| Wardrobe | Highlight a garment to try it on, press Enter to keep it or back out to undo the preview. Browse categories and variants, clear individual pieces, try Boardwalk, Track day or After hours, then save up to eight outfits. Costumes include Colossus and Costume Party. Fit varies. |
| Health and money | Heal, refill stamina, change health, enable automatic healing, invincibility or unlimited stamina. Enter a custom dollar amount and choose what to do with cash or bank balances. Live changes and save edits are separate. |
| Weapons & Armor | Browse weapons, grant or equip them, try Give all, check inventory, change ammo and armor, or turn on unlimited reserve ammo and no reload. A grant doesn't guarantee every weapon fits your current loadout. |
| Vehicles | Browse and spawn vehicles, enter the last one, repair, wash, upright, hop, stop or boost. Try the engine, doors, lights, modifications and experimental gravity controls. Spawning a car doesn't give you a permanent garage slot. |
| Teleport | Travel to the waypoint, aim at a landing spot, type coordinates or remember places. Cancel a trip or recover a stuck transition. Interior and mission destinations can be unreliable. |
| World | Change the clock, game speed, population and wind. Open nearby doors or spawn supported characters under Advanced. Pick from 33 weather types, including sea fog, tropical storms, hurricanes and a sandstorm. Try extra rain or falling flakes. The snow effect uses hail and leaves the ground alone. Resume natural weather when you're done. |
| Tools and launcher | Change control settings, check diagnostics, manage profiles and import compatible decoded SaveGarage exports with backups. The creator SDK has a simulator, example recipes and a smaller live interface. |

**A few things I'm still working on.** Crowd combat looks for eligible people on foot within 35 metres. Players, networked actors and mission characters are excluded. Police can still ignore a suspect. Two cops can be absolutely furious at each other and stand there doing nothing. Transfer Heat, Never wanted and restoring roles are experimental. Leave automatic weather changes and story stat locks off unless you've supplied the required mission data. The public download doesn't include it.

If you end up doing something ridiculous with this thing, [show me](https://github.com/d8ahazard/ProjectMandy/discussions). If you keep it installed, a star on [GitHub](https://github.com/d8ahazard/ProjectMandy) helps people find it.

## Menu and controls

**Character · Wardrobe · Weapons & Armor · Vehicles · Teleport · World · Character behavior · Tools**

| Key | Action |
| --- | --- |
| F1 | No fixed ProjectMandy shortcut in this build |
| F2 | Equip or holster powers |
| F3 / F9 | Cycle the performance display to see rendered FPS and frame generation output |
| F4 | Open or close the standalone trainer |
| F5 | Toggle the keyboard/mouse on-foot input override. Useful when automatic driving controls misdetect your state |
| F6 | Release or capture the mouse cursor |
| F7 | Toggle first-person view on the supported executable profile |
| F8 | Cycle vehicle-camera auto-centering between automatic, off and on. Requires the active vehicle-camera hook |
| F10 | Open or close backend graphics/performance/controls settings. This is separate from the F4 trainer |
| F11 | Teleport to solid ground at the reticle while powers are equipped (LB + Y) |
| F12 | Animal Charge, with powers holstered (RB + B). Ordinary melee/attack remains separate. |
| Arrow keys | Navigate or adjust a selection |
| Enter | Select or apply |
| Backspace / Escape | Back or close |
| U / N | Throw or blast · pull |
| Page Up / Page Down | Adjust held-target distance |
| O / Y on controller | Grab or drop a target while powers are equipped |
| B / X on controller | Force Blast with the default bindings and an empty hand |
| Backslash / LB + B | Lightning Strike |
| Semicolon / RB + X | Force Slam |
| Space / A | Hold to climb, tap in the air to dash, double tap to fly or land |

Press both stick buttons to equip powers. Y grabs or drops, RB + Y pulls, LB or RB adjusts distance, X pushes, RB + X slams and LB + B calls down lightning. Hold Space or A to climb. When airborne, tap to dash or double tap to fly. Moving the camera steers flight. Release movement to hover. Double tap again to drop.

Use the live button prompts if you've changed your bindings. The shortcuts above share space with contextual prompts for flight and held objects. F4 > Character > Movement & powers > Telekinesis lets you tune them. Check the current hints before using an animal's controls.

## Screenshots

These are in-game screenshots from Project Mandy. The download doesn't include the game.

![Mandy flying over downtown with Neo flight](assets/screenshots/mandy-flight-downtown.png)
*Double tap jump in the air and steer with the stick and camera.*

![Playable Bald Eagle in flight over a city street](assets/screenshots/bald-eagle-flight.png)
*Play as animals, including a Bald Eagle over the city.*

![Vicki appearance on a rooftop](assets/screenshots/vicki-rooftop.png)
*Vicki on Lucia with the existing outfit.*

![Mandy portrait](assets/screenshots/mandy-portrait.png)
*Mandy, the other featured appearance.*

![Playable Australian Shepherd on a sidewalk](assets/screenshots/australian-shepherd.png)
*Hundreds of searchable playable models, from dogs to birds.*

![Mandy flying at night along the coast](assets/screenshots/mandy-night-flight.png)
*Neo flight at night along the coast, with time controls set to 21:30.*

![Mandy beside a spawned vehicle](assets/screenshots/mandy-spawned-vehicle.png)
*Spawned vehicle on the beach, with the contextual power hints visible.*

![Mandy on a rooftop above a canal](assets/screenshots/mandy-rooftop-canal.png)
*Rooftop above the canal after a flight and landing.*

![Lucia in the Colossus superhero suit](https://raw.githubusercontent.com/d8ahazard/ProjectMandy/v1.6.0/assets/screenshots/colossus-suit.png)
*The Colossus superhero suit, put on from the trainer's Wardrobe > Outfits > Costumes page.*

## How it runs

This build includes selected Vodka Continued 1.1.4 changes to frame pacing, GPU waits and frame generation. In one 30-second stationary comparison on an RTX PRO 5000 at 1080p with FSR Quality and 2x generation, the median was 19 rendered FPS on both builds. Output went from 37 to 39 FPS. I haven't measured a full drive across the city. F3 shows both numbers.

## Preparation and troubleshooting

The Windows runtime uses Vodka Continued 1.1.3 with selected 1.1.4 fixes, the Project Mandy launcher and trainer. The first run prepares all known recorded pipelines. New areas can still need shaders. Later starts reuse compatible entries. Changing the driver or graphics settings can cause more work. Leave the caches alone between runs.

The launcher checks the shipped display catalogs for your build. The trainer still checks which actions work on the current character. If a file is missing or damaged, extract a fresh copy of the ZIP before troubleshooting your save.

**Logs.** the launcher's right panel shows a live log under **Logs**, with errors marked `ERROR`. It starts with a short system check (Windows version, GPU, portable `Data` files, writable user folder, game folder). **Copy logs** puts the full report on the clipboard so it can be pasted into an email or issue. **Export logs…** saves it as a text file, including the newest game session's log files. **Open log folder** opens the folder where logs are kept. If the launcher cannot start at all, it shows an error dialog and writes `launcher-startup-error.log` to `%LOCALAPPDATA%\ProjectMandy` (or beside the exe). Check a report for personal paths before sharing it publicly.

**Missing saves.** ProjectMandy keeps its own profile under its storage folder. On the first Preload/Launch with an empty profile it copies the newest saves it finds from other LARP-family setups. The log line starting `Save pickup:` says which. If it picked the wrong one, or you already had ProjectMandy saves, use **Import saves / SaveGarage...** (or Browse folder... for a `7952987A` folder it did not find). Every import backs up the saves it replaces under `save-backups`.

If setup fails, use the launcher's reported log/error and [known issues](docs/KNOWN_ISSUES.md). Missing local definitions, unsupported executable identities and unresolved item mappings need their actual dependency resolved. Do not download somebody else's private binding tables or overwrite saves to bypass an error. Native and measured frame-generation output are distinct. Requested 2× generation is not a measured FPS claim.

## How setup gets its information

Display names, model keys, variants and categories ship in reviewed tables. The first run downloads licensed binding definitions and checks compatibility locally. An item showing up in a list doesn't mean the current character can wear or use it. See the [metadata guide](docs/NATIVE_BINDING_PREPARATION.md) and [notices](NOTICE.txt).

## Release contents and source

The portable has **one entry point, ProjectMandy_Launcher.exe, beside Data/**. The game runtime is `Data/app/bin/ProjectMandy.exe`. Its backend, addon, private Python runtime, component notices, versions and hashes are included. Mutable data defaults to `%LOCALAPPDATA%/ProjectMandy`. `PROJECTMANDY_DATA_DIR` selects another single storage root.

The release includes a framework source ZIP and a matching runtime/core corresponding-source ZIP, plus checksums. This repository is the reviewed framework snapshot, not our private development history or generated user data. Source-only users build the components listed in the [build guide](docs/GETTING_STARTED.md). They still need compatible external dependencies.

The public portable uses translated shaders without the private replacement pack. That is an explicit packaging choice. Performance and visual parity with development configurations are not promised. See the [shader policy](docs/TRANSLATED_SHADER_POLICY.md).

## Creator preview for Mandy SDK 0.1.0

Build against typed, versioned actions instead of copying trainer internals. The preview includes a Python client, correlated operation receipts, scoped permissions, a game-free simulator and an inert declarative package format. Packages install disabled and require explicit permission approval before a run. Pending actions are observed by their original ID, never automatically repeated.

Start with the [creator quickstart](docs/sdk/CREATOR_QUICKSTART.md), [API reference](sdk/API_REFERENCE.md) and [original starter recipe](examples/creator-starter/README.md). The starter runs without game files and demonstrates a synthetic panel, catalog, scene, events and ownership cleanup. It is a simulator example, not a screenshot or claim of live scene editing.

The live adapter is deliberately smaller than the simulator. Its capability report identifies what the connected process actually supports. Simulator-only capabilities remain unavailable. This is an alpha API, not a general-purpose Lua runtime or completed mission editor.

## License and source

ProjectMandy maintains its own launcher, trainer/action architecture, ownership cleanup, preparation tools and creator SDK. Required attribution and component provenance are retained in [NOTICE.txt](NOTICE.txt) and the release notices. The companion corresponding-source archive covers the modified backend and bundled GPL components. We do not claim third-party work as our invention or imply endorsement.

Authored ProjectMandy code is GPL-3.0-or-later. Third-party components retain their terms, including separately licensed GPU/system runtimes. Interoperability identifiers apply to specific builds.

## Build and extend

The [self-hosted website](site/README.md) includes a ready-to-build static page and
Nginx Proxy Manager deployment guide for projectMandy.com. Hosting uses no game
files, accounts, analytics or application backend.

[Setup/build guide](docs/GETTING_STARTED.md) | [Public packaging](docs/PUBLIC_PORTABLE_PACKAGE.md) | [Native setup](docs/NATIVE_BINDING_PREPARATION.md) | [Typed demos](marketing/scripts/README.md)

Contribute clearer names and controls, original scripts, adapter work, bug fixes or reproducible reports. Nonprogrammers can help with documentation and creative ideas. Please exclude game files, native/catalog dumps, private logs and saves from public issues.
