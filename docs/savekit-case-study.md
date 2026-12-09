# Case study: profiling Savekit

[Savekit](https://github.com/FelixDoan2005/savekit) is my small C++ library for saving and loading game data.
I used Tracekit to find where its save and load time goes.

## Setup

- Savekit gets Tracekit through CMake's FetchContent, only when `SAVEKIT_ENABLE_PROFILING` is on.
- A new tool, `savekit-profile`, saves and loads one large game 1000 times.
- The game is about 20 KB, because the real sample files are under 100 bytes and too small to time.
- Each of the six steps is wrapped in `TRACEKIT_SCOPE`, and the trace is opened in Perfetto.

Measured on an i5-1335U laptop, Windows 11, clang-cl, Release build.

## Result

Totals over 1000 save and load rounds, from Perfetto's area selection:

| Step | What it does | Average per call | Share of time |
|---|---|---|---|
| `read_file` | disk to bytes | 10.88 ms | 91% |
| `write_file` | bytes to disk | 0.65 ms | 5% |
| `save_game` | game to bytes | 0.12 ms | 1% |
| `load_game` | bytes to game | 0.11 ms | 1% |
| `wrap_payload` | adds header and checksum | 0.11 ms | 1% |
| `parse_file` | checks header and checksum | 0.09 ms | 1% |

![Perfetto's area selection, showing read_file at 10.88 s of 11.97 s](savekit-perfetto.png)

Three more runs gave the same picture: `read_file` was 89% to 92% of the time.
Reading the file took about 17 times longer than writing it.

## Looking closer

`read_file` reads one byte at a time, so that was the first suspect.
A quick test showed it is not the main cost:

| Part of `read_file` | Time |
|---|---|
| Opening a file straight after writing it | 13 to 14 ms |
| Opening a file that was not just written | 0.02 to 0.03 ms |
| Reading 20 KB one byte at a time | about 0.36 ms |

Most of the time is spent opening a file that was just written.
This is probably Windows antivirus scanning the new file, but I have not proved it.
A real game rarely reads a save straight after writing it, so normal loads should be much faster.

## Next steps

- Find out for certain why opening a just-written file is slow.
- Read the whole file in one call instead of one byte at a time.
- Profile again as Savekit grows.

## What this shows about Tracekit

- It plugged into another project with a few lines of CMake and no changes to Savekit's library code.
- One trace showed which step to look at first.
- The scope only said which step was slow, not why, so the obvious guess still had to be checked.
