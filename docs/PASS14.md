# Pass 14: menu script lifetime, sound and depth

Pass 13 published successfully with persistent signing. The previous
WorldRuntime created LuaScript2 on the stack during menu initialization.
Its destructor detached every script callback, including coroutine tick.
Each HUD and popup now retains its own interpreter, destroyed before the
associated MenuRuntime. Navigation is deferred to the game tick to avoid
destroying the menu inside its own event. Original safe helper scripts
and selected post-init callbacks can execute after initialization; unknown
game-specific callbacks remain consumed. Numeric/pointer layout evaluators
retain their previously tested fallback after init. This is incremental
Lua integration, not a complete SWIG binding.

Original options.xml uses game.isAmbianceOff and game.toggleAmbiance.
The actual MuteAmbianceBox now toggles the bundled world_01_ambience.mp3
loop, preserving monster sample playback. The option is session-local.
Original menu WAV sound effects are queued from local asset paths;
the Android backend handles playback and lifecycle. No external URLs
are executed. Unsupported account, push notifications and credits
actions are unchanged. The options regression tests the actual checkbox.

World objects now sort the nursery among monsters by foot Y and account
for dragged preview positions. This is a source-level painter ordering
improvement; original grid depth offsets and exact layer semantics are
not yet proven. Tutorial XML and popup_tutorial.xml are present but their
original controller sequence is still unrecovered; no substitute tutorial
or placeholder menu was introduced.
