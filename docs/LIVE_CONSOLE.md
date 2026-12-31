# Live trainer console

Run this from the source checkout against a local development game with a current qualification state file. Set `$state` to that game's private JSON path and `$bindings` to the matching local bindings file. Keep both outside the repository.

```powershell
python tools/live_game.py --state $state --enable --bindings $bindings
python tools/live_console.py --state $state
```

The prompt stays open between commands. Use `exit` to leave it. You can also repeat `-c "command"` or pipe one command per line for JSON Lines output. Run only one sender at a time. The original game process and creation time must still match. When finished, run `python tools/live_game.py --state $state --disable` to stop any pulse and remove the opt-in profile.

## Trace a handoff

```text
observe
show input_capture
read player GET_ENTITY_SPEED
read partner IS_PED_WALKING
watch 5 250 observe
input INPUT_MOVE_UD
```

In a disposable session on clear ground with both actors present, use `motion INPUT_MOVE_UD -0.85 525` to send one movement pulse. It records one axis sample, waits for release and reports both displacements in meters. The sample may arrive after release. Compare the same command first with both actors standing and then after switching away from a seated actor. Check that the former actor kept the pose and that the incoming player can walk and owns the interaction prompts. Small coordinate changes can come from animation. A submitted pulse alone proves nothing about gameplay.

The bed under investigation returns no ordinary scenario point. In the seated Jason test, Lucia became the current player and Jason stayed in place. Neither moved during the movement test. Get Up still affected Jason in user testing. The experimental story wrapper has also crashed in seated tests. Keep it out of normal F4 use.

## Explore the running game

```text
fields
find weather
find wanted
find gravity
find weapons.give
find INPUT_MOVE
find GET_ENTITY_SPEED
show rows
show police_heat
watch 4 500 show input_capture
```

`find` searches literal menu IDs and labels in the local source, the current row snapshot, status keys and the session's registered controls and actor reads. The source list is incomplete for dynamic IDs and may include disabled features. Inspect the current rows and the response. `show input_capture` requests current status from the trainer, including on every sample in a watch. Use `snapshot input_capture` for the last saved response, which can still show input held after closing F4. `observe`, `input` and `read` ask the running trainer for new data.

## Change the session

Use `page ID` for a menu page, `activate ID` for an action or toggle and `set ID NUMBER` for a numeric row. For example, `activate world.weather.type.am_clear` forces clear weather and `activate world.weather.reset` resumes natural weather. `set wanted.level 2` changes a menu value. The separate `activate wanted.set` requests the actual change. If a menu action returns pending, use `poll` in the same console. Do not repeat a toggle after a timeout.

Use `pulse INPUT_NAME LEVEL MS` for a single registered input, `status` to check it and `stop` to cancel it. Level ranges from -1 to 1 and duration from 16 to 1200 ms. Add more registered controls by repeating `--action INPUT_NAME` when enabling the profile. Enabling replaces the prior selection. The JSON recipe runner in `tools/live_game.py` supports command sequences with waits.

## Memory observations

`memory u8 0` reads the first byte of the verified game image. Use a decimal or hexadecimal relative offset with `u8`, `u32`, `i32` or `f32`. Use `watch 10 100 memory u8 0` for repeated observations. Keep offsets and observations private. This interface does not write arbitrary memory or call unknown functions. New trainer operations outside the current bindings and menu still require implementation and a build.
