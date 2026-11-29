# Pass 12

Pass 11 did not publish: its Android checkout pinned an older Hydra revision
and WorldRuntime contained a malformed character literal/duplicated code.
This pass rebuilds the menu changes from the last successful source, pins
both CI jobs to the same Hydra revision, and retains original tile atlas
rendering and the new native GLES2 surface. Component initialization uses
the original Lua adapter where supported; native gameplay handlers remain
in place. Explicit original menu layer names, scaled borders, Rev 1
animation selection, localization and normalized expanded templates are
retained. This is not full original Lua integration.

Android application label and package ID changed. Persistent APK signing
uses a user-provided private PKCS12 key in Actions secrets; unsigned-by-
persistent-key builds are test artifacts only. Existing published package
certificate is checked before replacement. See SIGNING.md.
