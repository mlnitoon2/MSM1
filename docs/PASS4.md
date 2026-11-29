# Pass 4: startup resources

Original iOS 1.0.2 Mach-O symbols: GameStartup::tickStartup (0x343bc), GameStartup::gotMsgUpdate (0x35594), ResourceManifest::read<FS::ReaderFile> (0x15aadc), string reader at 0x1f3bc8, game::LoadContext::Loader::prepare (0x157bd8), Loader::load (0x157c1c). The manifest reader loads six vectors at offsets 0,12,24,36,48,60 of the ARM32 object. Each group starts with a little-endian 32-bit count, each entry contains a 32-bit string byte count including NUL, padded to four bytes, then a 32-bit field. All four supplied manifests parse to EOF.

| manifest | group counts | bytes |
| --- | --- | --- |
| game | 6,1,0,0,0,0 | 220 |
| market | 8,27,0,0,0,0 | 916 |
| world_player | 0,0,0,0,1,1 | 68 |
| world_friend | 0,0,0,0,1,1 | 68 |

Group 0 is texture paths, group 1 is animation filenames, group 4 contains player/friend, and group 5 contains nested manifest names. Group labels are inferred from files; flag semantics and empty group types are not recovered. Recursive dependency dispatch is a portable reconstruction. The game manifest loads real decoded PNGs into Hydra's resource cache and retains stickers.bin as bytes; it does not pretend to have decoded early AE animations. Market contains gfx/levelbg which is absent in the supplied IPA; no fabricated texture is introduced.

The original load_full.xml uses offsets 13,9, a width-based HUD scale and a bottom-up mask with 25%/75% phases. The Android view implements that mask driven by native loading progress; phase assignments are provisional. login_base.xml specifies audio/music/loading_music and the logging_in image. Audio currently uses Android MediaPlayer, not the recovered Hydra mixer. The view transitions to the original background after loading; login interaction, random tip rendering, network and exact startup state machine are not implemented.
