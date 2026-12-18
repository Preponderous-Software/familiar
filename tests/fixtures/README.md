# Save fixtures

Saves written by earlier formats, kept so that every later version of Familiar is tested against
them. `tests/test_save_compat.cpp` loads each one to a pinned fingerprint and re-encoding, also
through the save slot and as the previous save behind a damaged one; every `.save` here must have a
line in its `kFixtures` list. `tests/test_saves.cpp` checks what each one holds, and plays on from
the `bright-asking` and `home` saves to Smoke's homecoming at midnight. A format change that cannot
read one of these fails the tests.

The `bright-asking` and `home` saves are moments of the autopilot's playthrough as it was at M5,
when it knocked along Elm Street and walked home. Since the M5 follow-up the autopilot plays the
whole night (lighting Nana's lantern first), so those moments are no longer on its way: the tests
check that each format's copy of a moment is the same world, and that the autopilot plays on from
it to the end of the night.

| File | Format | Written by | What it holds |
|---|---|---|---|
| `v1-bright-asking.save` | 1 | `make_save_fixtures` at M5 (2026-10-29) | Seed 1's autopilot playthrough the tick Ms. Bright asks for a trick (tick 626, ghost costume) |
| `v1-home.save` | 1 | `make_save_fixtures` at M5 (2026-10-29) | The playthrough's end: every lit porch visited, home on Nana's porch with 18 candy (tick 2831) |
| `v2-bright-asking.save` | 2 | `make_save_fixtures` after M3 (2026-10-29) | As `v1-bright-asking.save`, with M3's fields (bag in hand, no spirits seen) |
| `v2-home.save` | 2 | `make_save_fixtures` after M3 (2026-10-29) | As `v1-home.save`, with M3's fields |
| `v2-cat-bag-down.save` | 2 | `make_save_fixtures` after M3 (2026-10-29) | Wren became the cat after the Garcias' door, leaving the bag on their doorstep; the cat has seen the reader in the churchyard (tick 210) |
| `v3-bright-asking.save` | 3 | `make_save_fixtures` after M4 (2026-10-29) | As `v1-bright-asking.save`, with M3's and M4's fields |
| `v3-home.save` | 3 | `make_save_fixtures` after M4 (2026-10-29) | As `v1-home.save`, with M3's and M4's fields |
| `v3-cat-bag-down.save` | 3 | `make_save_fixtures` after M4 (2026-10-29) | As `v2-cat-bag-down.save` |
| `v3-witchcraft.save` | 3 | `make_save_fixtures` after M4 (2026-10-29) | After the playthrough: Nana's window lantern lit, an apple carried, the pot stirred once, notebook pages earned (tick 3023) |

Each was written through `writeSave` (so it is exactly what the game writes) by
`tools/make_save_fixtures.cpp`:

```
cmake --build build --target make_save_fixtures
./build/make_save_fixtures tests/fixtures
```

That writes the current format's files. When the format's version is bumped, run it once to add
the new version's fixtures, and never regenerate an older version's: they stand for the saves
players already have. Each new fixture needs a row in the table above and a line in
`kFixtures` in `tests/test_save_compat.cpp`, which fails while a `.save` here has none.
