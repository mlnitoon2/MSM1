# Pass 9 — Original grid, HUD and library requests

Evidence: original IPA 1.0.2 and rev drive Rev 1. User screenshot showed
the island at bottom right: the island composition has authored coordinates
(1870,455 for CenterStump, 3744x1872 canvas). The old runtime added another
half-canvas translation based on centered. Removed that translation.

TileGrid::read at 0x86898 reads 24-byte header, tileset string vector,
then GridTile records (reader 0x86844): sprite string, 12 bytes (short
x/y, float depth, flags), overlay string, 4 bytes. main_grid.bin contains
39x39 lattice, 96x48 diamond cells, 950 records, 785 bit-0 flagged
cells. island01_grass.bin contains texture basename and 18 atlas rectangles.
The transform uses the sum/difference terms of original grid init
0x80578–0x805dc. Exact world/camera offsets still need device verification.
The surface is rasterized once at half resolution, then submitted as a
single texture. Placement snaps to bit-0 flagged tiles; the meaning of
other flags and exact object footprints remain unrecovered. Old save
positions are migrated to nearest free original cells.

contextbar_def.bin has 34 contexts. DEFAULT starts with four buttons
(options/market/friends/map), names, original atlas, labels and actions.
The reconstructed default bar uses these original records and opens the
corresponding existing XML menus. Native Android placement buttons and
dialog are removed. Pinch zoom and Android back are host input only.
Full original ContextBar Lua/SWIG bindings, store item population, friends,
goals, options toggles and island switching are not complete.

The binary dispatches command libs at 0x179120, reads server_time at
0x179164, reads last_updated at 0x179e64 and constructs a long
last_updated login parameter at 0x1835d4. Eight original cache keys
are present in the binary. The local server now responds to libs using
the original SFS wire and the game consumes the response before gs_player.
Actual production rows were not bundled. Asset-derived genes, graphic,
island midi and tileset data are populated; five unknown data tables
are returned empty, not invented. local_monsters is an explicitly
local-only catalog extension. Exact original payload nesting, numeric IDs,
economy, breeding, and store rows still need reconstruction.
