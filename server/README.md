# MSM 1.0.2 authentication protocol

The original iOS 1.0.2 binary uses HTTP requests to
`https://auth.bigbluebubble.com/auth.php` before SmartFoxServer login.
The local reconstruction never contacts this host. The Android APK builds
and starts LocalAuthServer.java automatically on an ephemeral 127.0.0.1
port, then sends an actual HTTP GET over a loopback socket after preload.
No PC process, internet connection, public port or third-party login is
required. A random per-process X-MSM1-Local-Key header restricts requests
to the app's own client. This header and the local server port are new.

## Recovered request format

All auth routes append `g`, `lang`, `client_version` and `oudid`.
The local client uses g=msm, lang=en, client_version=1.0.2 and a random
installation ID (the exact original g value is not yet established).
All values should be URL encoded. Do not use real account passwords.

| Operation | Query fields | ARM string-reference range | Local support |
| --- | --- | --- | --- |
| registerNewAnonUser | canon=1&t=anon | 0x1f1ca4–0x1f1e44 | yes |
| authWithAnon | u,p,t=anon | 0x1f2518–0x1f270c | yes |
| registerNewUser | u,u2,p,p2,c=1,t=bbb | 0x1f2204–0x1f246c | no |
| authWithEmail | u,p,t=bbb | 0x1f27c8–0x1f29bc | no |
| registerNewGameCenterUser | u,p,p2,cgc=1,t=gc | 0x1f1f08–0x1f2140 | no |
| authWithGameCenter | u,p,t=gc | 0x1f2a78–0x1f2f10 | no |
| authWithFacebook | u,p,fai,t=fb | 0x1f2fd8–0x1f3204 | no |

Other observed endpoints: friends.php?b=...&s=...&c=sync&t=fb|gc&f=...&g=...&lang=...;
util.php?c=rs_verify&u=...&g=...&lang=... . Not implemented.

## Response

The ARM response parser references these keys at 0x1f0d00–0x1f1020.
It interprets ok as truthy, error as integer, message/bbbId/sessId/cmd/
username/password/serverIp as strings, and friends as a collection of
integer IDs. cmd values canon, sync and rs_verify have dedicated branches.
The exact production server response is not available. Example local
registration response (illustrative values only):

```json
{
  "ok": true,
  "error": 0,
  "message": "",
  "bbbId": "1",
  "sessId": "local-session",
  "cmd": "canon",
  "username": "local_generated",
  "password": "generated-local-password",
  "friends": [],
  "serverIp": "127.0.0.1"
}
```

Local return login uses cmd="" and a fresh random session. Errors have
ok=false, error=5, message; 5 is the response parser's default error code
(0x1f0cc4), not a verified production bad-password code. Unsupported
methods are explicitly rejected. The auth credentials and installation ID
are saved in app-private storage; session is regenerated each successful
request. The local single-player ID 1 and generated credentials have no
relationship to BBB accounts. Original login.xml has anonymous login
commented out, so automatic anonymous registration is an intentional
local adaptation, not a claim of original UI parity.

## Lifecycle and limitations

The server is packaged as Java source in the APK, and is stopped on
activity destruction. Tests run on the host JDK without Android.
After auth, the native game loads Plant Island and renders its Rev 1
composition into a small Hydra software framebuffer displayed by Android.
The next stage now connects to the embedded SFS2X binary server with a local
session adaptation. See [SFS.md](SFS.md) for wire framing and world commands.
The original production login schema is still not fully recovered. Facebook, email and Game
Center account features remain unsupported; no actual third-party
credentials should be entered. Original authentication used HTTPS; the
local implementation uses HTTP only on the loopback interface.
