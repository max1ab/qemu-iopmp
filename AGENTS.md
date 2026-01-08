# Agent guide (QEMU)

This file is for automated agents (and humans supervising them) working in this
repository. It summarizes the local “rules of the road” for making changes that
fit QEMU’s build, test, and style expectations.

If you need authoritative detail, prefer the project docs under `docs/devel/`,
especially:

- `docs/devel/build-system.rst`
- `docs/devel/testing/main.rst`
- `docs/devel/style.rst`
- `docs/devel/submitting-a-patch.rst`

## Repository workflow reality check

- **Upstream contribution model**: QEMU is primarily **mailing-list driven**.
  Patches are generally sent to `qemu-devel@nongnu.org` as patch emails and must
  include `Signed-off-by:` lines. See `docs/devel/submitting-a-patch.rst`.
- **GitHub note (if applicable)**: This repo may be a read-only mirror; GitHub
  pull requests may be auto-closed/locked by automation. Check `.github/`
  workflows and follow the upstream contribution process.

## Build (how this project actually builds)

QEMU uses a `./configure` front-end and builds out-of-tree. Under the hood,
Meson/Ninja are used, and the top-level `Makefile` wraps Ninja plus other build
steps (firmware, some tests, etc.). Build artifacts **must not** be placed in
the source tree root.

### Minimal local build

From the repo root:

```sh
mkdir -p build
cd build
../configure
make -j"$(nproc)"
```

Notes:

- `configure` creates a Python virtual environment in the build directory
  (`build/pyvenv/`) used for build-time Python tooling.
- If you are iterating on warnings, prefer `../configure --disable-werror` in
  local/dev builds (CI and maintainers may use stricter settings).

### Useful build targets

- **Help**: `make help`
- **Reconfigure**: `./config.status` (in the build directory) reruns configure
  with the previous environment/options.

## Testing (what to run before you say “done”)

The entry point is the `make check*` family. Start by discovering what’s
available on the current host:

```sh
make check-help
```

General guidance:

- **Build first**: many tests assume built binaries exist and fail with confusing
  errors if they don’t.
- **Prefer targeted suites** when possible (faster, clearer signal), but don’t
  skip broad coverage for risky changes.

### Common test commands

Run from the build directory unless noted otherwise:

- **Baseline**: `make check`
- **Unit tests**: `make check-unit`
- **QTests** (device emulation framework): `make check-qtest`
- **Functional tests (Python)**: `make check-functional`
- **TCG smoke tests** (needs cross compilers or containers): `make check-tcg`

Meson-native tests can also be run via the build venv, e.g.:

```sh
./pyvenv/bin/meson test --suite qemu:softfloat
```

### Block layer iotests

If you changed block-layer code, consider `tests/qemu-iotests`. These are run
from the **build** tree’s `tests/qemu-iotests` directory:

```sh
cd build/tests/qemu-iotests
./check -h
./check -qcow2 <testnumbers...>
```

## Coding style (high-impact rules to follow)

The full guide is `docs/devel/style.rst`. The items below are the ones that
commonly cause review friction and/or CI failures.

- **Indentation**: 4 spaces; **no tabs** (except where Make syntax requires it).
- **Line width**: aim for 80 columns; avoid going much beyond it.
- **Bracing**: brace *all* indented statements; function opening brace on its
  own line.
- **Comments**: use `/* ... */`, avoid `//`.
- **Includes**:
  - In `.c` files, `#include "qemu/osdep.h"` must be **first**.
  - Do **not** include `"qemu/osdep.h"` from headers.
- **Declarations**: generally keep declarations at the start of blocks (loop
  induction variables inside `for` are fine).
- **Memory allocation**: do not use `malloc/free/...`; use GLib allocation
  (`g_new`, `g_malloc`, `g_free`, etc.) or QEMU’s aligned allocators where
  required.
- **Error reporting**: don’t use `printf`/`fprintf` for user-facing errors; use
  `error_report()` and friends.
- **Avoid guest-triggerable abort/exit**: if untrusted guest input can reach a
  path, it must not be able to terminate QEMU via `abort()`/`exit()`.

### Style checking

Before sending or presenting changes, run the style checker on the patch you
intend to submit:

```sh
./scripts/checkpatch.pl <patchfile>
```

(`checkpatch.pl` is a helpful gate, not a substitute for judgment; some cases
require human review.)

## Change hygiene (what “good changes” look like here)

- **Keep commits bisectable**: each commit should build and run its relevant
  tests; don’t add build references to files before adding the files themselves.
- **Avoid drive-by reformatting**: do not mix semantic changes with large
  whitespace/style churn outside the immediate area you touched.
- **Split logically**: refactors/code motion separate from behavior changes.
- **Commit messages**: use `subsystem: short summary` (no trailing period), then
  a blank line and a body explaining *why*. Keep lines ≤ 76 columns in messages.
  Add `Fixes:`/`Resolves:` when appropriate (see `docs/devel/submitting-a-patch.rst`).
- **Signed-off-by**: required for upstream submission.

## When you touch build/CI infrastructure

- **Build system changes**: read `docs/devel/build-system.rst` first; QEMU’s
  build is Meson-based with a Make wrapper and a configure-time Python venv.
- **New build dependencies** (especially for CI containers): add them to
  `tests/lcitool/projects/qemu.yml` and regenerate manifests with:

```sh
make lcitool-refresh
```

## Agent operating guidelines (practical defaults)

- **Prefer the smallest correct fix** over sweeping refactors.
- **Run the narrowest meaningful tests** for the touched subsystem, and at least
  `make check` for non-trivial changes when feasible.
- **Keep portability in mind**: avoid bash-isms in POSIX shell code (notably
  `configure`), and don’t assume Linux-only paths/APIs in tests.
- **Don’t add generated artifacts** to commits (build dirs, venvs, generated
  outputs) unless the project explicitly expects them.

