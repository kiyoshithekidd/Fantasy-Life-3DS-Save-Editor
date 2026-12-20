# Fantasy Life 3DS Save Editor

On-device save editor for Fantasy Life on the Nintendo 3DS.

## Status

Active development (M0: ExtData & save format research). No release yet.

Fantasy Life on the 3DS has a save editor already, but it is a PC tool last updated in 2015. Editing means extracting the save, editing it on a computer, and importing it back. The goal here is the same on-device workflow as my [Tomodachi Life 3DS Save Editor](https://github.com/kiyoshithekidd/TomodachiLife_3DS_SaveEditor) and [Miitopia 3DS Save Editor](https://github.com/kiyoshithekidd/Miitopia-3DS-Save-Editor): edit your save on the 3DS itself, without the export shuffle.

Development follows the milestones and issues tracked in this repo: verify the ExtData save format and checksums first, ship a read-only summary, prove full-set backup and restore, and only then enable safe v1 edits.

This is for Fantasy Life on the 3DS only. Fantasy Life i is a different game and is not supported.

## Planned approach

- Reuse what makes sense from the Tomodachi Life editor's on-device shell
- Handle Fantasy Life's ExtData save carefully, with backups before any edit is written
- Keep edits clear and reversible where possible

Planned v1 scope and personas are in [PRD.md](PRD.md) and [PERSONAS.md](PERSONAS.md). Nothing here is ready to use yet, so please do not rely on this repo for save editing until a release is published.

## Save safety

Save editing always carries risk. Back up your save before using any save editor, including this one once it exists.

## License

MIT. See [LICENSE](LICENSE).
