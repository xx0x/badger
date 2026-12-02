# Patches to the libraries in `lib/`

The submodules stay on their upstream commits. Our changes to them live here as plain `git diff` patches,
and the build applies them to the submodule's working tree (see `apply_patches.cmake`, called from `CMakeLists.txt`):

- when configuring, so a fresh clone builds correctly right away,
- and again before every build, in case the submodule was reset meanwhile.

Already applied patches are skipped. A patch that no longer applies stops the build with an error,
so the library is never built unpatched by accident.

`git status` therefore shows `lib/tinyusb` as having modified content. That is expected: the patches are applied.

## TinyUSB

| Patch | Why |
|---|---|
| `0001-musb-py32-fifo-sizes.patch` | TinyUSB has the PY32 FIFO sizes of EP1 and EP5 swapped, USB audio needs the 512 B of EP5 |
| `0002-fifo-word-aligned-hwfifo-write.patch` | Faster USB FIFO writes on the Cortex-M0+, less CPU for USB audio |

## Changing a patch or adding one

Edit the files in the submodule as usual, then write the diff of the affected files into a patch,
for example:

```sh
cd lib/tinyusb
git diff src/common/tusb_fifo.c > ../../patches/tinyusb/0002-fifo-word-aligned-hwfifo-write.patch
```

Patches apply in name order. Text above the first `diff --git` line is ignored, so a short description can go there.

## Updating TinyUSB

1. `git -C lib/tinyusb checkout -- .` (drops the applied patches), then update the submodule.
2. Build. If a patch fails, check whether upstream already has the fix (then delete the patch),
   otherwise apply it by hand, fix the conflict and regenerate it as above.
