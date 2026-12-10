# EBackup: where 0.6 stands (10 Dec 2026)

Picked up from here when the work starts again. Delete this file before 0.6 is released.

## On main since 0.5 (all checked: make, make test, make gatetest, the Hatari rigs)

- Turns shortened (a43731c44): the status line drawn in a turn of its own after a step that took its slice
  (Falcon-4: 55 -> 45/50 ms), EBACKUP.INF saved over several turns (ST: 110-125 -> 85-95 ms).
- The files pane (d0d4c0c2f): "1012 bytes" kept apart from the date; State 8 wide, names of 12 letters fit.
- The real-world corpus, guidelines 1.7 (6cfcace8c): tests/corpus.py, docs/CORPUS.md, its rows in speed.py.
- make shots, guidelines 1.5 (e8deb1f19, 9c6e0ab5e): docs/compare.png and docs/restore.png, approved
  10 Dec 2026, in the README.
- Restore's versions (e7b45edbe): a line's fields read right, so "on the Atari now" shows and a set's versions
  their bytes; the dialog 51 characters wide.
- README Tests: the real-hardware sentence, guidelines 1.6 (52e16774c).
- A file kept open from read to read (c4230ddde): no Fseek far into a big file each time; a 6 MB file from a FAT
  disk 201.7 s -> 28.6 s (tests/hatari/bigfile_test.py). The program always; the accessory only under MiNT.

## Next

0. The accessory on a single-tasking TOS still opens and seeks for every read: read a whole piece per open
   where the turn allows (adaptive, never over the turn's limit). Proposed to the owner 10 Dec 2026; into 0.6
   unless the owner says otherwise. Then open the next file (or read the next piece) while the Gateway's
   answer is awaited, which helps most with many small files.

1. The 0.5 EBACKUP.LOG from a Falcon backup to the Gateway, with the Gateway's log (Gateway 1.90,
   backupgate 1.2 times each backup's pieces) and STING.INF's ALLOCMEM line: awaited, promised this week.
   Read the sending / answer / gap times from them.
2. Then decide on two pieces in flight: branch pipeline-pieces (9f28198cc, cfd64d272) with common's
   http_send/http_recv patch (sent to the hub, held). The netns rig measured 67 -> 111 KB/s at a 32000-byte
   window, 70 -> 77 KB/s at 16 KB. Land it only if the log shows the gap between pieces is the cost.
3. 0.6, one candidate with all of the above: tools/bump.py, the gate (make, make test, make itest,
   make gatetest, backup_test both ways, look_test, par_test, acc_test, speed.py on ST:mono and Falcon-4:16
   with the corpus rows), the hub's go, then the Release workflow on main.

## Branches

- corpus-wip and shots: merged into main; to be deleted (the deletion was refused from this session and
  waits for the owner's word there).
- pipeline-pieces: held, see Next 2.
