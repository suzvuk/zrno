# VHS, the home video engine

VHS is the Zrno menu's sixth engine. It turns the photo into a frame of a
home video tape played back on a VCR. The picture is soft, with a bright
halo and a short ripple after each edge. The colour smears sideways, trails
a little behind and bleeds down the picture. Blacks are lifted and
highlights roll off. Fine noise runs along the lines, and a worn tape adds
dropouts, a tracking band and a bent strip at the bottom. The date can be
recorded into the picture, as a camcorder records it.

<p align="center">
  <img src="img/examples/vhs.jpg" width="320" alt="A tabby cat in a dark room as a frame of worn home video tape, with a band of tracking noise across its face and the date recorded in the lower right">
</p>

## Using it

Zrno menu → **Engine** → VHS. The menu then shows the engine's rows:

| Row | Values | What it does |
| --- | --- | --- |
| Tape | Good, Worn, Chewed (Worn) | Sets how worn the tape is. A worn tape adds more noise, dropouts, colour that wavers from line to line, now and then a line without colour, and a tracking band. A chewed tape adds a second band and more of everything. |
| Speed | SP, LP, EP (SP) | The tape's recording speed. LP and EP fit more on a tape, with less detail (about 240, 190 and 150 lines across), more noise and the colour trailing further behind. |
| Colour | Natural, Warm, Faded (Natural) | Natural is the usual VHS colour, a little strong in the reds. Warm leans to orange. Faded is weak and greenish, like an old tape. |
| Display | Off, Play, Date, Play + date, Date + time (Date) | Date records the shot's date in the lower right, and Date + time adds the time above it. Play shows the VCR's PLAY with its triangle at the top left. |
| Date style | US, US short, Europe (US) | How the date and time are written. US is `NOV. 12 2026` and `PM 3:42`, as Sony camcorders wrote them. US short is `NOV 12.26` and `PM 3:42`, as JVC's did. Europe is `12.11.2026` and `15:42`. |

Tape and Speed stop at their ends. The other rows wrap round.

The date and time are the camera clock's when the shot is taken. A
camcorder recorded its date with the picture, so the date goes through the
tape with everything else: it comes out soft, with a dark edge, noise
across it and the same wave as the picture around it. The VCR's PLAY is
drawn by the VCR on playback, so it stays crisp.

The tape's faults are different on every shot. The look is added after the
shot, like the Film effects, so the live view shows the normal picture and
SET on a VHS row does nothing. A shot needs a photo mode, single shot, 4:3
and size L, M1, M2 or S. It takes any My Colors setting.

The settings are stored in `CHDK/FILM/VHS.CFG`, and a saved look made in
VHS keeps them ([FEATURES.md](FEATURES.md#saved-looks)). In `LOOKS.TXT` a
VHS look is written with each row's place in its list, counting from 0:

```
Home video|VHS|tape=1 speed=0 colour=0 display=2 datestyle=0
```

## How it works

VHS works the way a real tape does. The frame is first taken down to the
tape's own picture, 640 × 480, with one colour for every 4 pixels across.
Everything else happens at that size, so it takes the same time for any
photo size:

- The date is written in, white with a black edge, in a 12 × 18 dot cell as
  the camcorders' display chips had. The glyphs are drawn 5 × 7 and doubled
  with Scale2x, which steps the diagonals and rounds the corners. A line of
  text is 7.5% of the picture's height.
- The detail is softened to the speed's bandwidth, and the VCR's sharpening
  is added back: a bright overshoot after each edge and a short damped
  ripple.
- The tones are lifted and the highlights roll off softly.
- The colour is smeared to about 40 samples across. Each line's colour is
  then blended with the line above it in the same field, as a VCR's delay
  line does, and each line's hue is turned a little.
- Noise is added along the lines, more in the dark, and the colour gets
  long streaks of noise. Dropouts are short streaks that flare white (now
  and then black) and fade out.
- Every line gets a small sideways offset: a slow wave over about 20
  lines, the tracking band on a worn tape, and the bend of the last 10
  lines, where a VCR switches heads. The start of a bent line falls into
  black.

The tape's picture is then drawn back over the whole frame. Each frame row
is blended from the two tape lines around it, a touch darker between the
lines, and the colour sits 4, 5 or 6 tape pixels late. The VCR's PLAY is
drawn last, over the finished picture.

The figures follow the published VHS simulators, ntsc-rs and Jon
Campbell's composite-video-simulator, and the date styles follow
camcorder manuals from Sony, JVC, RCA and Panasonic.

The workspace is about 590 KB. Counted in an ARM emulator
(`tests/bench_vhs_arm.py`), an L shot takes about 340 to 365 million
instructions, roughly 3.6 to 3.8 seconds before memory stalls. On the
camera, the first L shots took 5.6 to 6.2 seconds: reading the whole frame
and writing it back costs more there than the count shows.
