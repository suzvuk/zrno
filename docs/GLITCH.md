# Glitch, the glitch art engine

Glitch is the Zrno menu's fifth engine. It breaks the photo in one of five
ways, its modes. Each mode has rows of its own:

| Mode | What it does |
| --- | --- |
| Sort | Sorts runs of pixels along the rows or columns, so parts of the picture smear into streaks of graded colour. |
| Drag | Stretches bands of the picture from one line to a length or to the edge. |
| Bitcrush | Cuts the brightness and the colour to a few levels. Bright tones can wrap round to dark. |
| Split | Slides the colour off the picture, so every edge gets coloured fringes. |
| Blocks | Breaks the photo like a corrupt JPEG: from a few spots on, the rest of the picture slips sideways by whole blocks and takes a colour cast. |

<p align="center">
  <img src="img/examples/glitch-drag.jpg" width="190" alt="A concert stage with the lights and haze stretched down in bars to the bottom">
  <img src="img/examples/glitch-bitcrush.jpg" width="190" alt="A tower with a winged statue against the sky, cut to a few levels, the clouds in stepped grey bands">
  <img src="img/examples/glitch-split.jpg" width="190" alt="The concert stage again, with the colour slid diagonally off the lights">
  <img src="img/examples/glitch-blocks.jpg" width="190" alt="The same stage broken like a corrupt JPEG, the lower part slipped sideways in blocks and cast green">
</p>

Every mode keeps the pixel pairs of the photo whole, so a pair never gets
a colour that is not its own and every edge starts on an even column. The
glitch is added after the shot, like the Film effects, so the live view
shows the normal picture and SET on a Glitch row does nothing. A shot needs
a photo mode, single shot, 4:3 and size L, M1, M2 or S. It takes any My
Colors setting. Where the streaks end, the spots fall and the bands lie is
different on every shot.

## Using it

Zrno menu → **Engine** → Glitch, then **Mode**. The rows below Mode belong
to the mode, and each mode remembers its own. The indicator on the shooting
screen names the mode, for example "Glitch: Drag". Rows marked "stops" stop at
their ends, the others wrap round.

### Sort

<p align="center">
  <img src="img/examples/sort-hue.jpg" width="250" alt="A concert stage in coloured haze, the haze smeared sideways into yellow and violet streaks sorted by hue">
  <img src="img/examples/sort-shimmer.jpg" width="250" alt="The same stage with the lights and haze broken into a fine sideways shimmer between edges">
  <img src="img/examples/sort-curtain.jpg" width="250" alt="The same stage with the lit haze hanging down from the lights in curtains sorted by saturation">
</p>

Sort picks runs of neighbouring pixels by their brightness and puts each
run in order. Every pixel is kept and only moved.

| Row | Values | What it does |
| --- | --- | --- |
| Direction | Right, Left, Down, Up (Down) | Sorts along the rows (Right, Left) or the columns (Down, Up). The bright end of each streak points this way. |
| Sort by | Brightness, Hue, Saturation (Brightness) | Puts each run in order of brightness, of hue (red, yellow, green, cyan, blue, magenta) or of colour strength. |
| Range | Highlights, Shadows, Midtones, Edges (Highlights) | Picks the pixels that are sorted. Edges sorts everything, and a run stops where the brightness jumps sharply, so outlines stay in place. |
| Amount | Low, Mid, High, Max (Mid), stops | Sets how much of the photo is sorted. Each step takes in more tones, or with Edges lets a run carry over stronger edges. |
| Length | Short, Medium, Long, Full (Long), stops | Sets how long a streak can be. Short, Medium and Long are about 96, 384 and 1536 pixels at L, and each streak is up to half shorter or longer than that, so the ends are ragged. Full lets a streak run as far as the range allows. |

The tones each Amount sorts, in the brightness of a pixel from 0 to 255:

| Range | Low | Mid | High | Max |
| --- | --- | --- | --- | --- |
| Highlights | 200 and up | 168 and up | 136 and up | 104 and up |
| Shadows | up to 56 | up to 88 | up to 120 | up to 152 |
| Midtones | 96 to 160 | 72 to 184 | 48 to 208 | 24 to 232 |
| Edges: a run stops at a step over | 12 | 24 | 40 | 64 |

Some starting points: Down, Brightness, Highlights, Mid, Long melts the
sky. Right, Hue, Midtones, High, Full gives rainbow streaks. Right,
Brightness, Edges, Max, Short gives a sideways shimmer.

### Drag

| Row | Values | What it does |
| --- | --- | --- |
| Direction | Down, Up, Right, Left (Down) | Which way the bands are stretched. |
| Bands | Few, Some, Many (Some), stops | How many of the bands are stretched. The bands are of random width, up to a fortieth of the picture. |
| Length | Short, Medium, Long, Full (Long), stops | How far: about 10 to 25%, 20 to 50% or a third to all of the picture, or always to the edge. |
| Start | Middle, Random, Bright (Middle) | Where a band starts to stretch: near the middle of the picture, anywhere, or where the band first turns bright. |

### Bitcrush

| Row | Values | What it does |
| --- | --- | --- |
| Levels | 32, 16, 8, 4 (16), stops | How many levels of brightness are left. |
| Colour | Full, Coarse, Harsh, Grey (Coarse) | How the colour is cut: kept, in coarse steps, in a few harsh steps, or taken out. |
| Wrap | Off, Once, Twice (Once), stops | Doubles the brightness once or twice before cutting it. Tones that pass white wrap round to black, which gives the hard dark blotches in the brightest parts. |

### Split

| Row | Values | What it does |
| --- | --- | --- |
| Amount | Small, Medium, Large (Medium), stops | How far the colour slides: about 12, 32 or 72 pixels at L. |
| Direction | Across, Down, Diagonal (Across) | The blue difference slides right, down or both, and the red difference the other way, so edges get blue and yellow, or red and green, fringes. |

### Blocks

A JPEG stores the picture as small square blocks, one after another along
the rows. When a file is damaged, the decoder loses its place: everything
after the damage comes out shifted along by a few blocks, so the picture
steps sideways down the rows, and its brightness and colour are off. Blocks
does the same to the photo.

| Row | Values | What it does |
| --- | --- | --- |
| Amount | Low, Mid, High, Max (Mid), stops | How many corrupt spots there are: 1, 2, 4 or 7. More spots also smear more single blocks, each repeating its top line down. |
| Size | Small, Medium, Large (Medium) | The size of the blocks: 16, 32 or 64 pixels at L. |
| Colour | Low, Mid, High (Mid), stops | How far the colour and brightness shift at each spot. The shifts add up down the picture. |

The first spot always falls below the top eighth of the picture.

## Settings and looks

The settings are stored in `CHDK/FILM/GLITCH.CFG`. The settings of the
engine's first version, `SORT.CFG`, are read when it is missing. A saved
look made in Glitch keeps the mode and every mode's rows
([FEATURES.md](FEATURES.md#saved-looks)). In `LOOKS.TXT` each row is
written as its place in its list, counting from 0:

```
Smear|Glitch|mode=0 direction=2 sortby=0 range=0 amount=1 length=2
Broken|Glitch|mode=4 blockamount=1 blocksize=1 blockcolour=1
```

The keys are `mode` (0 Sort, 1 Drag, 2 Bitcrush, 3 Split, 4 Blocks), then
Sort's `direction sortby range amount length`, Drag's `dragdirection bands
draglength start`, Bitcrush's `levels colourlevels wrap`, Split's
`splitamount splitdirection` and Blocks' `blockamount blocksize
blockcolour`. A key left out takes its first value. A look written by Zrno 0.9.0,
`Name|Sort|...`, reads as Glitch in Sort mode.

## How it works

Sort sorts a run stably: pixels with the same key keep their order, and a
shot comes out the same in the browser as on the camera. Runs of up to 32
pairs use an insertion sort. Longer runs use a counting sort over the 256
keys. Hue comes from a 32 × 32 table over U and V that is built for each
shot, so no pixel needs a divide. The frame is read and written once per
pair: a row is copied into the workspace and back, and columns are
gathered eight pairs wide. The workspace is about 110 KB for an L frame.

The other modes need no workspace and work in place. Drag copies one line
of a band over the rest. Bitcrush is two small tables. Split moves the blue
and the red difference in two passes, each reading pairs it has not yet
written. Blocks goes through the blocks from the last one back, each taking
the block a few places before it, which is not yet written.

Counted in an ARM emulator (`tests/bench_sort_arm.py`), a Sort shot at L
takes about 200 to 440 million instructions, roughly 2 to 5 seconds on
the camera before memory stalls. On the camera, the first L shots in Sort
took 3.9 and 4.8 seconds. The other modes have not been timed on the
camera yet.
