# Known limitations

## Hairstyles in 1.6.0

Jason's home outfit can replace a preview or a confirmed cut with his original hair. In the same room, Zigzag Cornrows stayed on after a trip outside put Jason back in his regular clothes. The studio leaves clothing changes made by the game alone. Preview, keep and undo have been tested on a subset of styles. Check for clipping on your chosen model. Save reload persistence remains unverified.


Read the [feature matrix](FEATURE_STATUS.md) before treating a menu entry as
proof that a particular model, item or scene works.

- **Startup in 1.5.0** checks bundled display catalogs. If an integrity check fails, extract the complete release into a fresh folder. Pressing Enter won't fix a missing catalog. First-time shader preparation is separate and may take several minutes.
- **Character behavior** can request stars for nearby NPCs. It can't force dispatch to accept every crime, guarantee a successful transfer or prevent every arrest. Officers can ignore hostile peers. Restoring roles won't heal injuries or erase all incidents.

- **Models:** generic animals/NPCs use actor creation and control handoff. Some
  registered bodies lack components needed by normal behavior and can crash
  when created. Known failures are blocked by local metadata before spawning
  and retained under Advanced / Unavailable models. Unknown compatibility is
  experimental. Attacks, swimming, bird controls, wanted response, outfits and
  story continuity need model-specific evidence.
- **Mandy/Vicki:** bounded appearance results do not cover every costume, clone,
  cutscene, skeleton or story actor. Persistence cannot manufacture compatibility.
- **Targeting:** latest handle/range changes need matching live acceptance.
  Maximum range does not force distant collision/physics to stream. Waterborne
  boats need representative checks. Static scenery, networked entities, attached
  vehicles and absent physics can refuse selection. Reticle color is a status cue.
- **Powers:** blast samples are bounded. A submitted impulse is not observed
  motion. Jump, dash, steering and hop are separate.
- **Neo flight** is experimental. With powers equipped, hold Space or A to
  climb, then release to coast. A single tap in the air dashes after the
  300 ms double-tap window. Double tap to fly or drop. Release the movement
  controls to hover. Reticle targeting brakes the mover and a successful
  teleport hands movement back to travel. Mode 3 leans and banks the body
  and requests trailing hand positions. Arm gestures and grabs take priority.
  Mode 4 is the default. It levels the torso at rest, keeps heading and trailing hands, and limits tilt in motion. Mode 3 retains full lean but the motor can snap upright. Hover floats 6 cm either side
  of a fixed height. Aiming pauses the vertical motion. The approach levels
  the body and limits descent with measured clearance before releasing it
  to game gravity. Verify the transitions over slopes and roofs in game.
  Mode 1 keeps placement without the lean. Mode 2 requests the existing
  skydive task. No standalone jetpack clip or per-bone lock is verified.
  Check shoulder, neck, arm and leg alignment in game. Obstruction braking
  reacts to lost motion and cannot guarantee collision against thin objects.
- **High jump:** during a jump the game's animation ignores upward speed, so real
  super jump height comes from moving the player up while the jump is held.
  The script host occasionally abandons one of those moves (logged as a faulted
  `SET_ENTITY_COORDS_NO_OFFSET`). The climb then stops without retrying, and in
  one test session the game crashed about 2.5 seconds after repeated abandoned
  moves. Turn **High jump** off in Movement & powers for a safe jump of about 2.5 m.
  Air dash speed and power arm gestures still need in-game confirmation.
- **Mandy appearance:** in some sessions the hair can switch between styles for a
  moment while the appearance is reapplied.
- **Clothing/inventory:** some labels/mappings are unresolved. Presence does not
  establish ownership, fit or carrying compatibility. Identity/hair protection
  and correlated cleanup remain in force after failures.
  Prepared preview catalogs contain individually checked streaming observations,
  not a complete simultaneous registry generation. Changed rows and their
  dependent mappings remain unresolved. Every application still needs fresh
  session qualification.
- **Travel:** a building may lack a usable interior. Collision, mission and actor
  state can refuse a move. Verify released freeze/focus and actual movement;
  never resend an uncertain operation merely because it timed out.
- **Resources:** successful setters do not qualify every damage/sprint/fire/reload
  scenario. Heart/focus/max-stat changes without verified contracts are unavailable.
- **Saves:** import uses private copies, a local template, staging and backup.
  Container checks do not establish cross-build script/schema compatibility or
  arbitrary progression editing. Preserve the original export.
- **Input:** F4 is the single standalone trainer. The native Settings experiment
  is retired. Custom runtime bindings may conflict. Native animal-action glyphs
  remain unqualified. Fallback hints must not invent flight/attack controls.
- **Setup:** public packages include reviewed name/hash display mappings, while excluding game assets, saves, process-bound catalogs and binding tables. First setup downloads pinned licensed NativeDB metadata, checks local handlers and prepares indexes. Some features still depend on the current game build. Unresolved catalog entries remain incomplete. Internet is required for the first metadata download. Component notices and corresponding source are included with the release.
- **Shaders:** the public build uses translation without the private replacement pack. Five observed compute translations currently reject descriptor-as-data reads. Affected rendering effects may be missing. Rendering/performance parity with the private pack is unqualified. Initial compilation may be lengthy. Preserve compatible cache entries. New content can add pipelines later.
- **HUD minimap:** slow or incomplete native minimap tile loading is still under investigation. The integrated radar-layout fix applies to experimental ultrawide placement. It is not a verified normal-aspect loading fix. Generated-frame HUD smearing, radar placement and tile streaming are separate issues.
- **Performance:** hardware, runtime, driver and workload determine FPS. Native
  and actual output can differ. Check the F3 display for measured output.
  No FPS target is promised.

Historical evidence applies to its recorded build. Release claims must match the
final source/artifact identity and checks actually performed.
