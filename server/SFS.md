# Local SmartFoxServer transport

Original executable strings: zone MySingingMonsters (0x56efa0),
gs_player (0x56ed79), gs_move_monster (0x56ecac), gs_buy_egg
(0x56ea55), gs_update_monster (0x56eeaa), user_monster_id
(0x55c571), pos_x/pos_y (0x55ce74/0x55ce7a). The original database
cache is populated via SFS objects: MonsterData Cache::initWithSFSObject
0x5c83c, IslandData 0x5bb9c, StructureData 0x5c1ec. Original
monster_data.xml and monsters_data identifiers occur at 0x56f12c
and 0x56f13d; no such database is bundled in this IPA. These string
offsets are file offsets, not a recovered message schema.

The embedded native server binds an ephemeral loopback port, accepts its
own game client and closes the listening socket. It uses HydraLegacy
sfs_legacy SFSObject encoding and SFS binary packet framing, not JSON.
There is a separate server thread, joined on shutdown. The game exchanges
controller 0/action 0 handshake, 0/1 zone login, 1/13 extension request,
1/12 extension response. System 0/29 keepalive is accepted.
The login p object carries sessId from the local HTTP response and
client_version=1.0.2; this is a local-only adaptation, not the original
SFS password challenge response (pw is empty). Only the accepted local
account 1 is supported.

## Implemented extension subset

| Request | Payload | Response |
| --- | --- | --- |
| gs_player | empty object | local world object |
| local_place_monster | type (gene code), pos_x/pos_y (int) | updated world |
| gs_move_monster | user_monster_id, pos_x/pos_y (int) | updated world |

The response contains ok, user_id, bbb_id, island_id and a monsters
SFSArray of objects with user_monster_id, type, pos_x, pos_y. It uses
local normalized preview coordinates, not the original grid coordinate
system. These payload structures are provisional; local_place_monster
is a new development-only extension, not a claimed original command.
Original gs_buy_egg, gs_hatch_egg, gs_feed_monster, etc. remain unsupported.

Mutations are validated against the asset-derived catalog, a small
local placement area, distance from existing monsters and a 32-monster
limit. World state is written to app-private storage as an SFSObject
with a same-directory replacement. No external multiplayer service,
purchases, production credentials, or original server access.

## Pass 9 libraries

The original extension command `libs` is checked at ARM 0x179120. Local
request includes `last_updated` (64-bit long) and `client_version`. The
response includes server_time, last_updated, monsters_data, islands_data,
structures_data, level_data, breedingcombo_data, store_currency_data,
store_group_data, store_item_data. Asset-derived tables are populated;
unknown original level/breeding/store rows remain empty. The exact
original response nesting and field types are incomplete. The local
client fetches these over SFS before gs_player, and derives the island
catalog from that response. Placement now checks original grid cells.

## Pass 10 gameplay

Implemented local request handlers using original command names from the executable: gs_buy_egg (0x56ea55 file offset), gs_speed_up_hatching (0x56ec2b), gs_hatch_egg (0x56ec40), gs_sell_egg (0x56ec4d), gs_collect_monster (0x56ec69), gs_mute_monster (0x56ec8c), gs_feed_monster (0x56ec9c), gs_sell_monster (0x56ec59). Payload keys monster_id, user_egg_id, user_monster_id, laid_on, hatches_on, coins, diamonds, food are recovered strings. The exact production payload nesting is still unknown. Local monster IDs are deterministic gene bitmasks; all prices, incubation durations, starting resources, feeding and coin-production rates are provisional and kept in include/game/LocalBalance.h. Local persistence includes resources, nursery timestamps, monster levels, feeds, muted state and last coin collection. Direct local_place_monster bypass removed. No actual real-money purchases or production server calls.
