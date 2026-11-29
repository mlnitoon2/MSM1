# Pass 13

Pass 12 compiled the native Android library and APK; native-host tests
passed. The publishing job was skipped because aapt badging did not report
a literal application label. Android now uses a string resource for the
exact label, still verified in CI. Both native builds use the same Hydra
commit. The signed artifact is rechecked for asset integrity and compared
against any published certificate for this package. Signing requires the
configured secrets; no private key is committed.

Original menus options.xml, friends.xml, goals.xml and
popup_confirmation.xml initialize their frame xOffset to -screenWidth().
Their TickTransition uses 320 - 320/t at logical width 640, advances t by
dt*3 and sets FadedBG alpha to t*0.5. The native event adapter previously
suppressed onTick and therefore left these frames offscreen. This pass
reconstructs their entrance curve (bounded offscreen at -640 to avoid
division by zero), modal background and input during the entrance.
The exit remains immediate; full Lua navigation and options functionality
are not yet implemented. Hydra resolves the original named built-in white
texture as a white texel, with modal dimensions set explicitly by MSM.
The startup regression now checks original options opening, offscreen
start, centered frame and market progression. Button press/release state,
template text default, title font preservation, localization and XP
mask updates are improved. No substitute Android gameplay UI added.
Device visuals and signing must still be verified.
