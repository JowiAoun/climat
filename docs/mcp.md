<!--
SPDX-FileCopyrightText: 2026 Jowi Aoun
SPDX-License-Identifier: CC-BY-SA-4.0
-->

# MCP server

`climat-mcp` lets an AI assistant answer weather questions with Climat's data. It speaks the
[Model Context Protocol](https://modelcontextprotocol.io) over stdin & stdout. The assistant starts
it and stops it, so there is nothing to keep running.

It shares the app's cache, saved places and units. "What's the weather?" with no place means the
place that is open in your app.

## Setup

`climat-mcp` is installed beside the app. Find the command for your install:

| Install | Command |
|---|---|
| `.deb` | `climat-mcp` |
| Flatpak | `flatpak run --command=climat-mcp io.github.JowiAoun.Climat` |
| Windows `.msi` | `%LOCALAPPDATA%\Climat\bin\climat-mcp.exe` |
| Built from source | the full path to `build/release/mcp/climat-mcp` |

### Claude Code

```sh
claude mcp add climat -- climat-mcp
```

Add `--scope user` before `climat` to have it in every project.

### Claude Desktop

Open Settings, then Developer, then Edit Config. Add this and restart the app:

```json
{
  "mcpServers": {
    "climat": {
      "command": "climat-mcp"
    }
  }
}
```

With the Flatpak, split the command into parts:

```json
{
  "mcpServers": {
    "climat": {
      "command": "flatpak",
      "args": ["run", "--command=climat-mcp", "io.github.JowiAoun.Climat"]
    }
  }
}
```

### Cursor & Gemini CLI

The same block goes in `~/.cursor/mcp.json` or `~/.gemini/settings.json`.

### VS Code

Put this in `.vscode/mcp.json`:

```json
{
  "servers": {
    "climat": {
      "type": "stdio",
      "command": "climat-mcp"
    }
  }
}
```

### Codex

Add this to `~/.codex/config.toml`:

```toml
[mcp_servers.climat]
command = "climat-mcp"
```

## Tools

| Tool | What it answers |
|---|---|
| `get_current_weather` | The weather now, today's high & low, and the names of any warnings in force |
| `get_hourly_forecast` | Up to 72 hours from now, or one whole day with `date` |
| `get_daily_forecast` | Up to 16 days |
| `get_weather_alerts` | The official warnings, with their full text. Canada & the United States |
| `get_air_quality` | The European & US indexes, each pollutant, and pollen in Europe |
| `search_places` | Places with a given name, with coordinates |
| `list_saved_places` | The places saved in the app |

The first five take a `place` ("Portland, Maine") or a `latitude` and `longitude`. The first three
also take `units`, either `metric` or `imperial`. Without it they use the units chosen in the app.

Every answer names its place, its time zone and who to credit for the data. A reading that a service
did not send is left out, so an assistant never repeats a zero that nobody measured.

## What it can reach

Every tool only reads. The server opens no port, runs no command, and cannot change a saved place or
a setting. It contacts the same weather services as the app and nothing else.

Your assistant sees what the tools return. That includes your saved places if it calls
`list_saved_places`, or asks for the weather without naming a place.

## Try it

`--fixture toronto` plays a recorded forecast with no network. The
[MCP Inspector](https://github.com/modelcontextprotocol/inspector) gives you a page to try each tool:

```sh
npx @modelcontextprotocol/inspector climat-mcp --fixture toronto
```

Messages about problems go to stderr, which most assistants keep in a log.

## Protocol versions

It answers `2026-07-28`, where every request stands alone, and the older versions that open with
`initialize`: `2025-11-25`, `2025-06-18`, `2025-03-26` and `2024-11-05`. The version is read from each
request, so one build works with old and new clients.
