# Cabinets, frontends and the command line

How to start one game by itself (from a command, a shortcut, or a frontend such as LaunchBox), and how to run the
whole collection on a cabinet without a mouse.

## Start one game

Give the launcher program `--play` and the game's id ([the list](#game-ids)). The launcher's window does not open: the
game starts straight away, with the settings, controls and ROM set the launcher has for it.

| System | Command |
| --- | --- |
| Windows | `sf3comp-launcher.exe --play sfiii3` |
| macOS | `/Applications/SF3comp.app/Contents/MacOS/sf3comp-launcher --play sfiii3` |
| Linux | `./sf3comp-launcher --play sfiii3` |

- **Open the launcher normally once first**, and show it your ROM folder. A game whose set it has not found says so
  instead of starting.
- **Full screen**: switch on Full screen on the launcher's Settings tab, or add `-- --fullscreen` to the command. What
  comes after `--` goes to the game: `sf3comp-launcher.exe --play sfiii3 -- --fullscreen`.
- **Quitting the game ends the command too**, so a frontend comes back by itself. In a Windows batch file, use
  `start /wait "" sf3comp-launcher.exe --play sfiii3` to wait for it.
- In a frontend, add each game with `sf3comp-launcher.exe` as the program and `--play <id>` as its parameters.
- Start games this way, not with the game's own program (`sfiii3.exe`): that one does not have the launcher's
  settings unless it is told them.

## A cabinet without a frontend

The launcher can be the cabinet's menu. On its **Settings** tab, the **Start up** card has:

- **Open with the computer**: the launcher opens when you sign in.
- **Launcher full screen**.
- **Start a game**: one game, a random one, or a random favorite, started full screen as the launcher opens. Quitting it
  comes back to the launcher.
- **Restart and shut down**: adds both to the in-game menu (its System tab) and to the launcher.

## Arcade controls that are a keyboard

An encoder that the computer sees as a USB keyboard works. Set the game's controls to the keys it sends on the
launcher's **Controllers** page, for both players. The launcher and the in-game menu have keys of their own, which cannot
be changed, so the encoder has to send these as well:

| To | In the launcher | In a game's menu |
| --- | --- | --- |
| Move | arrows | arrows |
| Choose | Space or Enter | Space or Enter |
| Go back | Esc (to the tabs) | Backspace |
| Change tab | Esc, then left and right | up to the tabs, then left and right |
| Open or close the menu | | Esc or F1 (and Tab, if no control uses it) |

So a stick that sends the arrows, a button that sends Space or Enter and one that sends Esc are enough:

- **To leave a game**: Esc, up past the tabs to the row at the top of the menu, then **Quit game**, chosen twice (the
  second press confirms).
- **To close the launcher** (when it is full screen): Esc, then right past the last tab to the X.

An encoder that the computer sees as a gamepad needs nothing set for the menus: Start and Select (Back) together open
the in-game menu.

## Game ids

| Game | Id |
| --- | --- |
| Street Fighter III 2nd Impact | `sfiii2n` |
| Street Fighter III 3rd Strike (990608) | `sfiii3n` |
| Street Fighter III 3rd Strike Definitive | `sfiii3` |
| Street Fighter III 4rd Strike | `sfiii4n` |
| Street Fighter III New Generation | `sfiiin` |
