# Where the numbers come from

Codex Pulse supports two sources. **Local session logs are the default.** The app-server source is opt-in in Settings.

## Local session logs

The reader looks under `$CODEX_HOME`, falling back to `~/.codex`, in:

```text
sessions/**/*.jsonl
archived_sessions/**/*.jsonl
```

It reads `event_msg` records whose payload is `token_count` and contains `rate_limits`. The quota fields include `used_percent`, `window_minutes` and `resets_at`. The app converts used percentages to remaining percentages and uses the original event timestamp.

Files are read backwards in blocks. Other named quota buckets, malformed lines and incomplete writes are skipped. The newest recorded Codex quota snapshot across active and archived sessions supplies the display. Session files are opened read-only; `auth.json` is not read. No Codex process is started and no network request is made in this mode.

### Freshness

- The popup shows when the snapshot was recorded, rather than when the file was reread.
- Snapshots older than 15 minutes are marked stale and use a grey tray dot.
- A window whose reset time has passed becomes unavailable. A passed reset is not proof of a new 100% allowance.
- Refresh only rereads local files. A new snapshot is recorded when Codex writes another quota event.
- Activity on other devices may not yet be reflected in the local snapshot.

The **Next reset** footer selects the earliest future reset among the available windows. It shows a countdown, the window name and the exact local date and time. The display updates once a second while the usage panel is visible, including seconds during the final minute. After a deadline it selects the next future reset, or waits for new data if no future time is known. The countdown does not fetch limits or assume an allowance has replenished.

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

If `codex` is installed through nvm or another shell-specific environment, KDE's desktop `PATH` may differ from bash's. Run `command -v codex` in bash and paste that absolute executable path into Settings.

Reference: [OpenAI Codex app-server protocol](https://developers.openai.com/codex/app-server/). The implementation was checked against Codex CLI 0.162.0 and local quota records; these formats may evolve.

## Settings location

Settings use Qt's `QSettings`, with organization `CodexPulse` and application `codex-pulse`. On Linux they normally live at:

```text
~/.config/CodexPulse/codex-pulse.conf
```

`XDG_CONFIG_HOME` changes the configuration root. The read/poll interval defaults to 60 seconds and is adjustable from 30 to 3600 seconds.
