# Follow-up — revise the PDF generator after visual inspection

The script ran successfully and produced a 10-page, 1.44 MB PDF with all expected titles detected. The lead rendered and inspected `Presentation/verify/page_01.png` through `page_10.png`. Keep the overall visual system, but fix these concrete layout defects. You may still write only `Tools/build_ruined_city_presentation.py`.

## Defects that must be fixed

1. **Slide 1 cover is visually weak / wrongly cropped.** The right side is mostly empty orange sky with only a small dark silhouette near the bottom. The cover does not sell the game. Rework it: use a more legible full-bleed or large image treatment with the city visibly readable. You may use `Intermediate/tower_air.png` full-bleed behind a dark left gradient/scrim, or use `concept/sheet-city.png` if clearly labeled `AI ART DIRECTION // CONCEPT`. The title must remain dominant, but the city must be obvious at first glance.
2. **Slide 2 bottom value card is clipped by the footer/off-slide.** `BUILT WITH AI, PROVEN IN-ENGINE` collides with the footer and the card continues off the bottom. Move the three value cards upward, reduce vertical spacing, or make them shorter. No text may cross the footer rule.
3. **Slide 5 headline is overlapped/clipped by the map.** `360 x 240 m of generated ruin` is partially covered by the layout image and sits too low. Move the map down/right or shrink the headline; no overlap is allowed. Keep the six metrics legible.
4. **Slide 7 headline is missing/covered and the noise strip overlaps trap cards.** The slide currently jumps straight from the section label to trap tiles; `SEVEN WAYS THE CITY KILLS YOU` is not visible. The noise text overlaps the bottom row cards (`SNIPER EXPOSURE`, `TRIPWIRE BOMB`) and their details. Redesign vertical spacing: headline at top, trap grid beneath, then a separate noise/day-night strip below the grid with clear separation. Keep the armory concept image but do not let it crowd the grid.
5. **Slide 8 process boxes clip text at the right.** The final VERIFY box cuts off its caption (`Smoke 20/20 + screenshot...`) and other captions nearly overflow. Wrap captions inside the boxes or reduce font size/box text. Use the empty lower-right space better, perhaps by making the pipeline boxes larger vertically.
6. **Slide 4 middle capture is mostly blank beige wall.** Replace or crop it so the rifle/city read is clearer; if no good crop exists, use a wider tower/city capture instead. Keep at least three real in-game captures across the deck.

## Verification requirement

After edits, the lead will rerun:

`python Tools/build_ruined_city_presentation.py --verify`

Then inspect every rendered page. The revision is successful only if:
- no visible text overlap or clipping exists,
- the cover clearly shows the ruined city,
- slide 7 has its headline visible,
- all cards/captions stay inside their boxes,
- the footer is never collided with,
- the PDF remains 10 pages and under 50 MB.

Do not change truthful content, invent features, or remove the honest `AI ART DIRECTION // CONCEPT` labels.
