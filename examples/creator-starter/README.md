# Your first Mandy package

This original example uses invented simulator objects. It needs no game, save,
installation scan, credentials, network or external interpreter dependency.

From the source checkout:

```powershell
python tools/mandy.py demo
python tools/mandy.py demo --execute
```

The first command previews actions. The second creates a synthetic panel and
scene, searches a synthetic catalog, reads a ready event, removes its scene and
panel, then closes its scoped SDK client. The report includes correlated receipts
and cleanup results. Nothing is sent to a running game.

Edit `recipe.json` to change the welcome text or move the original cube and lamp.
Keep the schema/version and stable step IDs. This alpha recipe format is an
ordered list of typed SDK calls, with no arbitrary expressions, loops or code.

Build and inspect a package outside the source folder:

```powershell
python tools/mandy.py package build examples/creator-starter --output "$env:TEMP/creator-starter.mandy.zip"
python tools/mandy.py package inspect "$env:TEMP/creator-starter.mandy.zip"
```

The project file's `include` list is the complete allowlist. The builder generates
checksums in `mandy.mod.json` inside the ZIP; it never modifies your source files.
Building the same inputs produces the same archive bytes. Choose a new output
path for each build; existing archives are never overwritten.

See `docs/sdk/CREATOR_QUICKSTART.md` for local installation and explicit permission
approval. Installing is inert. This example supports the simulator context only;
it does not claim that a live host can place these invented objects.
