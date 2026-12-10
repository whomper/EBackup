# EBackup's corpus

What EBackup's rigs and speed rows run on, besides the small inputs of the unit tests (guidelines 1.7): a real
disk's folders, made to match real ones by `tests/corpus.py`. Every name in it is made up and every byte is made
by the script from a fixed seed, so a case is the same on every run; nothing is fetched and nothing of it is
committed.

```
python3 tests/corpus.py DIR typical          the typical case in DIR
python3 tests/corpus.py DIR typical change   a week's changes to it
python3 tests/corpus.py DIR heavy            the heavy case (and "heavy change")
```

| Case | What it is | What it exercises | Used by |
|---|---|---|---|
| typical | a hard disk partition as used day to day: letters and notes (many small texts), pictures in the Atari's formats (Degas, NEO, IMG), a few songs (MOD, SND), programs with their RSC and INF, games in folders six deep, settings files of a few hundred bytes. 268 files, 3.4 MB, the largest 266 KB | the walk through many folders, many small files (one request or one file's write each), pieces of 32 KB for the songs and programs, the list and the commit at a real size | speed rows on ST:mono and Falcon-4:16 |
| heavy | a well-filled partition: three times the letters, notes, pictures and programs, folders eight deep, two files of 1 MB (an archive and a sample). 902 files, 13.8 MB | the same at three to four times the size: the file list's memory, deep paths, long files read in many pieces | speed rows on Falcon-4:16 (an ST's drive, at 17 KB/s, would take 13 minutes) |
| change (each case) | a week's use between two backups: one file in ten written again, one in twenty new, one in forty deleted | what a second backup does every day: the date and size check, only the changed files sent, old copies moved into a version, deleted files kept | the speed rows' second backup of each case |

The speed rows (`tests/hatari/speed.py`) time each case backed up to a folder on the drive, and then its week's
changes. The rows to the Gateway keep their small sets: Hatari's emulated network (FAKESTNG) carries some 2 KB/s,
so megabytes through it would time the emulator, not EBackup.
