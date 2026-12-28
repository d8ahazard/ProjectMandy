# Body shape

Character > Body shape adds body-control sliders (fat, muscle and shape per body
part, plus all-fat and all-muscle) and a body size slider for Jason and Lucia,
including Lucia shown as Mandy or Vicki. Each lead keeps its own sliders. Values
are written on top of the character's own values, and Reset restores them.

It is experimental. It needs `PROJECT_MANDY_EXPERIMENTAL=1`, a current feature
qualification with `body_shape_verified`, and the host's exact build and byte
checks of the entity lookup, its resolver and the body-control setter. Every
write reads the current value first, is made in its own SEH frame, and is read
back afterwards; a fault switches the feature off for the session.

Not ported: face shape, clothes fit, bounce and the standing-height fix. They
patch game code and rewrite the skeleton from game threads, which this project's
read-before-write, read-back safety model does not cover. Without the standing
fix, large body sizes may bend the knees.

Status: CPU-tested with fakes only. Not tested in the game.

## Credits

- Method: the Modmee Character Editor by Modmee (GPL-3.0-or-later), used with its
  author's permission. <https://github.com/Modmee/modmee-character-editor>
- Built on the research and data of **KLVS and Z-ROX** (GPL-3.0-or-later). The
  body-control store chain and setter are theirs. Their notice requires every
  work derived from it to credit "KLVS and Z-ROX" visibly; this document and the
  trainer's About page do so.
- Body-control names: SixNG by holdmysocks (GPL-3.0), the library behind OpenVI
  by TheoBIET.
- Port reference: Kerosene's Body Shape (MIT, Copyright (c) 2026 ACDevkit and the
  Kerosene contributors).
