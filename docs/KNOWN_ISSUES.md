# Known limitations

Read the [feature matrix](FEATURE_STATUS.md) before treating a menu entry as
proof that a particular model, item or scene works.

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
  motion. Jump, dash, steering and hop are separate; persistent flight is unavailable.
- **Clothing/inventory:** some labels/mappings are unresolved. Presence does not
  establish ownership, fit or carrying compatibility. Identity/hair protection
  and correlated cleanup remain in force after failures.
  Prepared preview catalogs contain individually checked streaming observations,
  not a complete simultaneous registry generation. Changed rows and their
  dependent mappings remain unresolved; every application still needs fresh
  session qualification.
- **Travel:** a building may lack a usable interior. Collision, mission and actor
  state can refuse a move. Verify released freeze/focus and actual movement;
  never resend an uncertain operation merely because it timed out.
- **Resources:** successful setters do not qualify every damage/sprint/fire/reload
  scenario. Heart/focus/max-stat changes without verified contracts are unavailable.
- **Saves:** import uses private copies, a local template, staging and backup.
  Container checks do not establish cross-build script/schema compatibility or
  arbitrary progression editing. Preserve the original export.
- **Input:** F4 is the single standalone trainer; the native Settings experiment
  is retired. Custom runtime bindings may conflict. Native animal-action glyphs
  remain unqualified; fallback hints must not invent flight/attack controls.
- **Setup:** public packages include reviewed name/hash display mappings, while excluding game assets, saves, process-bound catalogs and binding tables. First setup downloads pinned licensed NativeDB metadata, validates local handler identities and prepares local indexes. This covers metadata availability, not universal feature qualification. Unresolved catalog entries remain incomplete. Internet is required for the first metadata download; component notices and corresponding source are included with the release.
- **Shaders:** the public build uses translation without the private replacement pack. Five observed compute translations currently reject descriptor-as-data reads; affected rendering effects may be missing. Rendering/performance parity with the private pack is unqualified. Initial compilation may be lengthy; preserve compatible cache entries. New content can add pipelines later.
- **HUD minimap:** slow or incomplete native minimap tile loading is still under investigation. The integrated radar-layout fix applies to experimental ultrawide placement; it is not a verified normal-aspect loading fix. Generated-frame HUD smearing, radar placement and tile streaming are separate issues.
- **Startup:** preparation retains one game process. Normal player selection/loading may be needed before item databases register. F4 and independent powers initialize separately from catalogs and still require their current-process capability checks. Pending or failed catalogs disable only their dependent browsing/actions; the game and base trainer stay available. No automatic restart is performed.
- **Performance:** hardware, runtime, driver and workload determine FPS. Native
  and measured generated output differ; an FG multiplier is not a measurement.
  No FPS target is promised.

Historical evidence applies to its recorded build. Release claims must match the
final source/artifact identity and checks actually performed.
