# Fantasy Life 3DS Save Editor: v1 PRD

Status: planning only. Kiyoshi kept this v1 scope as drafted on Dec 15, 2026, including identity edits as stretch. No repo, no build, no release yet.
Main persona: The Builder-Player (see PERSONAS.md). When a scope choice is unclear, his needs win.

## Problem

Fantasy Life on the 3DS already has a save editor, mvmiranda's Fantasy Life Save Viewer/Editor, but it is a PC tool last updated in 2015. Editing means extracting the save with FLsavetool, JKSM, or Checkpoint, editing the `fl_ext0` to `fl_ext2` files on a computer, and importing them back. The gap is the same one the Tomodachi Life editor filled: edit on the 3DS itself, in plain language, without the extract and re-import shuffle.

Fantasy Life i is not part of this problem. It is a different, newer game and already has active PC and web editors.

## Goal

Open the editor on the 3DS, see your Fantasy Life save, make a small set of safe edits, and get back into the game with the save intact. No PC in the loop.

## Non-goals for v1

- No Fantasy Life i support. Different game, different save, editors already exist.
- No raw offset or hex editing. The PC Power Editor is an anti-persona.
- No unlock-everything buttons. The Tomodachi editor's history shows mass-unlock features are where save corruption reports come from.
- No inventory, item, equipment, quest, story flag, or Bliss editing in v1. Each touches more of the save than a first release should.
- No editing a save the editor cannot identify. Unknown region, version, DLC state, or file layout means read-only or refuse, never guess.

## Save safety requirements

These outrank every feature.

1. Fantasy Life saves live in ExtData, not normal save data, in the `fl_ext0` to `fl_ext2` files. The editor treats the full ExtData set as one save. It never writes one file without knowing the state of the rest.
2. Before the first write in a session, the editor makes a timestamped backup of the entire ExtData set and shows where it put it.
3. The editor can restore its own backups from inside the app. A backup the user cannot restore on the device is only half a safety net.
4. Every edit screen shows the current value, the new value, and a plain-language confirm before writing. Cancel always means nothing was written.
5. Values are capped at the game's real maximums. The editor never writes a value it has not verified the game accepts.
6. Region, version, and DLC state are detected before editing. If detection is unsure, the editor says so and stops.
7. A read-only summary comes first in development: prove the editor can find, identify, and correctly display a save before it is allowed to write anything.

## v1 feature scope

### Save handling

- Find the Fantasy Life ExtData on the device, including a Checkpoint-style exported folder if that is where the save lives.
- Identify region, version, and DLC state, and show them on the summary screen.
- Show a read-only summary for each save slot found: character name, current Life, experience, dosh, and life stars.
- Automatic timestamped backup of the whole ExtData set before writing, plus in-app restore.

### Core edits

The grind-wall edits, matching the fields players already use the PC editor for:

- Dosh
- Experience
- Life stars

Each with current value shown, sensible step sizes, hard caps at verified game maximums, and a confirm screen.

### Identity edits (stretch, only if the save structure proves clean)

- Character name
- Pet names
- Gender
- Current Life, only if changing it cannot desync quest or Life state

Name edits wait on verified text encoding and length limits. If any of these turns out to touch state that is not fully understood, it drops out of v1 without debate. Core edits plus safe ExtData handling is a complete v1 on its own.

## Explicitly later

- Inventory, items, and equipment.
- Bliss, stats, and skill points.
- Quest, story, and unlock state.
- Anything specific to DLC content, until the base save loop is proven.
- Each of these is a candidate for a later version once v1 has proven the backup, write, and restore loop on real saves.

## Reuse and references

- The Tomodachi Life editor's on-device shell (rendering, input, file browsing, list and edit screens) is the starting point. Sequencing decided Dec 15, 2026: Miitopia builds first, Fantasy Life planning finishes now and its build waits until Miitopia's Antigravity assessment is back and its read-only summary is proven, so this editor inherits the proven shell and backup, write, and restore loop and only has to solve ExtData.
- mvmiranda's editor documents the field set players expect: character and pet names, experience, dosh, life stars, current Life, and gender. It is a packed PC executable from 2015, so treat it as a feature reference, not a code source, unless its license and source are verified. Structure facts can be learned from documented offsets and testing on the Builder-Player's own save.
- The Tomodachi editor's corruption bug reports are the design input for the safety requirements above: mass edits, wrong-region saves, and edits landing on the wrong save are the known failure modes.

## Acceptance criteria for v1

1. On the Builder-Player's own 3DS and save, the editor finds the ExtData, identifies it correctly, and displays values that match the game.
2. A backup is created before any write, and restoring it returns the game to the exact pre-edit state.
3. Each core edit lands in the game at the value shown on the confirm screen, with no other values changed.
4. Cancelling at any point leaves every ExtData file byte-identical to before the session, apart from the backup folder.
5. An unidentified, wrong-region, or unknown-DLC-state save is refused with a clear message, not edited.
6. The whole flow, open to back in game, works in one sitting on the device with no PC involved.

## Open questions

- How do the `fl_ext0` to `fl_ext2` files map to save slots, and which files must change together for a core edit?
- Are there checksums or integrity values in the ExtData set, and how are they handled?
- What are the ExtData title IDs by region, and does DLC presence change the layout?
- Which save locations must v1 support: installed title ExtData, Checkpoint folders, cartridge saves, or all three?
- What are the verified maximums for dosh, experience, and life stars on 3DS?
- What text encoding and length limits do character and pet names use?
- Is current Life editing clean enough for v1 stretch, or does it wait?
