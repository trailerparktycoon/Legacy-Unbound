# Changelog

What changed for players in each Legacy Unbound release. Bring your own
disc: no release holds any of the game's files.

## v0.9.11 (beta)

A fix for the Switch. Plays online and on LAN with 0.9.10, but not with 0.9.9
or older.

### Fixes
- **Watching a movie to the end on the Switch.** The game stood still after a
  movie for about as long as the movie had played. After the whole intro that
  was long enough for it to close with an error. It goes straight on now.

## v0.9.10 (beta)

Bug fixes only. Doesn't play online or on LAN with 0.9.9 or older: update every
console.

### Fixes
- **Four-player levels load as fast as in 0.9.8 again.** With four players on
  one device, 0.9.9 took almost two seconds longer on the Switch, and up to
  half a second longer elsewhere. The wait for the game's spoken lines before
  a level starts had grown; it's 7.35 seconds at most now. Some lines can be
  cut off: on the Switch about as many as in 0.9.8, on slower Android devices
  a few more, and there the level starts sooner than before.
- **The game goes on when the host drops out of a two-player game.** If the
  host's game crashed or lost its connection, the other player got
  "Connection lost" after 20 seconds. Now the other player keeps the game and
  becomes the host, and others can join it.
- **Four players again after the first host leaves.** A game held three
  players at most once the player who started it had left. Now someone else
  can take that place, or they can come back to it.
- **LAN and online games keep their speed in the Tower on the Switch.** With a
  Switch in the game, the Tower could run up to 14% slow for everyone after a
  death. When the Switch falls behind now, it skips some of the extra
  pictures between the game's own until it has caught up.
- **Flames at the edge of the screen.** At 60 fps, a fire partly off the
  screen could lose most of its flame for a moment when the camera moved
  fast. That's fixed in the places where I saw it.
- **See-through things are drawn in the right order.** Thin bright lines
  could show along the wooden beams under a bridge in widescreen, and one
  slime's splash could cut into another. Some potions have their whole shadow
  again too.
- **Android: no long black screen after leaving the first film.** When you
  pressed Home during the first film and came back, the screen could stay
  black for about five seconds.

## v0.9.9 (beta)

Doesn't play online or on LAN with 0.9.8 or older: update every console.

### New features
- **Your own settings in LAN and online games.** Graphics, button pictures,
  both volumes, stereo, screen position and the compass are each player's
  own, on every platform: changing one no longer changes it for everyone,
  and joiners no longer play with the host's. The difficulty and Multiplayer
  Mode are still shared.
- **Choose your disc image; no more renaming.** The `.iso` can have any name
  and stay in any folder. In the launcher, click **Game files** (or press
  Play, or drag the image onto the window); in the game, the start screen
  asks when it finds none, and has a **Game files** line to change it later.
  That works on Windows, Mac, Linux, the Steam Deck and the Switch with a
  pad, and on Android the start screen's line opens the picker it already
  had. It's checked to be the US Xbox release before it's taken. HD textures
  are made from the same image. A `gdl.iso` or a `disc` folder already next
  to the game keeps working with nothing to do.
- **What each button does.** The start screen has a **Controls** page: the
  attacks, turbo moves, potions and items, each beside the button or key you
  have for it, with the Switch's letters on a Switch pad and the keyboard's
  keys when there is no controller. A new player sees it once before the
  first Play.
- **Android says when it finds no controller,** on the start screen, instead of
  sitting there without a word.
- **Restart now, right in the options.** Frame Rate and HD Textures need a
  restart. Change one under **Options > Graphics** on the title screen and
  **Restart now** appears under the list: it starts the game again for you,
  on every platform. On Android it's there after importing an HD texture pack
  too, so there's no more closing the app in Recents.
- **Online and LAN games say who left.** When a player leaves, loses the
  connection or joins mid-game, everyone else sees it for a few seconds at
  the top left, with the hero's name in the hero's colour.
- **Invite friends from any device.** In an online lobby, press RB (R on the
  Switch) for an invite link and a QR code to scan with a phone. A copies the
  link on the PC, Mac, Linux and Steam Deck, so no keyboard is needed, and
  opens the share menu on Android.
- **Invite links open the game on Android,** with the room filled in.
- Join online can paste a code or a link with a pad: press Y.
- **A sharper, larger launcher.** The window now opens at a size that suits
  your screen instead of always at 960 by 600, and in the Steam Deck's Game
  Mode it fills the screen at its real resolution. The start screens inside
  the game are drawn at your screen's own resolution too, up to 4K, on
  Windows, Mac, Linux, the Steam Deck, the Switch and Android. They were
  drawn at 960 by 540 and stretched. The town's firelight is smooth now,
  without rings.

### Fixes
- **Everyone sees who the game is waiting for.** In a game with three or
  four players, a joiner's screen said "Waiting for the host" even when
  another player was the one holding things up. It now names that player,
  as the host's screen already did. The title, the select screen and loads,
  where the picture froze without a word, say it too.
- **60 fps draws everything whole.** The extra pictures between the game's
  own could put a piece of one thing in the place of another that looks
  like it. Now the game says which piece belongs to what, on every platform,
  which fixes these (issue #6):
  - the hero's sword breaking in two in a swing, and enemies coming apart in
    a crowd
  - bosses' arms, wings and swords coming apart or going dark
  - portal swirls tearing as you walk around the Tower
  - flames showing between the torches
  - thin lines in the sky and the ground as the camera turns, and the ground
    torn for a moment when the camera jumps
  - waterfalls and acid flickering
  - menu letters jumping to another line, and a red block on the turbo bar
- **No more black gaps at 60 fps as the camera zooms in.** At the start of
  the Courtyard, and wherever the camera zooms like that, every second
  picture could show black gaps in the floor and walls. This was on every
  platform with the frame rate at 60 (issue #6).
- **No gaps at the screen's edge in fast camera sweeps.** At 60 fps a piece
  of the wall or floor there could be missing for one picture.
- **The light over an open portal or exit looks right.** At 60 fps the beam
  shrank to a thin column for a moment as it rose, and on the way back to
  the Tower the swirl under it could show a dark gap. A faint thin ring that
  floated up above the beam, at any frame rate, is gone too. Thanks
  @delislej for reporting this and the next two (issue #6).
- **No gap in the shop's gold.** After selling a lot, the pile of coins
  beside the scroll had a hole in it that moved up with each sale.
- **No dark line across the shop's scroll,** at any frame rate.
- **Shots stay behind the menus.** The trail of an arrow or another shot
  could show on top of the pause menu and the players' panels.
- **Locked wooden gates no longer flicker.** The pointed boards behind the
  crossbeam jumped between soft and jagged edges while you stood still.
  See-through things at the same spot, like these boards, no longer swap.
- **Windows and other platforms stay in step online and on LAN.** Games
  between them came apart when an enemy looked for a target with no player
  in reach, as by the second locked door in the first level. Thanks
  @jrickter88 for reporting.
- **The Forest boss no longer pulls games apart.** Its camera worked
  differently on Windows than on Linux and the Mac.
- **More ways online and LAN games could come apart are fixed,** among them
  another player's button press arriving late just as a level loads, and an
  explosion in world 10.
- **Online and LAN games: closing Graphics or Buttons takes its scroll off the
  screen.** It could stay there until the next level.
- **Your characters survive a full drive, a crash or a flat battery.** A save
  that was cut short could replace the good one. The last good save now stays
  until the new one is complete, a damaged save is read from its last good
  copy, and the game says when a save fails.
- **A LAN or online game that doesn't start no longer affects later saves.**
  After one, new characters could be lost when the game closed, though it had
  said they were saved.
- **Problem reports no longer include your sync key.** With sync turned on, a
  report could hold it.
- **Android: coming back from the app's icon is safe.** When playing from a
  disc image, that could stop the game from reading it.
- **Android: a wrong folder or image no longer replaces game files that
  work.** What you pick under Game files is checked first.
- **Switch: disc images work on a card with no `tmp` folder.** The game
  refused all of them there.
- Saved volumes are heard from the start, instead of only once a slider
  moves.
- **Android's Back works everywhere before the game.** It now answers the
  update, game files and HD textures boxes, and on the start screen's main
  menu it leaves the app as Home does. A pad's B still does nothing there.
  Back during the daily update check leaves the app too; it could start the
  game anyway, or crash.
- **Android: no black strip after typing.** On an AYN Odin 2, closing the
  keyboard with a connected keyboard's Enter could leave a black strip along
  the bottom of the screen and a green outline around it. That Enter could
  also skip ahead from **Report a problem**'s text to the page after it.
- **Online games on a device that has been on for hours.** A LAN or online
  game could stop, or end with "Connection lost", at one moment every five
  hours of a Steam Deck's, Linux PC's or Android device's uptime, and every
  few days or weeks on the other systems.
- **Online play checks what the other consoles send more strictly.**
- **Online games hold up better when connections drop.** Found by playing
  hundreds of games with bad connections, crashes, leaves and rejoins:
  - A desync in a game of three or four no longer freezes everyone for a
    minute, and mending one can no longer crash a game.
  - When a player's game crashes just before a level loads, the others wait
    for the usual timeout, not up to 45 seconds.
  - Someone who joined mid-game and lost the link can come back to their
    own seat, as long as the host is still the same.
  - After the host leaves an online game, new players can join it again.
    Sometimes they were told the game had started. A player who is about to
    start playing when the host leaves stays in the game.
  - Two players can join a running game at the same time: the second gets
    in a few seconds after the first, and isn't turned away.
  - When everyone goes back to the lobby after a desync, nobody is told the
    room is full. On the Switch the room's code is kept too.
- **Joining and coming back online works in the cases that were left.** If the host
  leaves while you're loading in, you join again through the new host by itself. A
  player's place can be taken again after they leave, also when all four have been
  played, and a host whose game crashed can come back.
- **A game no longer freezes or splits when the host changes** in a few rare cases.
- Switch: holding minus and plus leaves a network game, instead of opening the
  controller screen.
- **Each class keeps the stats it bought in the shop.** Picking a class you
  hadn't played yet on a save used to wipe the strength, speed, armor and
  magic bought for its other classes, as on the Xbox.
- **Online play says why it didn't work.** A wrong room code brings you back
  to the code to correct it, and typing a new code over the old one works. If
  the room has closed, the online server doesn't answer, or hosting fails, the
  game says so. Before, a failed join left you on the main menu without a
  word. This happened on every platform.
- A quick tap of a button counts in the LAN and online lobby. Very short ones
  were sometimes missed.
- **Online games and cross-save keep all your crystals.** Starting an online
  or LAN game cut a world's crystals to 99, when most worlds ask for 100 to
  250, and turned vibration down to Low. So did moving saves with a code, a
  file or sync. This happened on every platform. Worlds already open stay
  open, but crystals that were cut have to be collected again. Update every
  device before you move saves: 0.9.6 to 0.9.8 still cut what they send and
  receive.
- **Saves you make after dropping out of an online game and coming back are
  kept.** If you hadn't saved in that game before the drop, they could be
  lost when it ended. This happened on every platform.
- **The game keeps its speed with vsync on.** On a Mac, where vsync is on from
  the start, it could play at about 70 to 90% of its speed. The Steam Deck
  could be a little slow too. It also keeps its speed on Windows, Mac and
  Linux when its window moves to a screen with another refresh rate.
- **Switch: the Tower runs at full speed with the frame rate at 60.** It ran
  at about half speed, and a little slower still after a death. Measured in
  handheld mode. In LAN and online games it's still a little slow after a
  death, but faster than in 0.9.8.
- **Switch: the secret level Cloud9 plays faster with the frame rate at 60.**
  It's too heavy for 60 pictures a second, so that level now shows 30. With
  the normal graphics settings, the other levels keep 60 in my tests.
- **Switch: LAN and online games at 60 show both of a frame's pictures.** In
  busy scenes, the screen could skip one.
- **Switch: the game keeps its speed after HOME.** The system lowers the
  processor's speed when you press HOME, and the game didn't raise it again,
  so the Tower ran at about three quarters of its speed until you started the
  game again.
- **Switch: docking or undocking during a game** could leave the last picture
  on the screen while the game went on behind it.
- **Switch: waiting no longer closes the game with an error.** That happened
  after 20 seconds on the page that says a LAN or online game has ended, or
  that the connection was lost, and after 20 seconds on the system's
  controller screen. HOME or sleep in the middle of a game could do it too.
- **Linux and Steam Deck: starting or updating the game no longer deletes your
  own folders.** A folder called `update` next to the game was deleted with
  everything in it when the launcher or the game started, and so was one
  named like a game file with `.old` after it, such as `gdl.old`. An update
  also deleted what you had put in the game's `lib` folder. That now stays,
  apart from libraries (`lib*.so`), which the update replaces. Updating from
  0.9.8 or older still does all this, so move such files out of the game's
  folder first.
- **An update that is cut off no longer loses game files.** On Windows, Linux
  and the Steam Deck, a power cut in the middle of an update could leave the
  game without one of its files. The next start now puts it back.
- **Your settings and sync key no longer get lost.** With the launcher and the
  game open together, the one that saved last could undo what the other had
  saved. Everything went back to the defaults when `gdl.ini` couldn't be read
  for a moment, or when a Switch lost power while saving it. After a full
  drive or a crash, they now come back from a copy.
- **Windows: settings and saves work in folders with accented letters**, such
  as an account's name. Before, they could fail to save there, and the
  launcher didn't find the game right beside it. Saves that 0.9.8 put in a
  misspelled folder are copied to the right one at the first start.
- **A mistyped sync key is refused** instead of starting a new one with this
  device's saves, and sync that you cancelled or turned off stays off.
- **Keep files with the game, tried again after a copy that failed, brings your
  saves.** It used to start with none, or old ones.
- **Keys on other keyboard layouts stay where you set them,** such as AZERTY's
  and the comma key, and changing a button leaves no control without one.
- The launcher: a double click no longer answers a question before you see it, and
  your HD texture picks survive a full drive.
- **A disc image that is cut short is refused at the start,** not in the middle of a
  level, and the message says what to do about it. If the drive with your disc is
  pulled out in a game, you're back at the start screen.
- **Sync no longer sends worse saves over good ones.** A device whose saves are missing,
  damaged or put back from an old backup asks you which set to keep. A Wi-Fi sign-in
  page no longer turns sync off.
- **A damaged HD texture pack no longer draws black or stops the game.** The game's own
  textures are drawn in its place, and a pack built on a full drive is never called
  finished.
- Mac, Linux, Steam Deck: the launcher finds your SD card to copy the Switch's HD pack to.
- Android: an update is offered until it is in, or you say Later.
- **Smaller fixes for one system or another:**
  - Everywhere: a game left open for more than five hours no longer jumps, 60 fps
    on a 30 Hz display can no longer run at half speed, and a room you make later
    no longer has the last room's settings.
  - Windows: when a player closes the game, the others' moves no longer reach
    the host a little late for a moment.
  - Android: a LAN game hosted on a phone is found over Wi-Fi on more phones.
  - Switch: saves sync with the update check turned off too, and the game no
    longer stays slow after one long hitch.
  - Linux: your Downloads folder is found whatever language it's named in.
  - Linux, Mac, Android: a crash always leaves its report, and can't leave
    the game hanging.
  - Save codes take the letters printed on a French, German or other keyboard.
- **The launcher's window can be resized on Windows.** Maximise did nothing
  and the edges didn't move. Both work now, and the picture fits the window
  after a move to a screen with another scaling.
- The launcher's Graphics page shows your screen's whole size on the Steam Deck.
- In an online lobby you host, the last line no longer touches the buttons under it.
- **The game is sharp on Windows screens with display scaling.** Above 100%
  Windows drew the game smaller and stretched it, menus included. It has the
  screen's real pixels now, as on the Mac. With Resolution on Auto the
  graphics card has more to draw (about 2.8 times the pixels on a 4K screen
  at 150%); pick a lower one if the game slows down.

## v0.9.8 (beta)

Doesn't play online or on LAN with 0.9.7 or older: update every console.

### New features
- **Online games recover from a desync and keep going.** When the
  players' games come apart and replaying from a checkpoint doesn't fix
  it, the host's game is copied over to whoever split off and everyone
  carries on mid-level after a short pause, on every platform. If the copy
  fails, or games come apart three times in ten minutes, everyone goes
  back to the same room and the game starts again in the Tower; nobody's
  save is touched. Thanks @jrickter88 for reporting the desync and
  suggesting recovery from the host's state.
- Desync reports save the session's button presses, and Report a problem
  sends them along.

### Bug fixes
- The stats after a level show their labels again: Gold, Kills and Exp.
  beside their numbers, as on the Xbox. They were missing on the Mac,
  Linux, the Steam Deck, the Switch and Android. Thanks @delislej for
  reporting.
- 60 fps: moving the cursor in a menu no longer draws letters of the old
  and the new highlighted line half way between the two, with others
  missing, for one picture. This happened on every platform. Thanks
  @delislej for reporting.
- 60 fps: in a crowd of the same enemies, or among the planks of broken
  barrels, a piece of one is no longer drawn stretched across to the one
  beside it for one picture. This happened on every platform. Thanks
  @delislej for reporting.
- 60 fps: walking through the Forsaken Province's gate no longer shows a
  green band across the left of the picture for a moment as the camera
  swings round. This happened on every platform. Thanks @delislej for
  reporting.
- Android: the game runs at its own speed again with vsync on. Since 0.9.7
  it ran about 10% fast on phones and handhelds, and at 60 fps the picture
  jumped ahead about three times a second while moving. Thanks @delislej
  for reporting.
- Windows: the light that sweeps across menu frames (the shop, inventory,
  character select, stats, save and load, game over) shows, as on the Xbox
  and the other platforms. Those frames looked flat.
- Android: the save screens say "device storage" and "your device"
  instead of "PC HardDisk" and "turn off your PC".
- Android: the game no longer rarely closes right as it starts.
- Online: two things that could make players' games differ are fixed:
  a wide screen could change how far-away enemies fade (a 16:9 and a 21:9
  player in one game), and picking a target could read a position that
  was never set. Neither is confirmed as the cause of #14. Thanks
  @jrickter88 for reporting.
- Quitting, or restarting from the start screen, no longer crashes on the
  Switch or on other platforms that draw on a separate thread.
- Launcher: building an HD pack fetches a missing upscaler model again
  and tries once more, instead of failing.
- Switch: syncing saves with a sync key keeps working after the first
  time (no saves were lost).

## v0.9.7 (beta)

Plays online and on LAN with 0.9.6.

### New features
- **Android's Back works everywhere on the start screen.** The back gesture,
  or a handheld's Back key, goes back a page on every start-screen page
  (Saves, the room code, Find a game, the lobby, the update and notice
  pages), as B does, and in the game it does what the controller's Back
  does.

### Bug fixes
- A Switch Pro Controller, Joy-Cons and other pads with Nintendo-style
  letters now go by position on Windows, the Mac, Linux and the Steam Deck
  too, as they already did on the Switch and Android: the bottom button
  confirms.
- Join online: typing a T in the room code types T again, instead of
  changing the letter. Contributed by @jrickter88, who also reported it.
- Android: when an update needs **Install unknown apps** turned on, going
  back from that setting carries on with the update, instead of starting
  the game without it. Thanks @delislej for reporting.
- Report a problem: B, Esc or Android's Back puts the keyboard away and
  keeps your text, and a second press leaves the page (one press with
  nothing typed). On Android, Back works on the report pages.
- Report a problem: the empty box shows its hint steadily instead of
  blinking, and the cursor blinks only once you've typed. On Android the
  first press or tap opens the keyboard.
- 60 fps no longer flickers on phones with a 120 Hz screen, such as the
  Galaxy S23, or with vsync off, the PC's default: the frame drawn in
  between now comes half way between the game's own, instead of just before
  the next one. On Android the screen runs at 60 Hz while you play. Thanks
  @delislej for reporting.

## v0.9.6 (beta)

Doesn't play online or on LAN with 0.9.5 or older: update every console.

### New features
- **Cross-save.** Move your characters between devices from the new
  **Saves** item on the start screen, or the launcher's Play page: with a
  code (good for 3 days or 10 downloads), with sync between paired devices,
  or with a `.lus` file. The saves an import replaces are backed up first,
  and Restore a backup puts them back.
- **HD textures on Android.** Import a pack built on your computer under
  Options > Graphics > HD Textures, or by pressing and holding the app's
  icon. The smaller 2x pack is the one to use.
- **Take back your place online.** A player whose connection dropped can
  rejoin their own seat with the room code within five minutes, while the
  others play on. Contributed by @jrickter88.
- **Button pictures you choose.** Options > Controls > Buttons > Pictures:
  Auto, Xbox or Switch, on every platform. On Android, handhelds with
  Nintendo-style letters now go by position.
- **Clearer graphics options.** Resolution is shown in pixels, each device
  is offered what suits its screen (up to 8x for Android on a 4K TV), and
  anti-aliasing and anisotropic filtering change as you play.
- **Settings are saved as you change them**, so closing the game on an
  options page no longer loses them.
- **Report a problem on Android** sends online and works with a controller
  and the on-screen keyboard.
- On Android, the game goes back to the start screen after a LAN or online
  game instead of closing.

### Bug fixes
- Enemies land their attacks again on the Mac, Linux and the Steam Deck, the
  Switch and Android.
- Online and LAN: when a player leaves or drops out, their character leaves
  the level and the others play on, instead of the game stopping on
  "Please reconnect the controller".
- Online and LAN: the host no longer crashes when a player times out.
- The power-up list shows the right names and scrolls through every slot.
  Contributed by @jrickter88.
- Menu text no longer runs off the screen. The Graphics page says
  **Anisotropy** for anisotropic filtering, and Auto shows its resolution as
  lines, like "Auto (1440p)".
- Android: vsync is on from the first start.
- Android: no more black screen after switching apps or turning the screen
  off.
- Android: the picture stays the right way up on the Ayn Thor and other
  clamshells.
- Android: a possible fix for flicker at 60 fps on Adreno graphics.

## v0.9.5 (beta)

Plays online and on LAN with 0.9.4.

### Android
- Legacy Unbound now runs on Android: phones, tablets and handhelds such
  as the Anbernic RG552, 64-bit with Android 7 or later. It plays the
  movies, keeps a crash report, picks your disc image or folder with the
  controller, and updates itself from the releases. Face buttons work by
  position, as on the Switch, also on handhelds labelled the other way
  (the RG552).
- Known limits in this first Android release: the app closes after a LAN
  or online game; there are no touch controls yet.

### HD textures
- A **Style** choice on the launcher's HD textures page: Classic, or
  Detailed, with more surface detail on heroes, monsters, items and
  weapons.
- Building a pack is faster: about 8 minutes instead of
  13 on a fast graphics card.

### Multiplayer
- Quick chat in LAN and online games: hold Back (minus on the Switch) and
  press the D-pad or the top face button, or F1 to F5 on a PC keyboard,
  for one of five phrases everyone sees.
- Online on a slower connection, the game adds a frame or two of input
  delay instead of leaning on corrections, so other players slide back
  into place less often. A player who joins mid-game is counted in too.

### Switch
- Anisotropic filtering is on at 16x by default, for sharper floors and
  walls at no cost to the frame rate. A `gdl.ini` from an earlier version
  keeps its setting: turn it on in Options > Graphics > Anisotropic Filter.

## v0.9.4 (beta)

Doesn't play online or on LAN with 0.9.3 or older: an older copy joining
a 0.9.4 game is told "The host is on a different version".

### Multiplayer
- Join a game already under way. The new player's game catches up first,
  then they drop straight in: after 30 minutes of play, about 2.5 minutes
  on a Switch and less on a PC. A seat someone left stays empty for the
  rest of that game.
- Games that drift out of step fix themselves instead of ending the
  session for everyone.
- Smoother online play: on a slow connection, other players glide into
  place after a correction instead of jumping.
- Find a game shows about how far away each room's host is, lists the
  closest open rooms first, and Quick join picks the closest one.
- Invite links on the PC, Mac and Linux: an online host copies a link to
  the room with Ctrl+C (Cmd+C on a Mac). Join online also takes a pasted
  code or link.

### Everything else
- HD textures in one click: the launcher's **Make HD textures** button
  gets the upscaler and builds the pack in one go.
- Much less CPU on the PC, Mac, Linux and the Steam Deck: the game rests
  while it waits for the next frame instead of keeping a core busy.
- A black box on the title screen is gone on the Mac and the Switch.
- A `disc` folder holding only `VIDEO_TS` gets a plain explanation and a
  pointer to `gdl.iso`, in the launcher and the game.
- Switch: levels load about a quarter faster with HD textures, there is
  more headroom for four-player games, and online play copes better with
  slow connections, as on the PC.

## v0.9.3 (beta)

Plays online and on LAN with 0.9.2.

- HD texture packs build straight from a `gdl.iso`, without extracting
  the disc first.
- Portable mode on the PC, Mac, Linux and the Steam Deck: a `portable.txt`
  beside the game keeps its saves and settings in a folder next to it. The
  launcher can switch it too ("Keep files with the game").
- The update screen shows the release's notes before it installs
  anything, in the launcher and on the start screen.

## v0.9.2 (beta)

Doesn't play online or on LAN with 0.9.1 or 0.9.0.

- Online and LAN: every player gets all 8 of their own save slots in a
  multiplayer game, not a share of them. Existing saves carry over.

## v0.9.1 (beta hotfix)

Plays online and on LAN with 0.9.0.

- Mac and Linux: when the game can't find the disc files, it says what's
  missing and where to put them, instead of closing without a word.
- Launcher: a `gdl.iso` is checked before the game starts, so a bad or
  wrong image is caught up front.

## v0.9.0 (beta)

The first public build: the whole game running natively from the
player's own disc on Windows, Linux and the Steam Deck, the Mac and the
Switch, with LAN and online play across all of them. The README's
[Known issues](README.md#known-issues) lists what to expect in this beta.
Each platform is one download: a zip for Windows, the Mac and the Switch,
and a tarball for Linux and the Steam Deck.

### Windows PC
- The game runs as a native 64-bit `gdl.exe`, with no console window and
  no Visual C++ redistributable to install.
- `gdl-launcher.exe`: settings, finding the game files, HD textures and
  Play, in a scene of its own. A release finds the disc next to the game.
- Fullscreen toggle (Alt+Enter, F11) and a desktop-sized window by default.
- One zip, `legacy-unbound-windows-x64.zip`: unzip it and run
  `gdl-launcher.exe`.
- Updates: the launcher checks for new releases, downloads the Windows zip,
  verifies it and swaps its files in. Your settings and saves stay as they
  are.

### Nintendo Switch (homebrew)
- `gdl.nro` runs the game from the Homebrew Menu, docked or handheld,
  with sleep and resume, HD rumble and crash-safe saves on the SD card.
- 60 fps by default (in-between frames timed from the real vblank), or a
  locked 30. It has its own CPU clock setting and a render thread.
- Switch button prompts in the game's own places (A/B/X/Y by position),
  including over HD textures. A Pro Controller works on Control Style, and
  PLUS is START.
- Four players, with the controller screen on minus+plus.
- Self-updates from the start screen. The game can be started a second
  time from the same Homebrew Menu session.

### Linux and the Steam Deck
- A Linux folder build: unpack and run, with fullscreen in the Deck's Game
  Mode, the launcher, HD textures, movies and self-updates from the release
  tarball.

### macOS
- An Apple Silicon build, Legacy Unbound.app, with the launcher, HD
  textures, movies, online and LAN play and updates, on a par with the PC.

### Graphics
- Widescreen (Hor+) on by default, including the wizard's letterbox bars
  and the edges of the picture, with nothing popping in or standing idle
  there.
- About 60 fps: a frame drawn between each two of the game's. It stays on
  in LAN and online games, scripted scenes and big fights.
- Internal resolution scaling, anisotropic filtering and MSAA.
- HD textures: a pack built from your own disc, with the port's picks, in
  the launcher and on the Switch.
- Options > Graphics in the game's own menus.
- Faster drawing on both platforms, and faster boot and level loads.

### Audio
- The original sound and music on a software mixer, with windowed-sinc
  resampling and finer mixing.
- No clicks when a sound is cut off, restarted or panned. A peak limiter
  replaces clipping in big fights.
- The game's movies play on every platform, in LAN and online games too.

### Input
- Controllers and the keyboard, with keyboard bindings and controller
  remapping.
- Options > Controls > Buttons: per-player button remapping, and the
  on-screen prompts follow it.

### LAN and online play
- LAN play between PCs, Steam Decks, Macs and Switches, finding a host on
  any subnet.
- Online play through the project's server, with Host online and Join
  online by room code. The game connects directly where it can and goes
  through the relay where it can't. The lobby shows which.
- Input delay from the measured round trip, rollback netcode in every
  session, and reconnects after a lost link or a console's sleep.
- Lobby: rejoin, ready-up, removing a player, signal bars, and copying
  the room code.
- Back to the start screen when a session ends. A refused joiner is told
  why.
- Each player brings their own characters into a game and keeps what
  they earn. No save files cross the network.
- Room settings in the host's lobby: listed or code only, two to four
  players, closed to newcomers, the difficulty, and whether shots pass
  through, stun or hurt other players. A Find a game list of open rooms,
  and quick join.
- Games survive their host leaving, on a LAN and online: another player
  takes over as host, and online the room and its code move with them. A
  Best connection hosts room setting also moves the host's place, at a
  level load, to the player with the best links.
- Joiners send their presses to each other directly as well as through
  the host, so other players' moves show up sooner.
- A console behind a VPN, or with a second network, still gets a direct
  path online.
- Games through the server stay under its packet limit.
- Desync fixes found by long soaks: four-player games, PC and Switch
  together (one maths library on every platform), and the Cemetery. A
  level now ends on the same frame on every console, after a go-back too.

### Reporting a problem
- Report a problem, on the start screen and in the launcher: describe
  what happened, see every file that will be sent, then send it privately
  or with a GitHub issue form filled in (the game shows a QR code for
  it). After a crash the next start offers to report it. Nothing is ever
  sent without you choosing to.

### Gameplay fixes (matching the original)
- Spawners, turbo attacks, joining players and message scrolls behave as
  on the Xbox.
- Tower crystals, the Sumner menu and world portals work on 64-bit builds.
- Bag drops no longer crash, and the Jester's bomb looks right.
- Players' name tags stack instead of overlapping.

### Saves
- Save folders, signatures and free space as on the Xbox. Saves are kept
  safe on the Switch's SD card if the console is switched off mid-write.
- The load and save menus don't stutter.

### Crashes
- A crash or a fatal error writes a report (`crash-*.txt`, `fatal.txt`)
  next to the log instead of closing silently or hanging.
