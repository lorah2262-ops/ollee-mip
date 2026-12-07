# art39: the pictures of the 3.9 art faces

The firmware keeps one picture per face (and per hour or moon phase) in `../art39_data.h`, LZ77-packed,
and draws only the time, the date and the phone's lines on top (`../faces39.c`). This folder makes them.
Needs python3 with numpy, scipy, pillow, and gcc; fonts: Poppins (Light, Medium), Gelasio Italic, DejaVu.

```
python3 bg_atelier.py; python3 bg_sky.py; python3 bg_bloom.py; python3 bg_stamp.py; python3 bg_moon.py
for h in $(seq 1 12); do python3 bg_lucky.py $h; done
gcc -O1 -DART39_GEN -I.. gen_a.c -o /tmp/gen_a -lm && /tmp/gen_a out        # the 90s screens
for k in $(seq 0 11); do python3 chess_render.py $k; python3 bg_chess.py $k; done   # ~1 min a scene
python3 gen_fonts.py
python3 pack.py                                                             # -> ../art39_data.h
```

- Painted scenes (`bg_*.py`): painted large with numpy (noise, lighting), reduced to 131 x 71 and
  dithered into the panel's 8 colours (ordered Bayer or Floyd-Steinberg, `common.py`); text and
  hands are left out for the watch to draw.
- `gen_a.c`: the 90s screens, drawn by the watch's own code (`faces.c` with `ART39_GEN`).
- `bg_moon.py`: the moon in 30 phases (63 x 63, see-through around it), lit on the right while
  waxing, as seen north of the equator.
- `chess_render.py`: one position per hour (`out/chess/scenes.json`: pieces and the move shown),
  ray-marched signed distances (lathed pieces, an extruded knight), lit from the front left with soft
  shadows; `bg_chess.py` shades it like Card Time (solid where lit, a checker at the turn, outlines)
  on a green and cream board.
- `gen_fonts.py`: Poppins Light digits (30 and 27 px) and the date dial's italic numbers.
- `pack.py`: LZ77 (flag byte per 8 tokens; a copy is 2 bytes: offset - 1 in 11 bits, length - 3 in 5),
  checked against a copy of the watch's decoder.
