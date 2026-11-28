# Sort, the pixel sorting engine

Sort is the Zrno menu's fifth engine. It sorts the pixels of the photo
along its rows or columns, so parts of the picture smear into streaks of
graded colour, as in glitch art. It picks runs of neighbouring pixels by
their brightness and puts each run in order. Every pixel of the photo is
kept and only moved, so the colours stay the scene's own.

<p align="center">
  <img src="img/examples/sort-hue.jpg" width="250" alt="A concert stage in coloured haze, the haze smeared sideways into yellow and violet streaks sorted by hue">
  <img src="img/examples/sort-shimmer.jpg" width="250" alt="The same stage with the lights and haze broken into a fine sideways shimmer between edges">
  <img src="img/examples/sort-curtain.jpg" width="250" alt="The same stage with the lit haze hanging down from the lights in curtains sorted by saturation">
</p>

## Using it

Zrno menu → **Engine** → Sort. The menu then shows the engine's rows:

| Row | Values | What it does |
| --- | --- | --- |
| Direction | Right, Left, Down, Up (Down) | Sorts along the rows (Right, Left) or the columns (Down, Up). The bright end of each streak points this way. |
| Sort by | Brightness, Hue, Saturation (Brightness) | Puts each run in order of brightness, of hue (red, yellow, green, cyan, blue, magenta) or of colour strength. |
| Range | Highlights, Shadows, Midtones, Edges (Highlights) | Picks the pixels that are sorted. Edges sorts everything, and a run stops where the brightness jumps sharply, so outlines stay in place. |
| Amount | Low, Mid, High, Max (Mid) | Sets how much of the photo is sorted. Each step takes in more tones, or with Edges lets a run carry over stronger edges. |
| Length | Short, Medium, Long, Full (Long) | Sets how long a streak can be. Short, Medium and Long are about 96, 384 and 1536 pixels at L, and each streak is up to half shorter or longer than that, so the ends are ragged. Full lets a streak run as far as the range allows. |

Amount and Length stop at their ends. The other rows wrap round.

The tones each Amount sorts, in the brightness of a pixel from 0 to 255:

| Range | Low | Mid | High | Max |
| --- | --- | --- | --- | --- |
| Highlights | 200 and up | 168 and up | 136 and up | 104 and up |
| Shadows | up to 56 | up to 88 | up to 120 | up to 152 |
| Midtones | 96 to 160 | 72 to 184 | 48 to 208 | 24 to 232 |
| Edges: a run stops at a step over | 12 | 24 | 40 | 64 |

The streak lengths are different on every shot. The sort is added after
the shot, like the Film effects, so the live view shows the normal picture
and SET on a Sort row does nothing. A shot needs a photo mode, single shot,
4:3 and size L, M1, M2 or S. It takes any My Colors setting, because the
sort only moves pixels and the camera colours them afterwards as usual.

The settings are stored in `CHDK/FILM/SORT.CFG`, and a saved look made in
Sort keeps them ([FEATURES.md](FEATURES.md#saved-looks)). In `LOOKS.TXT`
a Sort look is written with each row's place in its list, counting from 0:

```
Smear|Sort|direction=2 sortby=0 range=0 amount=1 length=2
```

## Some starting points

| Look | Settings |
| --- | --- |
| Melting sky | Down, Brightness, Highlights, Mid, Long |
| Rainbow streaks | Right, Hue, Midtones, High, Full |
| Dragged shadows | Up, Brightness, Shadows, Low, Medium |
| Glitch blocks | Right, Brightness, Edges, Max, Short |

## How it works

The camera's frame stores two pixels in four bytes (U, Y, V, Y), and the
pair shares one colour. Sort moves whole pairs, so a pair never gets a
colour that is not its own and every edge it makes starts on an even
column. Along a row, the two lumas of a pair are also put in the run's
order, so the streaks are smooth to the pixel.

A run is sorted stably: pixels with the same key keep their order, and a
shot comes out the same in the browser as on the camera. Runs of up to 32
pairs use an insertion sort. Longer runs use a counting sort over the 256
keys. Hue comes from a 32 × 32 table over U and V that is built for each
shot, so no pixel needs a divide. The frame is read and written once per
pair: a row is copied into the workspace and back, and columns are
gathered eight pairs wide. The workspace is about 110 KB for an L frame.

Counted in an ARM emulator (`tests/bench_sort_arm.py`), an L shot takes
about 200 to 440 million instructions, depending on the settings. That is
roughly 2 to 5 seconds on the camera before memory stalls. Rows by
saturation are the slowest. On the camera, the first L shots took 3.9 and
4.8 seconds.
