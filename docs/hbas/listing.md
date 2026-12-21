# Savequill: Homebrew App Store listing (draft, not submitted)

Files here:
- `pkgbuild.json`: the package file the store reads, in the format of fortheusers/switch-hbas-repo (same style as the JKSV and Checkpoint packages).
- `icon.png`: the store tile, 256 x 150 (the size most packages use), made from the Savequill icon.
- `screen.png`: the banner at the top of the app's page, 848 x 208.
- `screen1.png` to `screen4.png`: screenshots, 1280 x 720: the saves list, Super Mario Odyssey's editor, Unlock all, and Restore a backup. They come from the PC test build, so the font and the plain game tiles differ from a real Switch; real console captures can replace them.

| Field | Value |
|---|---|
| Package | savequill |
| Title | Savequill |
| Author | Modforge |
| Category | tool (the same as JKSV and Checkpoint) |
| Version | 1.0.1 |
| License | GPLv3 (from the project's LICENSE file) |
| Short description | Edit and back up your game saves |
| Installs to | /switch/savequill/savequill.nro |
| Data folder | sdmc:/switch/savequill (an older switch-save-editor folder is moved there on first start) |

The long description and changelog are in `pkgbuild.json`.

## Before it can be submitted

1. Done: the source is on https://github.com/modforgeyt/Savequill, with releases tagged `v1.0.0` and `v1.0.1` that have `savequill.nro` attached. The app is built for that repo, so its update check and Apps list read from it.
2. Fork fortheusers/switch-hbas-repo, add `packages/savequill/` with `pkgbuild.json` and the PNG files here, and open a pull request.

Step 2 is public, so it hasn't been done.
