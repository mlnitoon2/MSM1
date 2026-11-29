# Pass 11: rendering and menu correction

The previous Android path rendered a 640x320 CPU bitmap and enlarged it at
20 fps. SurfaceView now owns EGL/GLES2 on the UI thread and draws Hydra
batches directly at physical viewport resolution on display frames.
Logical coordinates remain 640x320 for gameplay and input. The supplied
IPA has no GLSL sources; Hydra's opt-in decoded-RGBA shader adapter is a
portable Android implementation, not recovered original shaders. Texture
sampling is linear. CPU rendering remains for host regressions.

The Plant Island Rev 1 animation contains 45 independent layers. Its
last three (cloud 7, cloud 6, cloud 5) are submitted behind the grid;
the other 42 island artwork layers are submitted above it. Nursery and
monster sprites remain above the terrain and island artwork. Exact
original depth semantics require verification. Terrain uses full-resolution
original atlas cells and GPU batching, not a half-resolution bitmap.

The original menu layer names HUD, PopUps, MidPopUps and FrontPopUps are
now registered, and touch targets inherit the visible control's layer.
Template expansion precedes expression normalization, including dynamic
market cards. Original onInit scripts run through LuaScript2 with
limited game state, font and scale bindings; unsupported functions
retain the literal fallback. Scaled nine-slice geometry and explicit
Rev1 menu animation parsing are opt-in engine fixes. Not full Lua or
pixel-perfect menu integration. No Android replacement controls added.
