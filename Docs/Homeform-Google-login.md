# Homeform Studio Windows login

## Google Cloud console

1. In the AuthService Google Cloud project, open [Google Auth Platform → Clients](https://console.cloud.google.com/auth/clients?hl=en).
2. Choose **Create client** → **Desktop app**, name it **Homeform Studio Windows**, and select **Create**. Leave existing web clients unchanged.
3. Download the JSON to a private directory outside Git. In **Audience**, add test users if the external application is in testing. These users still need Homeform access in AuthService.

## Register in PigeonBoss

Use matching local builds of AuthService, the Laravel proxy and the React portal. Apply the AuthService compatibility schema before using the new endpoints. It adds three optional columns to Applications. Keep the shared `GOOGLE_CLIENT_ID` unchanged.

1. Sign in as a management administrator. Open **應用程式 → 新增應用程式**. Enter **Homeform Studio** and key `homeform`. Leave self-sign-up off. For an existing row use **服務設定**.
2. Choose **匯入 Google OAuth JSON**, select the downloaded Desktop app JSON, verify the displayed client ID and save. Repeat to rotate. Saving without a new file preserves credentials. Do not distribute the JSON with the Windows client.
3. Assign enabled Homeform access and a role to each approved user. Accounts must already have a verified Google login linked to their AuthService identity. An email match alone does not grant access.

The portal forwards only the selected client fields. AuthService protects desktop secrets using its Data Protection key ring. Keep the key ring available across restarts. Protect key material independently before production use. The local portal backend must point to the new local AuthService rather than an older running container.

## Local test without deployment

With the local AuthService PostgreSQL container running and the Windows editor built, run `Scripts\run_local_login.ps1` from PowerShell. The script starts an isolated AuthService process at `127.0.0.1:5187` with migrations disabled, then runs the editor in game mode. Closing the game stops that process. Use `-CheckOnly` to verify the public client configuration without launching the game.

The editor-only `-HomeformLocalAuth` option uses a separate Windows credential entry. The packaged app always uses HTTPS and the production host. The local database must have its own Google-linked user, role and access grant.

## Verification

- `GET http://127.0.0.1:5187/api/desktop/homeform/google` returns only the public desktop client ID. A 404 indicates no desktop client at that route.
- Start Homeform using a fresh Windows user. The editor stays locked until the browser and server complete sign-in. Reject a non-member and a role-less member before testing an approved user.
- After login, exit normally and restart. AuthService must rotate the refresh token without another browser prompt. Windows Credential Manager stores it under `HomeformStudio/auth.pigeon-packet.com/homeform`.
- Disable only Homeform access and restart. The user must be denied while their other applications remain usable. During use the client rechecks every ten minutes. Transient network failures get up to four additional minutes of retries. Startup requires connectivity.
- Choose **登出並離開**. Confirm or save outstanding edits. The next launch must require Google sign-in. Logout clears the local credential and requests revocation of this session only. It leaves the browser's Google account signed in.

Local project files remain on the PC. Account access controls the application and does not encrypt or sync local files.
