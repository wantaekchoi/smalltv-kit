# Keep your own features and places in a private copy

English · [한국어](personal.ko.md)

Keep your own features, pictures, home coordinates and keys out of this public repository. Put them in a private copy that follows the kit.

GitHub cannot make a fork of a public repository private, so do not use the fork button. Clone the kit, add it as `upstream`, and push to a private remote of your own:

```sh
git clone <kit> my-tv && cd my-tv
git remote add upstream <kit>
git remote set-url origin <your private remote>
```

Commit only under `personal/` and leave the kit's files alone. Then `git fetch upstream && git rebase upstream/main` brings in the kit's changes without conflicts.

## What goes where

```
my-tv/                       the kit, unchanged
  personal/
    platformio.ini or *.ini  your envs: [env:...] with custom_features
    features/<name>/         your features, same directory contract as the kit's
    assets/                  your pictures
    areas/                   your area files (home origin, stops, routes): private
    keys/                    scripts that put keys from your keychain into the relay host and the build
  secrets.env, location.env  device values (not tracked)
```

- `platformio.ini` reads `extra_configs = personal/*.ini`. With no `.ini` in `personal/` it reads nothing; with one, its options win over the kit's for the same env. Write your envs in `personal/<name>.ini`:

  ```ini
  [env:geekmagic_ultra]
  custom_features = ${kit.custom_features}, personal/features/<name>
  ```

- A `custom_features` entry with a `/` is a path from the repository root; a plain name is the kit's `features/<name>/` ([make a feature](feature.md)).
- To change the companion's picture, put `companion_sprite.h` (the shape of `features/companion/sprite_companion.h`, baked with `tools/gen_sprite.py`) in your feature directory and list it after `companion`.
- Area files and the packs made from them give your place away: keep them in `personal/areas/` and never track a pack ([show what moves nearby](../use/transit.md)). The area tool refuses to write into a tracked directory.
- A relay plugin (your own receiver, a server on your network) is your code too, so keep it here ([plugins](adapters.ko.md#플러그인)).

## Build, check and upload

The kit's scripts run unchanged from the repository root:

```sh
pio run -e geekmagic_ultra
ENV_NAME=geekmagic_ultra scripts/gate.sh pre
ENV_NAME=geekmagic_ultra scripts/lan-update.sh <device address>
SMALLTV_FEATURES="weather, ..., personal/features/<name>" scripts/build_wasm.sh   # the studio's preview with your features
```

## Check for changes outside `personal/`

- `scripts/personal_diff.sh [upstream/main]` lists the files HEAD changes outside `personal/` and exits 1 when there are any. Run it from the private repository's pre-push hook.
- The kit's `scripts/public_check.sh` fails when `personal/` is tracked. Run it in the kit, not in the private copy.
