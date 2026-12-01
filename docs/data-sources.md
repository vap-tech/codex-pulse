# Where the numbers come from

Codex Pulse supports two sources. **Local session logs are the default.** The app-server source is opt-in in Settings.

## Local session logs

The reader looks under `$CODEX_HOME`, falling back to `~/.codex`, in:

```text
sessions/**/*.jsonl
archived_sessions/**/*.jsonl
```

It reads `event_msg` records whose payload is `token_count` and contains `rate_limits`. The quota fields include `used_percent`, `window_minutes` and `resets_at`. The app converts used percentages to remaining percentages and uses the original event timestamp.

Files are read backwards in blocks. Other named quota buckets, malformed lines and incomplete writes are skipped. The newest recorded Codex quota snapshot across active and archived sessions supplies the display. The quota reader opens session logs read-only and works offline.

### Freshness

- The popup shows when the snapshot was recorded, rather than when the file was reread.
- Snapshots older than 15 minutes are marked stale and use a grey tray dot.
- A recorded window whose reset time has passed is displayed as 100% remaining with the timer idle until a new snapshot arrives. An explicit zero usage window with no timer also appears at 100%. A missing window stays unavailable.
- Refresh rereads the local quota files. A new snapshot is recorded when Codex writes another quota event.
- Activity on other devices may not yet be reflected in the local snapshot.

If no usable snapshot exists, use Codex in your terminal, then refresh. `CODEX_HOME` must match the directory used by that terminal session. Subscription windows may be absent for API-key usage.

Inspect the local result without opening a window:

```sh
QT_QPA_PLATFORM=offscreen ./build/codex-pulse --read-local
```

The command prints quota information and the recording timestamp as JSON. It exits with status 1 when no usable window is available.

## Codex app-server

Choose **Codex app-server** in Settings to let the installed CLI obtain current account limits. Codex Pulse starts:

```sh
codex app-server --listen stdio://
```

It initializes the JSON-RPC connection, calls `account/rateLimits/read`, and accepts `account/rateLimits/updated` notifications. When multiple quota buckets are returned, it prefers `codex`. It never starts a prompt or model turn.

This mode uses the CLI's existing login and can access the network through the CLI. Codex Pulse does not read or store credentials or display raw server diagnostics. Failed reads clear the previous values; subsequent polls retry.

Codex Pulse searches the desktop `PATH` first and then checks nvm's Node installations. It prefers a matching numeric nvm default when that installation contains Codex. For other shell-specific installs, run `command -v codex` in bash and paste the absolute executable path into Settings.

Reference: [OpenAI Codex app-server protocol](https://developers.openai.com/codex/app-server/). The implementation was checked against Codex CLI 0.162.0 and local quota records; these formats may evolve.

## Free resets

The **Free resets** tab reads the `rateLimitResetCredits` summary from the same full `account/rateLimits/read` response that Omarchy uses. It shows the reported available count and each returned expiry in local time. The nearest expiry is first and has a live countdown. Credits with a known deadline drop from the list when it passes. If Codex supplies only a count, the tab shows that count and marks the expiry details as unavailable.

In local quota mode, **Check with Codex** reads the free reset balance once using the existing CLI login. **Check free resets online through Codex** in Settings enables periodic checks while still reading usage percentages from local files. With **Codex app-server** as the usage source, the tab updates with the usual account poll. The tab provides a read-only view of the [banked resets on your account](https://help.openai.com/en/articles/20001498-how-resets-work-in-codex).

## Settings location

Settings use Qt's `QSettings`, with organization `CodexPulse` and application `codex-pulse`. On Linux they normally live at:

```text
~/.config/CodexPulse/codex-pulse.conf
```

`XDG_CONFIG_HOME` changes the configuration root. The read/poll interval defaults to 60 seconds and is adjustable from 30 to 3600 seconds.
