CV3 PC port - an unofficial PC port of Castlevania III: Dracula's Curse
=====================================================================

HOW TO PLAY

1. Put your ROM of "Castlevania III - Dracula's Curse (USA)" in the "rom"
   folder. Any file name works. The game is not included: use a ROM you
   made from a cartridge you own. The European and Japanese versions are
   different games and won't work.
2. Run the game: cv3.exe on Windows, ./cv3 on Linux.

If the ROM is missing or is a different version, the game says so and
doesn't start. It checks the CRC32 of the ROM, without its 16-byte
header: ED2465BE.

Windows may warn that the program is from an unknown publisher, because
it isn't signed. Click "More info", then "Run anyway".

On Linux the game uses the system's SDL2 library, which almost every
desktop has. If it says libSDL2 is missing, install it (Ubuntu/Debian:
sudo apt install libsdl2-2.0-0; Fedora: sudo dnf install SDL2).


CONTROLS

Keyboard:
- Arrow keys: move
- X: jump (A)
- Z: attack (B)
- Enter: Start
- Right Shift or Backspace: Select (switch characters)
- Esc: menu
- F11 or Alt+Enter: fullscreen
- F10: smooth motion on/off
- F9: run-ahead (0, 1 or 2 frames)

Game controllers work too. The Guide (home) button opens the menu.


OPTIONS

The menu opens at startup and whenever you press Esc. It has three save
slots, the randomizer for a new game (on the NEW GAME page), and OPTIONS.
Your choices are saved in cv3.ini next to cv3.exe. Everything that isn't
in the original game is off until you turn it on:

- display filters and aspect ratio, smooth motion, run-ahead
- widescreen (16:9, and the game plays on the wider screen)
- no sprite limit and no flicker
- fast doors, air control, stair jumps, fast character swap
- modern difficulty: unlimited lives, restart at the checkpoint
- randomizer: enemies, bosses, starting character, allies
- Famicom sound: the music and effects of the Japanese Famicom version,
  with its extra sound chip. Also put your ROM of Akumajou Densetsu
  (Japan) in the "rom" folder, then set MUSIC to FAMICOM. (Without
  it, MP3s of the soundtrack can be used: see famicom-ost\README.txt.)


ABOUT

Source code, credits and license: see LICENSE and THIRD_PARTY.md, and the
project's GitHub page.

This is a non-commercial fan project. It is not affiliated with or
endorsed by Konami. Castlevania is a trademark of Konami Digital
Entertainment. The game itself is not part of this download.
