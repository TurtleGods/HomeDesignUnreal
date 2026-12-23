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
- Disable only Homeform access and restart. The user must be denied while their other applications remain usable. Startup requires connectivity. Once signed in, editing does not poll AuthService. Cloud operations reuse the in-memory access token and refresh it within 60 seconds of expiry or once on a 401. A revoked grant may therefore remain usable until the current JWT expires (currently one hour). A 403 is not retried and does not sign the user out. If AuthService rejects the refresh token, or HomeDesignApi still answers 401 after a renewal, the login screen returns over the open design. Unsaved edits stay in memory and the same account must sign in again. Network failures and temporary server errors leave the session alone.
- Several Homeform windows of one Windows user share the stored credential. A system-wide lock lets one window renew at a time. Each renewal first adopts a newer stored token of the same account. A rejected window removes the stored credential only if it is the token that window sent. Open two windows, save to the cloud from each in turn past token expiry, then restart: no window should be asked to sign in. The editor automation test Homeform.Login.Callback with -HomeformLiveCloud repeats this with the signed-in desktop session: windows holding spent tokens renew in turn and a last one starts from the stored credential. Run several editors on it at once to exercise the lock. Rejected or failed sign-in requests log their HTTP status under LogHomeformAuth.
- Choose **登出並離開**. Confirm or save outstanding edits. The next launch must require Google sign-in. Logout clears the local credential and requests revocation of this session only. It leaves the browser's Google account signed in.

## Manual cloud storage

The production client saves JSON locally first. Save and Save As upload that snapshot to HomeDesignApi. Save As creates a distinct project. Background editing, startup and idle time do not upload anything. The local-auth editor and automated design demos never upload to production. The cloud picker fetches 50 projects per page. Opening downloads to a new local copy under Projects/Cloud and preserves previously saved copies. External packs or local models are not bundled.

The desktop stores the project ID and GCS generation per account and absolute file path in GameUserSettings. Moving the file creates a separate cloud project on the next save. A stale version (412) leaves the local save intact. Use Save As to keep both versions. Failed uploads do not retry in the background. Account access does not encrypt local files.

For an explicit production integration check with a signed-in desktop user, run the editor automation test Homeform.Cloud.RoundTrip with -HomeformLiveCloud. It rotates the existing desktop session at startup, uses a random project ID for a small test file and conditionally deletes that test file. Without the flag only local checks run.

## Design assistant

**AI 設計助理** in the left panel sends a description to HomeDesignApi (`POST /api/ai/rooms`) with the signed-in user's access token. The model key, the `ai.use` permission check, the monthly allowance and the usage records all live on the server; see the HomeDesignApi README. The desktop never calls the model provider and holds no key.

The server answers with a plain rectangular room: its size and up to 30 built-in pieces (chair, sofa, bed, table, cabinet, sink, cooktop, fridge, ceiling light), measured in centimetres from the left and back walls. The desktop checks the answer again, skips pieces it does not know, keeps every piece inside the walls and builds an ordinary design from it. **建立這個房間** opens that design as a new, unsaved project, after the usual prompt about unsaved changes; the design that was open is never modified, and nothing is written to disk or the cloud until the user saves. A further message in the same conversation sends the last proposed room back so the assistant changes it rather than starting over. The conversation is kept in memory only.

Each question is one paid request with its own request ID. The dialog shows the cost of the last request and what remains of the month's allowance. A reply that is lost in transit may still have been charged; it then shows in the allowance the next time the dialog is opened.

`Homeform.Ai.Room` checks how a described room is read and placed. `-HomeformDesignSmoke` builds one in the scene. Neither calls the server.
