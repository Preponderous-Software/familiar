# Architecture

Familiar is built the way the other Preponderous games on Strata are built, and most of its
structure is copied from them on purpose (see [Reused](#reused)).

## Layers

| Layer | Directory | Depends on | What it is |
|---|---|---|---|
| Rules | `src/sim` | nothing | The town's layout, walking and climbing, the clock, and (from M2) everything that happens in the night. Deterministic: no engine, no clocks, no `std::sin` |
| Geometry | `src/bridge/geometry.*` | rules | The town as triangle meshes and a terrain grid, built from the same layout the rules use |
| Scene | `src/bridge/scene.*` | geometry, Strata | Uploads the meshes and keeps the changing ones (gates, figures, lanterns) in step with the world |
| Play | `src/play` | scene, Strata | The camera, the sky, the lights, the HUD, input and the game session |
| Saves | `src/save` | rules | A checksummed, versioned save format, written atomically and read back before it replaces anything, with the previous save kept (see [Saves](#saves)) |
| Sound | `src/audio` (M5) | rules | Cues and ambience from the world (`cues.*`), a synthesiser that makes every sound from nothing (`synth.*`), and a miniaudio device (`device.*`, the only part that touches one; silent when there is none) |
| Apps | `app/` | play | `main.cpp` (desktop: play, `--tour`, `--autopilot`) and `web_main.cpp` (browser, with IndexedDB saves) |

The rules build and test without a GPU in seconds (`-DFAMILIAR_WITH_STRATA=OFF`). CI builds them
on Linux and Windows and runs the tests on both.

```mermaid
flowchart TD
    subgraph apps["app/"]
        main["main.cpp<br/>desktop: play, --tour, --autopilot"]
        webmain["web_main.cpp<br/>browser, IndexedDB saves"]
    end
    subgraph play["src/play (familiar_play)"]
        session["session<br/>input, HUD, autosave"]
        view["view<br/>camera, sky, lights, text"]
    end
    subgraph bridge["src/bridge"]
        scene["scene<br/>meshes kept in step"]
        geometry["geometry<br/>town as triangles"]
    end
    sim["src/sim (familiar_sim)<br/>town, world, doors, npc, cat, craft,<br/>ways, notebook, autopilot, math.h"]
    save["src/save (familiar_save)<br/>save.cpp, sha256.h"]
    audio["src/audio<br/>cues, synth (familiar_audio)<br/>device + miniaudio (familiar_sound)"]
    strata[["Strata engine<br/>(fetched at a pinned commit)"]]
    tests["tests/ (no GPU)"]

    main --> session
    webmain --> session
    session --> view
    session --> scene
    session --> save
    session --> audio
    scene --> geometry
    scene --> strata
    view --> strata
    geometry --> sim
    save --> sim
    audio --> sim
    tests --> sim
    tests --> save
    tests --> audio
```

*The module map. Arrows point at what a part depends on. Only `src/play` and `src/bridge` touch
Strata; the rules, saves and sound cues build and test without a GPU.*

### The rules and the renderer

The rules never see the engine. Each frame the session turns keys, the mouse or the touch stick
into one `Input`, the rules advance the `World` by whole ticks, and the drawing side reads the
World back:

```mermaid
sequenceDiagram
    participant P as Player (keys, mouse, touch)
    participant S as play::Session
    participant R as Rules (src/sim)
    participant B as Scene (src/bridge)
    participant E as Strata
    P->>S: key, look, stick, tap
    loop each tick (30 a second)
        S->>R: tick(world, input)
        R-->>S: World (deterministic)
    end
    S->>B: sync(world): gates, figures, lanterns, spirits
    S->>E: camera, sun, lights, HUD text
    B->>E: meshes
    E-->>P: a frame
```

*The rules are the whole game; the rest draws it and plays its sound. That is why the tests and
`--headless --autopilot` can play the whole night on nothing but `src/sim`.*

![The desktop game at night: Elm Street with porch lights, the HUD on the left](docs/images/tour-desktop-street.jpg)

*What the renderer makes of the World: the desktop build at 960×540, from the headless tour.*

## Determinism

The rules are compiled without fused multiply-adds (`-ffp-contract=off`, `/fp:precise`) and use
their own sine, cosine and arctangent built from `+ - * /` (`src/sim/math.h`), so the same inputs
give bit-identical worlds on every compiler. `fingerprint()` hashes the whole `World`; tests pin
the fingerprints of scripted runs and of the autopilot's playthrough.

## The night's clock

The World's clock is `tick`, 30 a second; a game minute is 90 ticks (one every three seconds of
play), from 5:20 pm (`kStartMinute`). Everything that changes with the hour (the sun, porch
lights, the children, the spirits, Nana's walk) is a function of `tick` and the World, never of a
wall clock, so a save holds the whole night in one number.

```mermaid
timeline
    title 31 October 2026 in Hollowell (sim/world.h, sim/doors.h, sim/craft.h)
    5:20 pm : tick 0 : costume on Nana's walk
    5:35 pm : children out
    5:44 pm : sunset : porch lights brighten
    6:14 pm : end of civil twilight : properly dark
    9:00 pm : porch lights off : trick-or-treating ends
    10:30 pm : Nana walks up Lantern Hill
    about 10:46 pm : moonrise
    midnight : the church clock strikes twelve : Smoke goes home, if all is ready
```

![The night in four stops from the headless tour: Nana's porch at dusk, Elm Street after sunset, the churchyard as the cat, and Smoke going home at midnight](docs/images/night-timeline.jpg)

*The same night at four ticks, rendered by `familiar --headless --tour`.*

## Saves

A save is `FAMILIAR`, a format version, the payload's length, the World field by field
(little-endian, arrays with their length), and a SHA-256 over all of it. Nothing in a save is
trusted until the checksum matches, every read is bounds-checked, and a world that could never
happen (an unknown costume, a door answered in the future) is refused even with a good checksum.
`decodeSave` either fills the whole World or leaves it untouched.

```mermaid
flowchart TD
    w["World"] --> enc["encodeSave<br/>FAMILIAR · version · length · fields · SHA-256"]
    enc --> rb{"decodes back?"}
    rb -- no --> stop1["refuse to write"]
    rb -- yes --> tmp["write familiar.save.tmp,<br/>read it back byte for byte"]
    tmp --> cur{"current familiar.save<br/>still good?"}
    cur -- yes --> prev["keep it as familiar.save.prev"]
    cur -- no --> dmg["set it aside as<br/>familiar.save.damaged"]
    prev --> mv["rename .tmp to familiar.save"]
    dmg --> mv
    load["load"] --> c1{"familiar.save<br/>checksum and World valid?"}
    c1 -- yes --> ok["Loaded your save."]
    c1 -- no --> c2{"familiar.save.prev valid?"}
    c2 -- yes --> okp["Your latest save was refused (why).<br/>Loaded the one before it."]
    c2 -- no --> none["refused, with the reason;<br/>a new night"]
```

*Writing (top) never replaces a good save with a bad one; loading (bottom) falls back to the save
before. In the browser the slot is `/familiar-save/default` on IndexedDB (IDBFS), flushed after
each save and when the page is hidden.*

![The browser game after a reload with its latest save damaged: the message says the save was refused and the one before it loaded](docs/images/save-refused.jpg)

*The fallback in the browser: one byte of the latest save flipped, then a reload.*

The format only grows. A new version adds fields at the end, read when the save's version has them
and left at a new night's defaults when it does not; `tests/fixtures` keeps saves from every
version. `tests/test_save_compat.cpp` pins what each one loads to and re-encodes as, and
`tests/test_saves.cpp` checks what each holds and plays on from the autopilot's moments to
midnight. A save from a newer Familiar
is refused, never half-read. `save.cpp` checks `sizeof(World)` at compile time, so a field added
to the World without a place in the save stops the build.

The autopilot (`src/sim/autopilot.*`) decides each tick's input from the World alone, so a
playthrough saved and loaded at any tick ends on the same pinned fingerprint as one that never
stopped; the tests do exactly that, and CI's headless run does it through the save slot on disk.
It plays the whole night: what to do next is the first thing undone in a fixed order (see
`autopilot.h`), and it walks a fixed graph of the town's ways (the street, the side passages, the
cat's way over Mr. Hale's fence and through the hedge gap, the bridge and the hill path), steering
for a point a little along the stretch of the shortest way that leaves the least to walk and that
it can walk straight onto. The tests check that every stretch can be walked by the body it is for.

## Wayfinding

The HUD's NEXT line and its marker come from `tonightStep()` (`src/sim/craft.cpp`): the line's
text, the place it names (`at`, where the marker is drawn) and where to stand for it (`stand`: a
door's doorstep, a lantern's spot). For the cat looking for Smoke, the place is a few metres on
along her paw prints from the nearest of them, so the marker leads along the trail and never back
to the herb bed. `wayfind()` (`src/sim/ways.*`) then decides where the marker points: at the place
itself when Wren (or the cat) can walk straight to `stand`; otherwise at the furthest place on the
shortest way there that she can walk straight to now, over the same graph of the town's ways the
autopilot walks (the street, the front walks, the side passages, open gates, the bridge, the hill
path). So the marker goes round a house's side wall, a fence without a gate, and the creek, and
its distance is the distance by the ways. The view (`src/play/view.cpp`) draws it: a "v" over the
place, a "^" or "v" at the top or bottom edge when it is ahead but out of view, or an arrow at the
side by its bearing, kept clear of the HUD. `tests/test_ways.cpp` follows the marker step by step
and checks that it gets there.

```mermaid
flowchart LR
    W[World] --> TS["tonightStep()<br/>text, at, stand"]
    TS --> HUD[NEXT line]
    W --> WF
    TS --> WF["wayfind()<br/>straight walk to stand?"]
    G["town's ways<br/>(sim/ways.cpp graph)"] --> WF
    WF -- yes --> AT[aim at the place]
    WF -- no --> WP["aim at the furthest waypoint<br/>in a straight walk: gate, walk, bridge"]
    AT --> M["marker: v over it,<br/>^ / v at the edge, or < >"]
    WP --> M
```

## The town and climbing

`src/sim/town.*` holds one fixed layout. Every solid thing is a `Solid`: a box or an upright
cylinder from the ground up to a top that is flat or a gable roof. A body may step onto a solid
whose top is no more than its climb above its feet (Wren 0.5 m: a porch, not a fence; the cat
1.6 m: a fence or a rain barrel, then a shed from the barrel, then a roof from the shed), and stands
on the highest solid it overlaps. Anything taller stops it. Gaps are just gaps: the hedge's gap is
narrower than Wren and wider than the cat. Gates are solids that stop counting once opened.

## The cat

`src/sim/cat.*` holds the rest of what being a cat changes (M3). A cat cannot carry the candy bag,
so it stays where Wren changed (`World::bag`) until she picks it up, by changing back beside it or
with E; Wren cannot trick-or-treat without it, and a cat at a door only gets a treat for the kitty.
Mr. Hale's gate and the lychgate open only from the inside, with E as a cat within reach of the
latch. The spirits (three in the churchyard and the lamplighter on the hill path) are, like the
children, a function of the clock alone; only the cat sees them, and `World::spiritsSeen` records
each one she has met. They are the game's fairy tale, labelled as such on the page, and gentle,
per the [sensitivity notes](RESEARCH.md#sensitivity-notes).

## Reused

| From | What |
|---|---|
| [Atman](https://github.com/Preponderous-Software/atman) | The layering, `math.h` (deterministic trig), the village-style layout and collision, the tick/Input/fingerprint pattern, the HUD with its NEXT line and bearings, doorway lamps as point lights, the real sun from date and place, the synthesised sound, the save format, the browser shell with touch controls and IndexedDB saves, CI and the play script |
| [Kindling](https://github.com/Preponderous-Software/kindling) | The save format Atman took from it (magic, version, length, payload, SHA-256), the headless tour and autopilot playthrough with pinned fingerprints, the release workflow |
| [Strata](https://github.com/Preponderous-Software/strata) | The engine: terrain tile, static and unlit meshes, translucent meshes for spirits, point lights, the solar position, overlays and text, the drive channel for test harnesses |
