# Known limitations

Read the [feature matrix](FEATURE_STATUS.md) before treating a menu entry as
proof that a particular model, item or scene works.

- **Models:** generic animals/NPCs use actor creation and control handoff. Some
  registered bodies lack components needed by normal behavior and can crash
  when created. Known failures are blocked by local metadata before spawning
  and retained under Advanced â†’ Unavailable models. Unknown compatibility is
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
- **Setup:** public packages exclude game assets, saves, prepared catalogs and binding tables. First setup downloads pinned licensed NativeDB metadata, validates local handler identities and prepares local indexes. This covers metadata availability, not universal feature qualification. Unresolved catalog entries remain incomplete. Internet is required for the first metadata download; component notices and corresponding source are included with the release.
- **Shaders:** the public build uses translation without our private replacement pack. Visual/performance parity with that pack is unqualified. An initial v1.3.0 cache rebuild may be lengthy; preserve the resulting compatible cache.
- **Performance:** hardware, runtime, driver and workload determine FPS. Native
  and measured generated output differ; an FG multiplier is not a measurement.
  No FPS target is promised.

Historical evidence applies to its recorded build. Release claims must match the
final source/artifact identity and checks actually performed.
