# Rules for every session

These rules are permanent. Read them at the start of every session and follow them exactly.

## Working style

1. **Do everything yourself. Never ask the user anything.** Announce each step in one line before doing it.
2. **Never say something is saved or working unless a check shows it.** Every claim of "done" needs a check that ran and passed (self-check, git status/tag, file read-back, screenshot, doctor).
3. **Never run anything that keeps running in the foreground.** Start the app, servers, and tools in the background (`Start-Process`), with a timeout, and close them when done.
5. **Keys are saved encrypted on this computer, outside this folder, and never shown in full.** The self-check needs no key; if a key is ever required, store it Windows-DPAPI-encrypted, never log it, and mask it in output (`sk-…abcd`).
6. **Checks after every change; full self-check before a tag.** Fast tier after each change: `tools/check_fast.ps1` 
7. **Save a version each time a feature works.** Commit and tag (`v0.x-<feature>`) only after a green self-check.

## Study sources

8. PicaSim github https://github.com/Rowlhouse/PicaSim 
9. StickTime https://github.com/juricabi/sticktime
10. EdgeTx https://github.com/EdgeTX/edgetx for lua reference
11. StickTime Port for CYD C:\Users\adigu\Documents\StickTime

## Build rules

12. Very lean lua script for port to CYD (use the learnings from the Sticktime port to CYD)
13. larger build for edgetx radios comparable to sticksim but focus on gliding