# Contributing to ParallaxHUD

Thanks for your interest in the project. This document describes how changes get into the repository.

## Before you start

- **Bugs and ideas** go through [issues](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose). Please use the forms; they ask for the information needed to act on a report.
- **For anything larger than a small fix**, open an issue first and describe what you want to change. This avoids work on something that doesn't fit the [roadmap](docs/ROADMAP.md).
- **Building** is described in the [README](README.md#building). Testing requires GTA San Andreas **1.0 US**.

## What can't be accepted

- Game files or anything extracted from them (textures, models, maps). The 3D map is built on the player's PC from their own copy of the game.
- Assets taken from GTA 6 or other Rockstar games: icons, fonts, logos, screenshots. The project takes concepts, not assets.
- Multiplayer features. ParallaxHUD is single-player only.

## Workflow

1. Pick or open an issue for the change. Small fixes such as typos can go straight to a pull request.
2. Fork the repository and create a branch from an up-to-date `main`.
3. Open a pull request; the description template is filled in automatically.
4. Pull requests are merged into `main` with **squash merge** only, so each pull request becomes one commit.

`main` is protected: nobody pushes to it directly.

### Branch names

```
<type>/<issue>-<short-name>
```

Examples: `feat/42-health-bar`, `fix/57-minimap-rotation`, `docs/13-contributing`.

### Commit messages and pull request titles

Both follow [Conventional Commits](https://www.conventionalcommits.org/). The pull request title becomes the commit message on `main`, so it matters most.

| Type | Use for | Example |
|---|---|---|
| `feat` | A new feature | `feat: add oxygen bar` |
| `fix` | A bug fix | `fix: hide HUD during cutscenes` |
| `docs` | Documentation only | `docs: add installation guide` |
| `chore` | Repository maintenance | `chore: update plugin-sdk` |
| `ci` | Build and release workflows | `ci: build Release on pull requests` |
| `refactor` | Code changes that don't change behavior | `refactor: split palette blending into its own module` |
| `test` | Adding or fixing tests | `test: cover zone palette blending` |

Write the description in the imperative mood and lower case, without a trailing period: `fix: clamp blips to the minimap edge`, not `Fixed blips.`

### Pull request description

The template asks for:

- **Summary**: what the change does and why.
- **Changes**: the main changes, as a list.
- **Testing**: how it was verified. For visual changes, add screenshots.
- `Closes #N`: links the issue so it closes on merge.

## Repository layout

```
ParallaxHUD.slnx          Visual Studio solution
Directory.Build.props     build settings shared by all projects
src/
  games/sa/               San Andreas plugin (ParallaxHUD.SA.asi)
docs/                     roadmap and documentation
```

More folders appear as the [roadmap](docs/ROADMAP.md) progresses: `src/core` for game-independent code, `src/games/vc` and `src/games/iii`, `tools/` for the map baker, `assets/` for the project's own assets, and `tests/`. Build output goes to `bin/` and `obj/` in the repository root.

## Code style

- [`.editorconfig`](.editorconfig) sets encoding, line endings and indentation. Visual Studio supports it out of the box; VS Code needs the *EditorConfig for VS Code* extension.
- Text files are stored with LF line endings; Visual Studio solution and project files keep CRLF. [`.gitattributes`](.gitattributes) enforces this.
- C++ formatting will be defined by a clang-format configuration.

## Labels

Maintainers label issues and pull requests:

- **type:** `feature`, `research`, `design`, `bug`, `chore`, `ci`, `documentation`
- **area:** `core`, `render`, `hud`, `minimap`, `menu`, `map`, `baker`, `tests`
- **game:** `sa`, `vc`, `iii`, `all`
- **extra:** `compat` for compatibility with other mods

## License

By contributing, you agree that your contributions are licensed under the [MIT License](LICENSE).
