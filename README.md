# Cozy train

A tiny pixel train that lives on your Windows taskbar. Its crew are your AI coding agents.

![The train rides along while agents work, an agent lifts a lantern when it needs you, and a bear asks about the sea](docs/train.gif)

When an agent is working, the train moves. When one needs you, it stops and that agent holds up a lantern. When a job is done, they make tea. There are no pop-ups and no sounds. You just glance down.

There is also a bear on board who has never seen the sea. You can talk to him.

## Get started

You need Windows 10 or 11. It was built and tested on Windows 11.

1. Download the zip from the Releases page and unpack it anywhere. (Or [build it yourself](#build-it).)
2. Run `Start train.bat`. The station opens.
3. In the **ticket office**, give your agents a ticket.
4. Ring the bell.

Windows may warn you about an unknown app, because the program isn't signed. The code is all here if you'd like to read or build it first.

To go back to the station, click the small engine icon next to the clock. It may be behind the **^** arrow. Right-click it to change the size or put the train away.

![The station, with a ticket office, a waiting room, a notice board, a bell and a train shed](docs/station.png)

## Which agents work

| Agent | Status |
|---|---|
| Claude Code | Works, used every day |
| Codex | Connects, **not yet tested in a real session**. You have to approve the hooks once in Codex. |
| Copilot CLI | Connects, **not yet tested in a real session** |
| Cursor | Connects, **not yet tested in a real session**. It can't tell the train when it needs you. |
| Gemini CLI | Connects, **not yet tested in a real session** |
| Anything else | Put `with-train` in front of a command: `with-train npm test` |

If you try one of the untested ones, please open an issue and say how it went.

## What it does on your computer

- **Getting a ticket adds hooks to that agent's own settings file**, for example `~/.claude/settings.json`. The file is copied to `<name>.before-cozy-train` first, and your other settings and hooks are kept.
- **It saves only a mood and a time** for each session, such as "working, 10:42". The hooks are handed more than that by the agent, but the train looks for the session id and throws the rest away.
- If no agent has a ticket yet, it guesses from *when* Claude Code and Codex session files last changed. It doesn't open them.
- **The train never connects to the internet.** The station is a page it serves to your own PC, on a random address, only while the window is open. That window is Microsoft Edge with its own empty profile, and Edge may make its own connections.
- Your settings, miles and stories so far are in `~/.cozy-train`.
- It's small: about 1% of one processor core while moving on the PC it was made on, and less while standing still.

## Remove it

1. Run `Disconnect agents.bat`. This takes the hooks back out.
2. Put the train away, then delete its folder and `~/.cozy-train`.

If you delete the train's folder first, nothing breaks. Agents call a small copy in `~/.cozy-train`, which just goes unheard.

## Add a passenger's lines

Everything passengers say is in [`stories.txt`](stories.txt), a plain text file with its rules at the top. Change a line, save, and click them again. No rebuild needed.

Good stories are the most welcome kind of contribution. Two rules keep it cozy: nobody ever speaks first, and nothing is ever lost because you were away.

## Build it

You need gcc, for example from [MSYS2](https://www.msys2.org/) (`pacman -S mingw-w64-ucrt-x86_64-gcc`). Put the train away, then run `build.bat`. There is nothing else to install.

| File | What's in it |
|---|---|
| `train.c` | the window, the drawing, and reading what agents are doing |
| `station.h`, `station.html` | the station and its private page |
| `talk.h`, `stories.txt` | clicking, speech bubbles, and the words |
| `connect.ps1` | adds and removes the agent hooks |
| `with-train.c` | the wrapper for any other command |
| `release.bat` | packs the zip for a release |

To draw one frame without opening a window: `cozy-train.exe --dump need 60 > frame.raw` (400 x 66 pixels, BGRA).

## Ideas

- Mac and Linux
- More passengers, and stops where they get on and off
- Friends' trains passing yours at night

## Credits

Made by [cornonthecobb8](https://github.com/cornonthecobb8) with Claude, which wrote most of the code and drew the pixel art in it.

[MIT license](LICENSE).
