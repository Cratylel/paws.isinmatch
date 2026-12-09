# paws.isinmatch

A client-side Ion / Northstar plugin for Titanfall 2. In the lobby party list:

| Party member | Name color |
|---|---|
| Not a friend, not in a match | white |
| Not a friend, in a match | gray |
| Friend, not in a match | blue |
| **Friend, in a match** | **green** (91, 255, 31) |

The green is the one the in-match scoreboard uses for party members
(`TEAM_COLOR_PARTY`). Selected, you, owner/admin and muted rows keep their
usual colors. Green shows only while `playerListUseFriendColor` is 1 (the
default). The same list control is used for community chatrooms, so friends in a
match show green there too.

## Why a plugin and not a script mod

The party list is a native control. The game picks each name's color in
`client.dll`, and Squirrel can neither see a member's "in match" flag nor color
a single row. The plugin patches that one color choice at load time (a 9 byte
jump to a small trampoline) and puts the original bytes back when it unloads.
It looks the spot up by byte pattern and does nothing, and logs a warning, if
the pattern is not found exactly once (for example after a game update).

## Install

Copy the contents of `dist/paws.isinmatch/` (or extract `paws.isinmatch.zip`)
into `Titanfall2/R2Northstar/`, so you end up with:

```text
R2Northstar/mods/paws.isinmatch/mod.json
R2Northstar/plugins/paws.isinmatch.dll
```

Restart the game. `R2Northstar/logs` should contain an `ISINMATCH` line saying
the party list was patched. Ion may log that loading from `plugins/` is
deprecated; it still loads the plugin.

## Development

Needs a mingw-w64 cross compiler (`x86_64-w64-mingw32-g++`, or set `MINGW_CXX`).

```sh
python3 tools/package.py   # build/paws.isinmatch.dll, dist/paws.isinmatch/{mods,plugins}, dist/paws.isinmatch.zip
python3 tools/check.py     # signature in client.dll, DLL exports, dist contents
python3 tools/probe.py     # loads client.dll and the plugin under wine, checks the patch
```

The probe runs the plugin's real callbacks against a copy of `client.dll` that is
loaded but never executed. **It does not draw the lobby**, so the color itself
needs the in-game check below.

## In-game checks

1. Join a party with a friend who is in a match: their name is green.
2. The same friend outside a match: blue.
3. A non-friend in a match: gray. A non-friend outside a match: white.
