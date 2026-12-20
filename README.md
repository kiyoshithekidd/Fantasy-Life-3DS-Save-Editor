# Fantasy Life 3DS Save Editor

On-device save editor for **Fantasy Life** on the Nintendo 3DS — no PC export/import shuffle required.

> **3DS Only:** This editor is strictly for **Fantasy Life (Nintendo 3DS)**. *Fantasy Life i: The Girl Who Steals Time* is a different game and is not supported.

## Status

**`v1.0.0` Released** — verified on real Nintendo 3DS hardware (**USA + Origin Island DLC**, `ARCHIVE_EXTDATA` `0x00001132`).

Like my [Tomodachi Life 3DS Save Editor](https://github.com/kiyoshithekidd/TomodachiLife_3DS_SaveEditor) and [Miitopia 3DS Save Editor](https://github.com/kiyoshithekidd/Miitopia-3DS-Save-Editor), this app runs directly on your 3DS with a custom storybook UI, automatic 6-file ExtData backups, and plain-language Before → After confirmation screens before any write.

---

## Features (v1.0.0)

- **Direct Live ExtData + Checkpoint Support:** Reads and writes Fantasy Life's live SD ExtData (`0x00001132` — works for both physical cartridges and digital installs), with fallback support for Checkpoint exports under `sdmc:/3ds/Checkpoint/extdata/`.
- **6-File Auto-Backup & 1-Click Restore:**
  - Automatically backs up all 6 ExtData files (`fl_ext0..2.fsd` + mirror `_fl_ext0..2.fsd`) with per-file **SHA-256 verification** to `sdmc:/3ds/FantasyLifeSaveEditor/backups/<timestamp>/` before the first write of every session.
  - Manual backup anytime (`[Y]`) and 1-click full-set restore with an automatic **`[PRE]` pre-restore safety snapshot** of your current save.
  - Existing backups are **never** silently deleted.
- **Verified Grind-Wall & Identity Edits (USA + Origin Island DLC):**
  - **Dosh** (capped at `99,999,999`)
  - **Experience / EXP** (safe cap `9,999,999` — gain 1+ EXP in-game to trigger level-ups and stat point awards cleanly)
  - **Started-Life Stars** (safe cap `999,999` — strictly restricted to already-started Lives so unstarted Lives and rank progression stay safe; talk to your Life Master in-game to rank up)
  - **Character Name** (native 3DS keyboard, max 7 characters)
  - **Adopted Pet 1 & Pet 2 Names** (native 3DS keyboard, max 8 characters, only shown for already-adopted pets)
- **Full Integrity Protection:** Every confirmed write recalculates standard IEEE CRC-32 (`0x00000`), updates both `fl_extN.fsd` and its mirror `_fl_extN.fsd`, and read-back verifies all 6 files via SHA-256. Pressing **Cancel** always writes 0 bytes.
- **Unverified Regions & Unsafe Fields Locked Read-Only:** EU (`0x00001131`), JP (`0x000006D2`), Gender (outfit mesh sync required), Bliss, and unstarted Lives are locked read-only in v1.0.0 to protect your save.

---

## Installation & Usage

1. Download **`FantasyLife_3DS_SaveEditor.3dsx`** from the [Releases](https://github.com/kiyoshithekidd/Fantasy-Life-3DS-Save-Editor/releases) page.
2. Copy it to `sdmc:/3ds/FantasyLife_3DS_SaveEditor.3dsx` on your 3DS SD card.
3. Launch **Homebrew Launcher** on your 3DS and open **Fantasy Life Save Editor**.

### Controls
- **D-Pad Up / Down** — Navigate lists
- **A** — Open slot / edit selected field / confirm action
- **B** — Back / cancel (writes 0 bytes)
- **Y** — Quick 6-file backup to SD (or reset value in editor)
- **X** — Inspect 6-file ExtData CRCs (or set Safe Max in editor)
- **L / R** — Change numeric step size in value editor
- **Touch Screen** — Tactile bottom-screen action buttons
- **START** — Exit

---

## Building from Source

Requires [devkitPro](https://devkitpro.org/) with `3ds-dev` (`devkitARM`, `libctru`, `citro2d`, `citro3d`, `tex3ds`).

```bash
# Build .3dsx (Windows)
.\build.bat

# Or via make (MSYS2 / Linux / macOS with DEVKITPRO set)
make

# Run host unit tests (requires native g++)
make test
```

See [docs/SAVE_FORMAT.md](docs/SAVE_FORMAT.md) for the verified ExtData binary layout, [PRD.md](PRD.md) for v1 scope & safety rules, and [PERSONAS.md](PERSONAS.md) for target user workflows.

---

## Save Safety

Save editing always carries risk. Even though this tool creates automatic SHA-256-verified 6-file backups and never deletes them, keeping an occasional Checkpoint export on your PC is always good practice.

## License

MIT. See [LICENSE](LICENSE).
