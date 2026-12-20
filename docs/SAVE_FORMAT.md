# Fantasy Life (3DS) ExtData Save Format Specification

> **Status:** v1.0.0 Verified on real US + Origin Island DLC 3DS hardware (M0–M3 passed end-to-end; M4 identity edits ready).

---

## 1. ExtData Archive & File Set

Fantasy Life (3DS) stores all save data in SD **ExtData** (`ARCHIVE_EXTDATA`) for both physical cartridge and digital installs.

| Region | ExtData ID | Verified? |
| --- | --- | --- |
| USA (`CTR-P-AFLE`) | `0x00001132` | Verified on real US + Origin Island DLC dump |
| EUR | `0x00001131` | Documented (unverified — refused for editing in v1) |
| JPN | `0x000006D2` | Documented (unverified — refused for editing in v1) |

Inside the ExtData archive are **6 fixed-size plaintext files** (`242,688` bytes = `0x3B400` each):
- `fl_ext0.fsd`, `fl_ext1.fsd`, `fl_ext2.fsd` — Save slots 1, 2, and 3
- `_fl_ext0.fsd`, `_fl_ext1.fsd`, `_fl_ext2.fsd` — Paired mirror backups (byte-identical to `fl_extN.fsd` on clean saves)

The editor treats all 6 files as one unit for backup and restore, and updates both `fl_extN.fsd` and `_fl_extN.fsd` together on every confirmed write.

---

## 2. File Header & Checksum (100% Verified)

| Offset | Size | Type | Value / Meaning |
| --- | --- | --- | --- |
| `0x00000` | 4 | `u32 LE` | **Standard IEEE CRC-32** (`poly 0xEDB88320`, `init 0xFFFFFFFF`, `xorout 0xFFFFFFFF`) |
| `0x00004` | 4 | `u32 LE` | Payload length = `0x0003B3F0` (`242,672`) |
| `0x00008` | 4 | `u32 LE` | Payload length copy = `0x0003B3F0` (`242,672`) |
| `0x0000C` | 1 | `u8` | `0x00` |
| `0x0000D` | `0x3B3F0` | bytes | **CRC-32 covered range** (`0x0000D .. 0x3B3FC` inclusive) |
| `0x3B3FD` | 3 | bytes | Trailing zero padding (`00 00 00`) |

**Verification formula (Python):**
```python
crc = zlib.crc32(data[0x0D : 0x0D + 0x3B3F0]) & 0xFFFFFFFF
```
Verified against all 12 `.fsd` files (active and empty slots) with 100% match.

---

## 3. Slot Presence & Metadata

| Offset | Size | Type | Active Slot (`fl_ext0`) | Empty Slot (`fl_ext1/2`) | Notes |
| --- | --- | --- | --- | --- | --- |
| `0x00010` | 4 | `u32 LE` | `0x3F00A170` | `0x00000000` | **Verified** slot occupied magic (identical on Slot 1 Yoshi & Slot 2 Amber) |
| `0x00014` | 4 | `u32 LE` | `1` | `1` | Format/version marker (TBD) |
| `0x00018` | 4 | `u32 LE` | `54` -> `56` / `2` | `0` | **Verified** save counter |
| `0x0001C` | 4 | `u32 LE` | `0x01010002` | `0x01010002` | Candidate version/DLC marker (TBD) |

---

## 4. Player Core Block (Verified on US + Origin Island DLC)

| Offset | Size | Type | Observed (`fl_ext0`) | Empty (`fl_ext1`) | Field | Status |
| --- | --- | --- | --- | --- | --- | --- |
| `0x1FAAC` | 4 | `u32 LE` | `400` | `50` | Bag Capacity | **Verified** |
| `0x1FAB7` | 1 | `u8` | `1` (Yoshi/Male), `2` (Amber/Female) | `1` | Gender (`1=Male`, `2=Female`) | **Verified** |
| `0x1FB60` | `0xF8` | `31 × (f32, u16, u16)` | Dash 8, Sneaking 4, Dagger 1, Magic 7, Fire/Water 5, Wind 3, Earth 2 | `-1.0f`, `0` | Specialized Skills (EXP + Level) | **Verified** |
| `0x1FC58` | `0x54` | `21 × u32 LE` | `id=13` Cook (`0x1FC8C`), `id=17` Wizard (`0x1FC9C`), `id=9` Paladin (`0x1FC7C`) | `0` | **Life Table** (`0x1FC58 + id * 4`: low 24-bit = Stars, high 8-bit = Rank) | **Verified** |
| `0x1FCAC` | 16–20 | UTF-16LE | `"Yoshi"` / `"Amber"` | `"未設定アバター"` | Character Name | **Verified** |
| `0x1FCBC` | 4 | `u32 LE` | `99` / `1` | `1` | Character Level | **Verified** |
| `0x1FCC0` | 4 | `u32 LE` | `232` / `0` | `0` | Points Remaining (unspent stat pts) | **Verified** |
| `0x1FCC4` | 4 | `u32 LE` | `907,970` / `0` | `0` | Experience (EXP) | **Verified** |
| `0x1FCC8` | 4 | `u32 LE` | `6,540` / `0` | `0` | Bliss (out of v1 scope) | **Verified** |
| `0x1FCCC` | 4 | `u32 LE` | `9,970,687` / `9,970,657` / `0` | `1,000` | Dosh | **Verified** |
| `0x1FCD0` | 4 | `u32 LE` | `28,739` (`007:58:59`) / `0` | `0` | Play Time (seconds) | **Verified** |
| `0x1FCD4` | 4 | `u32 LE` | `54,360` -> `54,390` (+30 spent) | `0` | Total Dosh Spent | **Verified** |
| `0x1FCD8` | 4 | `u32 LE` | `17` (Wizard), `13` (Cook), `9` (Paladin) | `0` | **Current Life ID** | **Verified** |
| `0x1FCDC` | 4 | `f32 LE` | `629.0` / `30.0` | `0.0` | Max HP | **Verified** |
| `0x1FCE0` | 4 | `f32 LE` | `100.0` | `0.0` | Max SP | **Verified** |
| `0x1FCE4` | 24 | `6 × f32 LE` | `50.0` each | `0.0` | Base Stats (STR/VIT/INT/FOC/DEX/LCK) | **Verified** |
| `0x2FFEE` | 18 | UTF-16LE | `"Murphy"` | empty | Pet 1 Name (stretch) | **Verified** |
| `0x30000` | 18 | UTF-16LE | `"Charlie"` | empty | Pet 2 Name (stretch) | **Verified** |

### Verified v1.0.0 Caps & Safety Rules
- **Dosh (`0x1FCCC`):** Safe cap `99,999,999` (`u32 LE`).
- **Experience (`0x1FCC4`):** Safe cap `9,999,999` (`u32 LE`); gaining 1 EXP in-game triggers level-ups and stat point awards cleanly without touching `Level` (`0x1FCBC`).
- **Life Stars (`0x1FC58 + id * 4`):** Low 24-bit unsigned integer, safe cap `999,999`; **strictly restricted to started Lives (`rank > 0`)**, preserving the high `u8` rank byte untouched.
- **Character Name (`0x1FCAC`):** UTF-16LE, max 7 printable ASCII chars + null terminator (`16` bytes total, never touching `OFF_LEVEL` at `0x1FCBC`).
- **Gender (`0x1FAB7`):** `u8` (`1 = Male`, `2 = Female`) — **Read-Only in v1.0.0** (flipping gender without updating outfit/appearance mesh causes missing torso on load; deferred to v1.x+).
- **Pet 1 / Pet 2 Names (`0x2FFEE` / `0x30000`):** UTF-16LE, max 8 printable ASCII chars + null terminator (`18` bytes each); **strictly restricted to already-adopted pets**.

### Post-v1 Research Backlog
- **EU (`0x00001131`) & JP (`0x000006D2`)** region layout verification
- **Non-DLC base game** vs Origin Island DLC marker verification
- **Bliss, base stats, specialized skills, and inventory/items** editors
