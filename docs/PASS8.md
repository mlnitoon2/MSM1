# Pass 8

Original IPA (1.0.2) and rev drive Rev 1 data are the reference.
The binary exposes gs_player, gs_move_monster, gs_buy_egg, etc.,
and the original zone MySingingMonsters. See server/SFS.md. The actual
static database is not bundled; the local monster catalog is derived
from the intersection of MIDI *_Monster tracks and existing Rev 1
monster_*.bin animations. No guessed server numeric IDs or prices.

Local world state is owned by the native embedded SFS service and
persisted on successful placement/move. Original SFS challenge-response
and exact extension payload structures are not verified. The development
placement command bypasses market/egg/nursery logic deliberately.
Positions are local preview coordinates; actual tile/grid data and
island walkable bounds have not been reconstructed.

MIDI files are format 1 with 480 ticks per quarter note. The original
reference inventory is:
- world01: 48 tracks, 109.714176 seconds
- world02: 33 tracks, 95.999904 seconds
- world03: 33 tracks, 82.285632 seconds

The parser handles VLQs, running status, track names, tempo maps and
note-on events. Original sample names follow NN-<track>_NN.ogg; note
72 maps to suffix 01, 73 to 02, etc. Existing audio and animation names
are checked before dispatch. Dance/animation choices and bass playback
are provisional; no exact Hydra MIDI mixer, note-off handling or
sample seek/resume yet. Android MediaPlayer handles the sample backend.

Plant Island local camera supports zoom and drag; select a gene code
from the temporary Android placement selector and tap to place, or drag
a monster to move it. HUD uses a passive subset of original hud.xml
(MenuRuntime, original sprite resources and static initial properties).
The full Lua callbacks, economy, selection menu, store, quests and
tutorial remain unimplemented. The temporary placement/zoom controls
are not part of the original UI.

CI: native-host and lightweight host tests now run concurrently with
the Android build after formatting. APK publication requires all three
jobs to pass and still refuses stale commits. Gradle caching remains
enabled; no private engine source or build object cache is published.
