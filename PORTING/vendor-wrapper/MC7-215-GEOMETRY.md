# MC7 215: FC 27's scenes and replays, lighter geometry (P154)

Light, colour, crowd and resolution are 214's, untouched.

## What a scene costs

GPU profiles of builds 173 to 202 (114 frames with the main pass in them):

| | heavy scene | play |
|---|---|---|
| whole picture | 27 to 55 ms | 12 to 17 ms |
| two compute shaders that move every vertex by its bones | 1.2 to 3.7 ms | about 0 |
| depth-only passes (depth, shadow maps) | 3 to 8.6 ms, up to 2.8 M indices | about 1.5 ms |
| main pass | 10 to 25 ms, the same at 1000x568 as at 1920x1080 | 4 to 7 ms |

Moving a vertex took 11 to 14 ns whether a picture had 50 thousand or 300 thousand of them: a steady rate, about what the memory unit needs for the 60 to 70 accesses
that ARM's compiler counts on the usual path. Resolution does not change any of this.

## What changed

`mc7_p154_geometry.h`, for FC 27's vertex and compute shaders:

1. what the console reads from its storage buffers as four values is read as four values (P140, pixel shaders only until now);
2. everything else that stands side by side is written as "the first, the first + 1, the first + 2", so that the compiler makes one access of it, reads and writes alike.

ARM's offline compiler 8.6.0 for Mali-G720, load/store cycles and arithmetic cycles on the usual path (all paths in brackets):

| shader | before | after |
|---|---|---|
| `eada2049f27d2eda` (bones) | 62 (73), 4.69 (7.11) | 19 (25), 3.16 (5.66) |
| `54c82a51ef7d042a` (bones) | 60 (68), 4.61 (6.98) | 19 (24), 3.15 (5.63) |
| `65bdd075110fab75` (mesh, depth) | 18, 0.89 | 9, 0.59 |
| `f8429b2ed4a39c65` (mesh, late pass) | 49, 3.79 | 33, 3.48 |

The main vertex shaders of a scene have not been seen yet; the same host writes them, so the same applies as far as they read their matrices from buffers.

Pixel shaders are not touched: the same step there saves 6 reads that a whole group of pixels shares, which is next to nothing.

`MC7_FC_GEOMETRY=0` turns it off.

## Tests

- `test_p154.c`, `test_p154.comp` (as compute and as vertex shader): every buffer the same to the bit as with the original shader, on lavapipe, with buffers that begin at any
  multiple of 4 bytes; damaged modules are never read outside.
- Offline only (the game's shaders are never in the repository): both bone shaders, the same to the bit, some 200 thousand written values each.
- P140's modules for the pixel shaders are the same as before, word for word.

Not tested on a device. The first match after the update compiles these shaders again and may stutter once.
