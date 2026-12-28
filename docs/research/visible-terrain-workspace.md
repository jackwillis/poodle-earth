# Finer terrain in a bounded workspace (experiment, 2026-12-27)

Status: research. Nothing in the application uses it. Host only: Linux x86-64, GCC, Release. Not run on a
G4, on NetBSD or in Mac OS 9. Issues: #72, #48. It follows the CD-ROM evidence note on #72.

## Question

`TerrainScene` keeps working storage for every cell on Earth: world and projected corners, row ranges,
rings. That is 57 MB for a quarter-degree grid, so the 32 MiB guard refuses it and storage on a disc is not
the first limit. Can a finer grid be settled with storage only for what the view shows, with the same
pictures on the way and at the end?

## What was tried

`TerrainScene::create_window(grid, classes, blocks)` holds a fixed number of 16 x 16 cell blocks. `fit(camera)`
picks the blocks this view can show, copies their cells and works out their corner values. World positions
come from one table for columns and one for rows, multiplied as `initialize_terrain_world` does, so they are
the same numbers. Cells are counted along the grid's rows with the unseen blocks left out, because clipped
cells at the rim overlap and their order shows. `RefinementJob` is unchanged: rings, line layer, bounded steps.

If the blocks do not fit, `fit` refuses and draws nothing. An application would use the next coarser grid.

## Result

The frames are identical. `tests/test_terrain_window.cpp` compares every presented frame, 35,052 of them,
against the whole-grid workspace: grids from 32 to 1,440 columns, both looks, both poles, the date line,
settling over a cleared disc and over a picture, and windows of a few pixels. Deliberate faults in the
choice of blocks, the wrap at the date line, the corner places and the capacity check are caught.

The model picks the first grid whose cells are at most 4 pixels, which bounds the cells on screen. Radii below
are where each grid takes over and where it hands on (or the closest zoom). 640 x 480, 37 latitudes from
pole to pole, made-up heights:

| Grid | Radius | Whole-grid workspace | Most blocks, any view | Workspace for them | Most blocks within 60 degrees of the equator |
| --- | --- | --- | --- | --- | --- |
| 1/4 degree | 460 | 57.1 MB | 1,068 | 10.8 MB | 893 |
| 1/4 degree | 916 | 57.1 MB | 504 | 5.1 MB | 205 |
| 1/8 degree | 918 | 228.3 MB | 1,892 | 19.1 MB | 718 |
| 1/8 degree | 1,833 | 228.3 MB | 992 | 10.1 MB | 192 |
| 1/16 degree | 1,834 | 912.8 MB | over 3,200 | refused | not recorded |
| 1/16 degree | 3,840 | 912.8 MB | 1,852 | 18.8 MB | 176 |

At 1024 x 768 the worst views need 1,913 blocks (1/4 degree, radius 460) and 3,100 (1/8 degree, radius 918),
31 MB. A block costs 10,045 bytes, of which the projected corners are 6,936.

Time, quarter degree. The whole grid loses its cell lists above 100,000 cells, so it was also timed with them:

| Radius | Whole grid | Whole grid with lists | Visible blocks | of which choosing and copying |
| --- | --- | --- | --- | --- |
| 460, median settle | 110 ms | 54 ms | 25 ms | 2.6 ms |
| 916, median settle | 103 ms | 47 ms | 8.8 ms | 0.7 ms |

In instructions, the whole grid with lists needs 741 and 679 million a settle and the visible blocks 345 and
134 million. The shipped one-degree Relief settle needs 71 million at radius 220.

## What this changes, and what it does not

- For this renderer the limit on detail is neither the disc nor memory in principle: it is the number of
  cells a view shows. That number is set by the window and the 4-pixel rule, not by the grid.
- The poles are the expensive views, by two to ten times. There, cells crowd until many share a pixel. Using a
  coarser grid for the rows nearest a pole would help, but it changes pixels and was not tried.
- Time is now the harder limit. A quarter-degree settle does two to five times the work of today's. On a G4
  that may be a second or more. Unmeasured.
- The grid's own bytes were in memory: 1.0 MB at a quarter degree, 4.1 MB at an eighth, 16.6 MB at a
  sixteenth. A block needs its 256 cells and a ring of neighbors for the corner values, so blocks could
  come from a disc one by one. Reading, waiting and failure were not modelled here.
- A block could keep its cells from one view to the next. Here every settle copies them again.
- Real data at these resolutions was not used, so nothing here says that finer terrain looks better.
- This code is not for merging as it stands. The shared cell lookup makes today's one-degree settle cost
  7.7% more instructions (88.1 to 94.9 million, start-up included, same pixels). A product version should
  keep the shipped path as it is.
- The working storage would have to be reserved at startup to keep the rule against allocating in a frame.

## Before building on it

1. Look at real quarter-degree terrain beside the shipped picture. If it is not plainly better, stop.
2. Time a quarter-degree settle with this bench on a G4.
3. Only then ask how blocks arrive from a disc.

    globe-terrain-window-bench 1440 window 460 640x480 37 1100
