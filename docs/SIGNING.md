# Persistent APK signing

The application ID is com.bigbluebubble.singingmonsters.v1. Android app IDs
require every dot-separated segment to begin with a letter; a final .1
segment is invalid. The Java namespace remains com.bigbluebubble.msm1
so JNI names are unchanged.

Generate a dedicated private PKCS12 key **once** on a trusted computer.
Do not commit it to the public repository or paste the private key into chat.
Use a strong password and keep an offline backup.

PowerShell (JDK and optionally GitHub CLI installed):

```powershell
keytool -genkeypair -keystore msm1.p12 -storetype PKCS12 -alias msm1 -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=MSM1 Reconstruction"
[Convert]::ToBase64String([IO.File]::ReadAllBytes((Resolve-Path .\msm1.p12))) | gh secret set MSM_KEYSTORE_B64 --repo mlnitoon2/MSM1
gh secret set MSM_KEYSTORE_PASSWORD --repo mlnitoon2/MSM1
```

Enter the same keystore password at the GitHub CLI prompt. Alternatively
add both secrets in Settings > Secrets and variables > Actions. The first
contains the complete single-line base64 encoding of the PKCS12 file.
The second contains its password. Never rotate or delete this key without
an explicit migration plan.

Re-run the Android workflow after configuring the secrets. It assembles a
debug APK, re-signs it with the persistent key, verifies the certificate
against the prior published APK if the package matches, and only then
publishes MSM1.apk. Without the two secrets it still builds and uploads an
ephemerally signed development artifact but does not replace the published
APK. Do not install this artifact if you want future signed upgrades.

The old org.msm1.reconstruction app and the new application ID are separate
Android applications. Install the first persistently signed new-package
APK once; subsequent builds preserve that app's save data as long as the
certificate and application ID remain the same. Version codes use the
monotonically increasing workflow run number.
