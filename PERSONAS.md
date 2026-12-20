# Personas

Who this editor is built for, in priority order. When a feature choice is unclear, the main persona wins.

Status: active. Kiyoshi confirmed Dec 15, 2026 that he is the main persona and to keep this draft. Repo initialized Dec 20, 2026; no release yet.

## Main persona: The Builder-Player

Kiyoshi. He builds save editors only when there is a gap, and Fantasy Life on the 3DS has one: the known editor is mvmiranda's PC tool, last updated in 2015, so editing means extracting the save, editing on a computer, and importing it back. He wants the editor he wished existed, on the device, in the same style as his Tomodachi Life editor.

- Plays on a modded 3DS and is comfortable with homebrew, but does not want a research project every time he edits a save.
- Builds in short bursts around a full-time job and family life, so the editor has to be easy to pick back up: clear screens, plain language, no mystery state.
- Learned from Tomodachi editor bug reports that save corruption is the failure that matters. Fantasy Life saves live in ExtData (`fl_ext0` to `fl_ext2`), not normal save data, so finding the right save and backing it up before any write are features, not polish.
- Cares about enjoying the game his way, trying Lives, and getting past a grind wall, not about exposing every raw value in the save file.
- Will dogfood every release on his own save first. If it is annoying or risky for him, it does not ship.

Success for him: open the editor on the 3DS, make the edit, get back into Fantasy Life, save intact. No PC, no extract and re-import shuffle.

## Secondary personas

### The Returning Reverian

Coming back to Fantasy Life on the 3DS after years away. Wants to pick the game back up, fix a name, top up dosh, or get past a Life rank wall without starting over and without learning the old PC extract-edit-reimport workflow. Biggest fear is losing a save with years of progress on it.

### The Life Switcher

Likes the game, wants to try a different Life without replaying the early grind for every switch. Cares about experience, life stars, current Life, and dosh. Wants a nudge past the wall, not a full cheat menu and not a hex editor.

### The Returning Tomodachi User

Already trusts the Tomodachi editor's style and expects the same shell, wording, and safety habits here. Will compare every screen to Tomodachi, so consistency is a feature.

### The Character and Pet Keeper

The character is the point: name, look, gender, and pets. Cares about identity edits being obvious and safe more than raw stats.

## Anti-personas

### The PC Power Editor

Wants every raw offset exposed and is happy editing on a computer. The existing PC tool already serves them. This editor will not chase raw-offset completeness at the cost of clarity or safety.

### The Fantasy Life i Player

Fantasy Life i is a different, newer game, and it already has active PC and web editors. Not supported, and no gap to fill there. The README and releases should keep saying Fantasy Life on 3DS clearly so nobody downloads this expecting Fantasy Life i support.

## Prioritization rule

If it helps the Builder-Player edit safely on the device in one sitting, it goes first. If it needs a PC, exposes raw offsets, or risks the ExtData save, it waits, no matter how interesting it is.
