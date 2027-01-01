![Project Mandy](assets/projectmandy-banner.png)

# Project Mandy 1.6.0 Beta

[**Watch the Ambrosia trailer (43 seconds)**](https://raw.githubusercontent.com/d8ahazard/ProjectMandy/main/assets/ambrosia.webp) · [Download the 720p MP4](https://github.com/d8ahazard/ProjectMandy/releases/download/v1.6.0/Project-Mandy-Ambrosia.mp4)

I went to the Ambrosia PD to see how many cop cars I could get in the air with one Force Blast. Stick around for the lightning at the end.

[![A police pickup and patrol car go airborne outside Ambrosia PD](assets/ambrosia/ambrosia.jpg)](https://raw.githubusercontent.com/d8ahazard/ProjectMandy/main/assets/ambrosia.webp)

<details>
<summary>Play the silent trailer here</summary>

![Project Mandy gameplay in Ambrosia, from the police parking lot to the lightning strikes](assets/ambrosia.webp)

</details>

I started this because I wanted to play as Mandy. A few weeks later I'm standing in a bar with invincibility on, trying to figure out how to give one cop five stars and leave the guy standing next to him on duty.

That one's under **F4 > Character behavior > Fun presets > Rogue responders**. Get a couple of cops out of their cars first.

**[Download the Windows portable ZIP](https://github.com/d8ahazard/ProjectMandy/releases/download/v1.6.0/ProjectMandy-v1.6.0-portable.zip)** · [Release notes, source and checksums](https://github.com/d8ahazard/ProjectMandy/releases/tag/v1.6.0) · [PortWatch](https://portwatch-vi.xyz/mods/#projectmandy)

Project Mandy is an open-source Windows launcher and single-player trainer. The ZIP includes the runtime, trainer, Python and catalogs. You supply the game.

![Mandy flying over downtown](assets/screenshots/mandy-flight-downtown.png)

## What can I actually do with this thing?

[Get started](#get-started) · [Cops and NPCs](#cops-and-npcs) · [Health and stats](#health-money-and-story-stats) · [Powers](#flight-and-telekinesis) · [Controls](#menu-and-controls) · [Characters](#characters-and-animals) · [Wardrobe](#wardrobe-and-hair) · [Weapons](#weapons-and-armor) · [Vehicles](#vehicles) · [World](#world-and-travel) · [Launcher](#launcher-and-saves) · [GTAMCP and SDK](#gtamcp-and-the-creator-sdk)

## Get started

1. Back up your saves. Extract the ZIP into a fresh folder. Keep **ProjectMandy_Launcher.exe** beside **Data**. You'll need Windows 10 or 11 x64, an x86-64-v3 CPU, Direct3D 12 and a compatible game installation.
2. Open the launcher, point it at your game folder, pick a preset and click **Launch**. First setup needs internet for licensed definitions. Let the first run prepare all known shader pipelines. Later launches reuse compatible entries. Clothing, hairstyle, model and vehicle names come in the ZIP.
3. **F4** opens the trainer. Navigate with the arrow keys, Enter and Backspace. For actions that need permission, open **Tools > Controls & options > Allow experimental live actions**. Turn on **Wardrobe > Live preview** to try things on as you scroll.
4. **F2** or both stick clicks equip powers. Look at a parked car, grab it with **O** or **Y**, pull it in, aim out over the water and throw it with **U** or **X**.

**New in 1.6.0** · Try [208 named hairstyles](#wardrobe-and-hair), [switch between Jason and Lucia](#characters-and-animals) with one still seated, or connect a local client through [GTAMCP](#gtamcp-and-the-creator-sdk). The body sliders now share reads while you browse. I also fixed the house outfit change that messed up Mandy's face and the switch that left you controlling the other person's Get Up prompt.

## Cops and NPCs

![Two NPCs fighting on the sidewalk outside a shop](assets/ambrosia/brawl.jpg)

**F4 > Character behavior** lets you decide who starts the fight and who gets the stars. Those are two separate decisions. That's where this gets fun.

### Three things to try at a crowded bar

| What you want to happen | What to pick |
| --- | --- |
| Start a fight and see who gets reported | Turn on **Character > Health & stamina > Invincible** and **Character behavior > Wanted & heat > Never wanted**. Pick **Fun presets > Everyone berserk**. The game handles reporting. |
| Get the cops involved right away | Pick **Everyone berserk + 5 stars**. When responders arrive, try **Responders berserk + 5 stars** or **Police and military free-for-all**. The free-for-all starts fights without adding stars. |
| Pin your heat on somebody else | Turn **Never wanted** and **Lock wanted level** off. Once you have stars, look at someone **before** opening F4. Choose **Wanted & heat > Transfer Heat**. Check for a locked target or use the nearest eligible person on foot. Your heat clears after the game confirms the handoff. |

### Set up your own mess

- **NPC aggression** targets the person you locked, the nearest person, everyone nearby or just police and military. Choose **Attack** for one order or **Berserk** to keep picking fresh targets for 60 seconds. Pick 1 to 5 stars, then **Raise wanted level**, **Start fights** or **Start fights + wanted**.
- **Fun presets** can also mark one nearby person, give the nearest NPC or the crowd five stars, or send wanted NPCs after the police. **Rogue responders** pairs up responders on foot. One in each pair gets five stars and turns hostile. The other stays on duty.
- **Police behavior** lets you give police, SWAT and military five stars, including vehicle occupants. Target one patrol officer, take nearby responders off duty, disable random police or make police ignore you. **NPC aggression** also has **Remove police status** for selected targets and **Everyone ignores you**.
- **Wanted & heat** shows your stars. Request a level up to the current cap, change the cap or lock the level. **Clear wanted level and search** handles both. Still seeing red stars? Check and clear the police search separately. You can also clear identification icons or hide the clothing, appearance and vehicle indicators individually.
- **Stop and restore roles** ends the orders and restores surviving responders where possible. The fight, injuries and crimes still happened.

For crowd fights, get within **35 metres** of people on foot. Players, mission characters and networked actors are excluded. Dispatch has limited slots and a cop can still decide to stand there looking at you.

## Health, money and story stats

| F4 > Character | What you can do |
| --- | --- |
| **Health & stamina** | **Heal** tops you up once. **Keep health full** tops you up as you take damage. **Invincible** turns on damage protection. Clean blood off your character, refill stamina or turn on unlimited stamina. |
| **Health & stamina > Advanced** | Check the current character and health, pick a health target from **1 to 250**, then apply it. |
| **Classic cheats** | Turn off ragdoll, go invisible or raise run speed to the game's **1.15x** cap. |
| **Money** | Check cash, bank, stash and total. Enter a dollar amount to add, remove, set, spend or deposit. Lock cash and bank balances independently. |
| **Story stats** | Adjust Jason and Lucia's relationship from **0 to 100**. Choose Professional, Hardened, Violent, Psycho or Irredeemable for their criminal profiles. Change strength, cardio and focus where supported. The game still picks when partner scenes play. |
| **Body shape** | Adjust muscle or fat across the whole body, or work on chest, belly and waist, hips, legs, arms and shoulders, back and neck. Shape controls go up to **400%** and overall size to **125%**. Each lead has separate settings and a reset to their original build. |

## Flight and telekinesis

| ![Lightning striking the parking lot](assets/ambrosia/strike.jpg) | ![Flying over the water](assets/ambrosia/takeoff.jpg) |
| --- | --- |
| Lightning Strike | Flight |

Hold jump to climb, let go to coast, tap in midair to dash. Double tap to fly. Steer with the camera, climb, dive and boost. Stop moving to hover. Double tap again to land. You can grab, throw, blast, slam, call down lightning and teleport while airborne.

Under **Character > Movement & powers** you can set jump launch speed, forward push, launch style, climb duration, float, air steering and **1 to 10 dashes per jump**. Neo flight goes from **4 to 60 m/s**. Try the relaxed, lean, dive, normal and velocity poses.

**Telekinesis** works on people, vehicles and loose objects. Pick something up at its current distance, pull it closer or move it farther away. Aim before you throw. Set throw speed from **1 to 50 m/s**, tune arm gestures, remap keys and choose how many contextual prompts you want. **Free movement & camera** gives you noclip, free camera, speed and field of view.

## Menu and controls

These are the defaults. The game's prompts follow your active input device and what you're holding.

| Action | Keyboard | Controller |
| --- | --- | --- |
| Equip or holster powers | F2 | Click both sticks |
| Grab or drop | O | Y |
| Throw while holding, push when empty | U | X |
| Pull closer | N | RB + Y |
| Move nearer / farther | Page Down / Page Up | LB / RB |
| Force Blast | B or apostrophe | LB + X, or X with empty hands |
| Air dash shortcut | Y | LB + RB |
| Force Slam | Semicolon | RB + X |
| Lightning Strike | Backslash | LB + B |
| Jump, dash, fly or land | Space | A |
| Reticle teleport with powers equipped | F11 | LB + Y |
| Animal Charge with powers holstered | F12 | RB + B |

| Key | What it does |
| --- | --- |
| F3 / F9 | Cycle the performance display. Compare rendered FPS with frame generation output. |
| F4 | Open or close the trainer. Arrows move or adjust, Enter selects, Backspace or Esc goes back. |
| F5 / F6 | Override on-foot keyboard and mouse detection / capture or release the cursor. |
| F7 / F8 | Toggle first person / cycle vehicle camera centering on supported profiles. |
| F10 | Open graphics, performance and input settings. |

**Tools > Controls & options** lets you keep steering, braking and accelerating with F4 open. Search fields and key capture take priority while you're typing.

## Characters and animals

**Character > Switch Jason / Lucia** changes who you're controlling. Sit Jason down on the bed, switch to Lucia and walk out of the room. Come back and use the furniture as Lucia. Jason can stay right where you left him.

**Models & animals** lets you put Mandy or Vicki on Lucia, keep the selected look through outfit changes and restore the original model. Browse people and animals by family, search by name, try variants and pin favorites.

| Take the scenic route | Clear the sidewalk |
| --- | --- |
| ![Bald eagle over the city](assets/screenshots/bald-eagle-flight.png) | ![Australian Shepherd on the sidewalk](assets/screenshots/australian-shepherd.png) |
| Try a bald eagle and fly over downtown. | Try **Animal intimidation** as a dog. Nearby pedestrians can flee. |

With powers holstered, use the animal attack and charge controls. Cancel an attack from the menu. Movement, swimming, flight and attacks depend on the animal.

## Wardrobe and hair

| ![Patriot Beer racing jacket](assets/ambrosia/patriot.jpg) | ![Pink faux hawk](assets/ambrosia/faux.jpg) | ![Jason wearing the Costume Party suit](assets/ambrosia/hero.jpg) |
| --- | --- | --- |
| Patriot Beer racing jacket | Hairstyle preview | Costume Party |

| Mandy | Vicki | Colossus |
| --- | --- | --- |
| ![Mandy portrait](assets/screenshots/mandy-portrait.png) | ![Vicki on a rooftop](assets/screenshots/vicki-rooftop.png) | ![Lucia in the Colossus suit](assets/screenshots/colossus-suit.png) |

**Try a cut before you keep it.** In **F4 > Wardrobe > Hairstyles**, scroll and pause on a name to see it on your character. Left and right change variants. Enter keeps it. Back or closing F4 undoes the preview. There are **208 named styles** across the two catalogs, 78 for Lucia, Mandy and Vicki and 130 for Jason, plus 70 extra tied variants. You can change Mandy's or Vicki's hair without replacing the rest of the outfit.

**Build a look.** Search by name or browse garment categories and variants. Try **After hours**, clear just the shorts, highlight a different piece and keep it when it looks right. Undo the last clothing change, clear individual slots or start over. Try **Boardwalk** and **Track day** for two more starting points.

**Save eight outfits** under **Wardrobe > Outfits**. Open **Costumes** for Jason's Costume Party suit or Lucia's Colossus suit with or without the cape and cowl. If Jason's home outfit puts his Induction Cut back, change into regular clothes and step outside.

## Weapons and armor

- Search by name or browse categories, pick a weapon to give and equip, and check what your character actually carries. Check inventory, weapon details and ammunition on the current or selected owned weapon.
- Set a reserve ammo target and refill it. **Unlimited ammo** keeps the reserves coming. **No reload** handles the magazine. Turn them on separately or together.
- Equip owned body armor, refill it, check its protection and browse armor clothing variants. Changing the look of a vest and filling its armor are separate controls.

## Vehicles

![Spawned vehicle on the beach with power prompts](assets/screenshots/mandy-spawned-vehicle.png)

Search **319 named vehicles** by name or class. Spawn one ahead of you, get into the last one you spawned and open **Vehicles > Current vehicle**.

| In the driver's seat | Controls |
| --- | --- |
| Keeping it alive | Repair, wash, fix tires, refuel, turn on infinite fuel or make the vehicle invincible. |
| Getting in and out | Unlock without a key, lock and unlock, open and close all doors, start or stop the engine. |
| Lights | Headlights, high beams, interior lighting and hazards. |
| Driving | Stop, flip upright, hop, boost or toggle gravity. Set forward speed, power and speed limit, or turn the speed multiplier up to **5x**. |
| Customization | Browse the car's mod shop, wheels, tires, liveries and available versions such as police or taxi. Fit, refill or remove nitrous on supported vehicles. |

## World and travel

![Hurricane weather outside Ambrosia PD](assets/ambrosia/hurricane.jpg)

| Late night over the coast | A good spot to come back to |
| --- | --- |
| ![Mandy over the coast at night](assets/screenshots/mandy-night-flight.png) | ![Rooftop above a canal](assets/screenshots/mandy-rooftop-canal.png) |

- **Teleport** to a waypoint, the ground under your reticle, a remembered position or a bookmark. Enter XYZ coordinates or find the ground at XY. Adjust streaming reach and ground wait time, cancel a trip or recover movement after a stuck transition. Distant targets need loaded collision.
- **Time and weather**. Set the hour and minute, freeze time, slow the game down or speed it up. Pick from **33 weather types**, including sea fog, thunder and lightning, tropical storms, hurricanes and a sandstorm. Hold a forecast, roll a random one or hand the weather back to the game. Adjust wind, rain and falling flakes. The snow effect uses hail.
- **Population**. Set traffic, pedestrians and ambient pedestrians separately from **0 to 3x**. Clear a **300 m** radius or keep it clear. Open nearby doors and spawn supported characters under World > Advanced.

## Launcher and saves

**Recommended for this PC** picks a starting point from your hardware. You can also choose Performance at 1080p, Balanced at 1440p or Quality at 1440p. Pick your console profile, resolution, upscaler, input prompts and starting appearance. Choose a preset **before** turning on frame generation. Applying a preset turns it off.

Search graphics settings by name or group. Tune streaming, video memory and RAM budgets, CPU core use and texture caching. Choose input and prompt styles independently. Use **F10** in game to change settings and **F3** to see what made a difference.

This version includes selected Vodka Continued 1.1.4 changes to frame pacing, GPU waits and frame generation. On an RTX PRO 5000 at 1080p with FSR Quality and 2x generation, a 30-second stationary comparison measured 19 median rendered FPS on both builds. Output went from 37 to 39 FPS. When you share numbers, include both rates, the GPU, settings and what you were doing.

**Bring your saves over.** An empty profile can pick up the newest local saves from LARP, Vodka, Darner, VIctory or an earlier Project Mandy setup on first Preload or Launch. Check the **Save pickup** line in Logs. To choose a different save set, close the game and open **Import saves / SaveGarage**. Browse to your `7952987A` profile folder or import a compatible decoded SaveGarage export into a prepared profile with a valid local slot. Imports back up the saves they replace under `save-backups`. [Save import guide](docs/SAVE_IMPORT.md)

**Logs** includes a system check, launcher events and the latest session. Copy the report, export it or open the log folder. Check for personal paths before sharing. If the launcher can't open, look for `launcher-startup-error.log` in `%LOCALAPPDATA%\ProjectMandy` or beside the executable. [Setup and troubleshooting](docs/GETTING_STARTED.md) · [Known issues](docs/KNOWN_ISSUES.md)

## GTAMCP and the creator SDK

I got tired of rebuilding the trainer just to see what the game was doing. **Advanced > GTAMCP** connects a trusted local MCP client to the running game. Search actions, inspect current state, navigate F4, poll commands and call supported functions. Try checking your speed before and after a dash. It's off by default. Use a separate save for experiments. [GTAMCP setup](docs/GTAMCP.md) · [Live console](docs/LIVE_CONSOLE.md)

**Mandy SDK** includes a Python client, versioned actions, permissions, operation receipts and a game-free simulator. Try the starter panel, browse its catalog and run a recipe. Use the live capability report to see what the current session supports. [Creator quickstart](docs/sdk/CREATOR_QUICKSTART.md) · [API reference](sdk/API_REFERENCE.md) · [Starter recipe](examples/creator-starter/README.md)

## Release contents and source

The portable includes the launcher, runtime, trainer, Python, translated shaders, reviewed display tables and notices. First setup downloads licensed definitions and checks them locally. New areas, driver updates and graphics changes can require more pipeline work. Keep compatible caches between sessions. Game files, private replacement shaders and saves stay out of the ZIP.

The runtime runs from `Data/app/bin/ProjectMandy.exe`. User data defaults to `%LOCALAPPDATA%\ProjectMandy`. Set `PROJECTMANDY_DATA_DIR` to choose a different storage root. [Metadata guide](docs/NATIVE_BINDING_PREPARATION.md) · [Shader policy](docs/TRANSLATED_SHADER_POLICY.md)

The [release](https://github.com/d8ahazard/ProjectMandy/releases/tag/v1.6.0) includes the framework source, matching runtime and core source archive, and SHA-256 checksums. Project Mandy code is GPL-3.0-or-later. ScriptHook VI provides the native integration. Third-party components retain their licenses. See [credits and component notices](NOTICE.txt).

[Build guide](docs/GETTING_STARTED.md) · [Public packaging](docs/PUBLIC_PORTABLE_PACKAGE.md) · [Typed demos](marketing/scripts/README.md) · [Self-hosted site](site/README.md)

If you get a good shot of the cops going after each other, [show me](https://github.com/d8ahazard/ProjectMandy/discussions). A star helps people find the project. Please keep game files, saves, private logs and data dumps out of public issues.
