# Changelog


## FullDex 1.9.4 (18 December 2026)

- **3DS games: Play (Emulator) on Windows and Linux.** A 3DS game's menu has Play (Emulator) under Play: the game plays in FullDex's own 3DS emulator (Azahar's core), with no need to prepare it first, and with FullDex's glass pause menu (save states with pictures, Auto Save State and Resume on Start, Undo Last Save and Load, cheats, Free Camera and the Pokemon tools), the one-screen battle buttons, Widescreen World and Battle Zoom. Not on the Switch, whose 3DS games are always built.
- **3DS games: a Pokemon tile in the pause menu**, in the built games and the emulator: Pokemon Center, your party (order, moves, forget, relearn, nickname, take an item), the bag (use, give, TMs), Quick Hatch, Shiny Hunt, Nuzlocke Tracker and Boss Retry. The menu stays two rows of five, with Save and Load on one tile and Touch Screen moved into Settings.
- **Ultra Sun and Ultra Moon: a free camera and a longer view.** FREE CAMERA turns and tilts the camera round you, and the neighbouring areas' ground and the sea are drawn out to the horizon, so the world no longer stops at the edge of the screen.
- **Native Emerald** (English Emerald, Windows). Put On This PC, Put On My Switch and Put On My Phone build Emerald from your own ROM into a native game in widescreen and 3D, with following Pokemon drawn from your own HeartGold or SoulSilver ROM, battle speed, a randomiser, a Nuzlocke tracker and the Repel prompt, its menus in every language.
- **The Hub: Red, Blue, Yellow, Gold, Silver and Crystal.** Their boxes (20 to a box), party and Pokedex are in the Hub and the Bank; Pokemon move between them as the Time Capsule allows, and on to the newer games as Pokemon Bank does.
- **GBA and Game Boy games: MUSIC** (Sound): the game's music on its own, from off to 100%, with its sounds and cries left as they are. In the Game Boy games the music is on or off.
- **GBA and Game Boy games: fast forward music in time.** While a song is being recorded the game's own sound plays in order; then the recording takes over exactly where you were in the song, and carries on after fast forward until the game changes song. The Game Boy games' songs are recorded too.
- **Ruby and Sapphire: no more crackle in the sound.** The steady noise about six times a second, from power-on, is gone.
- **One folder per game.** Each game's save, save states, cheats and backups sit in a folder of their own, and SAVE FOLDER on the ROMs page shows or changes it. Your saves, and a ROM hack's cloud saves, are found as before.
- **ROM hacks: battles known in more hacks.** Where a hack has moved the game's battle code, FullDex now knows a battle by the battle's own code in memory, so the battle layouts work there too.
- **RetroAchievements offline.** On Android, with RAOfflineProxy running, achievements are earned offline and sent later; elsewhere ra_host in settings.cfg sends them to a proxy of your own.
- **Dual screens: DUAL SCREEN WIDE** (#340). The second-screen mode that puts the touch screen on the second display (EXTRA TOUCH before) keeps this display in the one-screen widescreen view, and menus made with the touch screen show the top screen alone at full height.
- **Pause menu: pictures for the settings** (Zoom, Fast Forward, Fast Speed, Slow Motion, Auto Save State, Resume On Start, Turbo A and the sound settings), four to a page two by two.
- **DS games at 60 fps: no stray picture after a screen capture.** For a moment after the game captures the screen (a battle's start, a fade), no in-between picture is made from the captured one.
- **GBA games: less work per frame** (PR #385 by Tripp Lyons). The menus and the HD filter are drawn again only when they change, flight's cloud fog is blurred faster, and the settings are read once instead of every frame.
- **Android: a smaller download** (PR #386 by Tripp Lyons). The phone app is about 15% smaller (16 MB rather than 19 MB), built with link-time optimisation and only the one entry point Android needs; Android 9 phones still start it.
- **DS games: less work per frame, and fixes for rare crashes and glitches between threads** (PRs #382, #383 and #384 by Tripp Lyons). The widescreen picture, the screens' composing and the Companion's game data do less repeated work: the Companion reads SoulSilver's data in a fraction of the time on a phone, and the game list no longer pauses now and then. On a phone with a Qualcomm Adreno graphics chip, checking the widescreen picture's edges no longer reads them back from the chip. The pictures are the same as before.
- **iPhone and iPad: native Platinum, HeartGold and SoulSilver get FullDex's own pause menu, with save states, the Companion, the Pokedex and cheats.** The menu replaces libntr's plain list. SAVE STATE and LOAD STATE work with the ten slots (a state lasts while the game is running). The Companion and the Pokedex read the game's own save, so the party, bag, badges and seen and caught counts show as they do in the emulated games. Cheats list the codes that change the save (money, medicines, Poke Balls, badges, TMs and HMs, the National Pokedex, and Fly in HeartGold and SoulSilver), with their button combinations; codes that patch the game itself cannot work on the native games and are left out. Achievements stay off for these three games.
- **iPhone and iPad: the app works like Android's.** Add ROMs opens the Files picker, and ROMs, zips and saves open with FullDex from other apps. Saves, save states, cheats and settings can each use a folder of your own. Import Save, Import A Theme, Your Picture and a game's Import A Picture work. Add To Phone Home Screen, links in place of QR codes, phone-sized settings rows and touch vibration, and QUIT GAME goes back to the game list instead of closing the app.
- **iPhone and iPad: native DS games play through iOS's own OpenGL ES** (and through ANGLE where the app has it), the game holds while FullDex is in the background, and a device without OpenGL ES 3.0 plays the game in the emulator instead.
- **Black 2 and White 2: the X menu is made for one screen** (PR #395 by Volcano08). On a single-screen layout the menu's buttons sit in the bottom right corner, at a sharp whole-pixel size, with a bar along the bottom whose ✕ closes it. Boundless Black 2's Definitive Edition also gets its Options screen on one screen, whole type icons and ability banners in battle, HP boxes that stay at the edges, and 3D cutscenes as one tall picture.
- **FireRed (first release) and Ultra Violet 1.22: Fly, PC Boxes and the bag's actions in the Companion** (PR #389 by MoWerr). They worked only with FireRed's later revision.
- **Omega Ruby and Alpha Sapphire: moves show for a Pokemon that knows fewer than four** (#387). On the merged layout, FIGHT showed no moves at all (not even back) for a Pokemon with one or two moves, such as a newly caught Poochyena. Each move now shows on its own, and empty places stay empty.
- **3DS games: the 1.9.2 battle fixes are really in** (#262, #264, #372). FullDex 1.9.2 and 1.9.3 shipped the new X, Y, Ultra Sun and Ultra Moon settings with the older 3DS engine, so on PC X and Y still lit every battle button, and Put On My Switch, Phone and iPhone built with the 1.9.1 kit. The PC programs and the FullDex Builder kits are now all built from one engine, named in tools/3ds/engine.txt, and a release build stops if any 3DS piece is from another.
- **GBA games: ZOOM AND LOOK AROUND keeps the zoom you chose** (#356). On Linux and the Steam Deck, a zoomed-out view pulled back in to 1x and out again every few seconds while you walked: the camera's clock overflowed. It no longer does (Windows could do the same after about half an hour).
- **DS games: turbo works on the widescreen battle buttons** (#391). Holding A with TURBO A on, or a controller's own turbo button, pressed FIGHT or a move once and then nothing in the widescreen battle layout (Big + Small was fine). TURBO A now reaches the battle buttons, and each turbo press is a separate tap the game sees.
- **DS games: a dump that is still encrypted says so instead of starting to a white screen** (#338). Some DS dumps keep the start of the game (its secure area) encrypted the way the cartridge stores it, which only a real DS can undo, so the game crashed at once to a white screen. FullDex now lists such a dump as Needs Decrypting (Still Encrypted: Use A Decrypted Copy on its page), and choosing it says to use a decrypted copy of your dump. Every other dump and ROM hack plays as before.
- **GBA games: no more clicking in the sound at normal speed with REPEL PROMPT on** (#374, #296, #271). REPEL PROMPT checked your Repel every few frames by running a piece of the game between frames, which put a click in the sound each time (on phones, the Switch and Steam Deck above all). It now reads the steps left straight from the save in memory, so the sound is as clean as with the prompt off, and the prompt still opens when a Repel wears off.
- **GBA ROM hacks start again instead of a white screen** (#381). Since 1.9.2, a GBA hack that none of FullDex's widescreen patches fit (Gaia, AshGray, Quetzal, Gold & Soul, Emerald Rogue and others) was given Pokemon Gold's Game Boy widescreen patch: it showed Gold's box art in the list and started to a white or black screen. A GBA game never takes a Game Boy patch now, so these hacks play at their own 4:3 as they did in 1.9.1, and FullDex looks at the GBA ROMs again once to put the list right.
- **Pokémon Sun and Moon** (#285). Your own dump of Sun or Moon (any region) shows in the game list with its picture and is prepared once on your PC, as Ultra Sun and Ultra Moon are, then plays in widescreen at 60 fps with FullDex's menus and its X menu, party, bag and battle screens laid out for one screen. Its save is kept and backed up like the other 3DS games' (Manage Saves).
- **BATTLE ZOOM** (Display; Black, White, Black 2 and White 2 in widescreen; off to start): battles drawn 1.25x or 1.5x further out, so the Pokémon look smaller and sharper and more of the field shows; the battle's boxes and menus stay as they are.
- **EXP ALL, PERFECT IVS and NO EVS** (the DS games: CHEATS, off to start). EXP ALL gives every Pokémon in your party that can battle all the Exp. Points and EVs of a win, as if it had fought (eggs and fainted Pokémon get none), in Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2 and White 2 of every language, found in your ROM by the game's own code (the first Japanese Diamond and Pearl excepted). PERFECT IVS keeps your party at 31 in every IV and NO EVS at none, their stats worked out again.
- **HeartGold and SoulSilver: smooth battle and menu transitions in widescreen** (PR #320 by Tripp Lyons). The way into a battle, the party ball, the battle's panels and see-through attacks line up across the wide screen, hovering Pokémon keep their platforms at full width, and the FIGHT cursor stays clear of the rocking party ball.
- **GBA games: CONTROLS > KEYS AND BUTTONS**, the same keys and buttons as the DS games.
- **3DS games on PC: FPS COUNTER and SMOOTH SCALING shared** with the DS and GBA games, both ways.
- **The Hub's Pokédex: which saves it counts (Show and View), an entry for each Pokémon, and each region counted, with tiles, completion bars and region cards** (ideas from #169 by Coolman4128).
- **The Hub's Bank: boxes of your own outside every game.** Pick a Pokémon up in one game or the Bank and put it down in another, a newer game only, with both saves backed up first and every write read back. With it: the Summary, Living Dex, Select Several, Find A Pokemon, Check Its Moves, box wallpapers from your own ROMs, Snapshots, Import Save from other emulators, Where To Catch, and Game Tools (Mystery Gift from your own Wonder Card files, Trainer Card, Nuzlocke Report). Edit (off to start) adds the editor, Change Many and the bag. Checked ROM hacks' saves are read, and some written (Radical Red, Unbound, Renegade Platinum, Heartfelt Gold and others). Ideas from PKForge.
- **Pause menu: the buttons' hint is the same size on every page** (DS and GBA).
- **Pokémon Boundless Black 2's xdelta makes its hack.** A patch is read up to 256 MiB (a window's own cap): a hack that rewrites most of its ROM, as Boundless Black 2 does, is mostly new data in its patch, and its 73 MiB was turned away as "CAN'T READ THE PATCH" by the 64 MiB cap. Put `boundless-black-2-v1.1.0.xdelta` beside your clean Black 2 (USA, Europe) ROM as usual. The patch needs the exact dump it was made for (No-Intro's, CRC-32 `D4427FD1`): an older dump whose DSi area was read wrong (a 2012 frieNDS Black 2 among them) is turned away, and the list now says NONE OF YOUR ROMS IS THE DUMP THIS PATCH WAS MADE FOR instead of claiming no ROM was added. A patch over 256 MiB says THE PATCH IS TOO LARGE instead of CAN'T READ THE PATCH. Its messages are in every language.
- **The C-Gear no longer breaks one screen** (Black 2, White 2, Boundless Black 2). With the C-Gear on, the X menu, battles and the rest stayed hidden until it was turned off and the game started again. Its turn on and turn off questions, answered by touch, now show on screen too.
- **Game Boy hacks are listed.** Crystal Legacy and other Game Boy hacks show as their own games, marked Game Boy, instead of being left out or shown as the game they were made from. Red, Blue, Yellow, Gold, Silver and Crystal no longer show under Romhacks as well.
- **GBA soft reset from a controller.** A + B + Start + Select now reaches the game; Start and Select together were always taken for the pause menu.
- **Auto Save State no longer pauses the game** each time it writes. The Switch stopped for about a second every few minutes in Boundless Black 2.
- **Switch: the game list with a single ROM.** With one ROM FullDex started it at once, and Quit Game left FullDex.
- **Android: a home screen shortcut to a 3DS game** opens it instead of crashing.
- **Export Save** says when the save is still empty, instead of exporting a blank file.
- **The keypad's Enter works in the pause menu** (#398).
- **HeartGold and SoulSilver: trainers, battles and menus look right again** (PRs #388 and #390 by tripplyons). Trainers stay whole as they walk in and send out their Pokemon, the native battle and evolution wipes are back, the PC menus and Yes/No questions show their cursor, choosing a move to forget keeps its fifth row in view, and the level-up gains and totals stay clear of the battle message.

## FullDex 1.9.3 (15 December 2026)

- **Native DS Builder:** The launcher automatically downloads the repaired tools when building a game. Fixes Windows and Linux builds for this PC and for Switch.

## FullDex 1.9.2 (14 December 2026)

- **The Discord link works again** (#333). The About page and Support FullDex's QR code use the new invite, which doesn't expire.
- **GBA games: keys you give the directions or buttons in KEYS AND BUTTONS no longer also press L or R** (#292). The usual keys (W and S for R, Q and A for L, X, Z, the arrows) only act when no action has been given that key: with W, A, S and D made the directions, up and down also held R and left held L, so the Pokemon and Bag menus took no up, down or B.
- **3DS games: Auto Save State and Resume on Start** (#214), as the DS and GBA games have. On the Save and Load pages of a 3DS game's menu, both on to start. The game keeps a state of its own, apart from the ten slots, every minute and as the menu opens (on the Switch, as you quit), and when you quit; next time it starts where you left it. A soft reset starts the game afresh.
- **Ultra Sun and Ultra Moon: the battle button you're on glows** (#264). With a controller nothing showed which of FIGHT, BAG, RUN and POKEMON A would press; the chosen one now has a gold glow that pulses about once a second.
- **iPhone and iPad: FullDex fills the screen again** (#341). 1.9 and 1.9.1 were built with an older iOS toolkit, so iOS showed FullDex letterboxed, at an older iPhone's size, on phones newer than it (the iPhone Duo above all). The iPhone download is built with the newest toolkit again.
- **Linux and Steam Deck: 3DS games no longer start to a blank screen with NVIDIA** (#338). Under a Wayland desktop (Bazzite, KDE, GNOME), NVIDIA's OpenGL ES could not draw on the game's window, so the game ran and played its sound with nothing to see. When that happens the game now plays with Vulkan instead, by itself. Unless you chose OpenGL ES in Graphics, nothing to set.
- **GBA games: steady sound at normal speed on phones with a 120 Hz screen and on the Switch** (#271, #296). Where FullDex paces the game by the clock rather than the screen (a 120 Hz phone whose screen doesn't hold the picture, the Switch), the game's sound now keeps the pace as it does with vsync: a frame runs early when the sound is about to run out and waits when there's plenty. Before, the clock and the sound drifted apart, and the sound came out slow and crackly while fast forward sounded right.
- **GBA games: no picture jumping side to side on wide phones** (#271). Where the game left the wide columns on the right black for a moment, the picture flipped between centred and wide many times a second; it now stays centred for half a second before going wide again.
- **A ROM hack's save no longer copied over its game's own save** (Renegade Platinum and other hacks that keep the game's code). When FullDex looked at such a hack before it had finished checking it, the step that puts back a save played since 1.6 took it for the clean game and copied the hack's save over the game's own (the old one kept beside it as `.before-1.6.1`). That step now runs only for a ROM known to be clean.
- **A DS game built for this PC can still be played in the emulator, and its native build deleted** (Linux, Steam Deck and Windows). Once Put On This PC has built a game, its Game Options show Play (Native) and Play (Emulator), and Put On This PC becomes Delete Native Build, which takes the native build away so the game plays in the emulator as it did before. The save is the same either way. Before, there was no way back to the emulator.
- **Native Platinum on a phone: a new game no longer gets stuck in Professor Rowan's introduction.** His two touch-only questions (do you understand, and touch the Poke Ball's button) could not be answered in a layout without the touch screen. A now answers YES and presses the Poke Ball's button, and B answers NO, as in FullDex's emulated Platinum; touching still works. Phone and iPhone builds.
- **RetroAchievements offline with RAOfflineProxy** (raofflineproxy.com). On Android, when its proxy is running FullDex sends its achievements through it as each game starts, so they are earned with no connection and sent once you're online again; nothing to set up in FullDex. On a PC or handheld, `ra_host=` in settings.cfg (for example `ra_host=127.0.0.1:8080`) sends them to a proxy there. Casual mode only, as before.
- **Game Boy: Red, Blue, Yellow, Gold, Silver and Crystal, in widescreen.** Put your own `.gb` and `.gbc` dumps with your GBA games and they are listed as Game Boy games. In widescreen the picture is 16:9: the map either side is drawn from the game itself, and people beyond the old edges are there and walking about. Battles and menus keep the game's own 160 columns, with its background colour either side. Saving in the game, Continue, save states and the pause menu work as for the GBA games, and Gold, Silver and Crystal keep their clock. For the US and European English cartridges; other languages and hacks play at the Game Boy's own size for now.
- **X and Y: battle buttons light only the one you're on, and Outlines off takes the outlines out of battles too** (#262). The two bottom-left buttons no longer stay lit, and with Outlines off the black lines are gone from battles as well as the overworld.
- **Native HeartGold and SoulSilver on phones: steadier, and ROM hacks** (PR #344 by Tripp Lyons). Fixes for phones' 64-bit builds (music that didn't load, an opponent's HP bar after a switch, a crash after Fly) and Put On My Phone builds Sacred Gold, Storm Silver and Renegade Platinum natively. Build the game again with Put On My Phone to get them.
- **DS games: smoother fast forward and battles** (PR #345 by Tripp Lyons), with less work done again on frames that don't change.
- **Native HeartGold, SoulSilver and Platinum: the emulator's single-screen layouts, and a steady 60 fps on the Switch.** Native builds now lay the screens out as FullDex's emulated DS games do: the wide overworld, the menus, Bag, Pokedex, Town Map, the Underground and battles, the screens played only by touch, and the Running Shoes bar under HeartGold's and SoulSilver's X menu. On the Switch they hold 60 fps in the overworld, the menus and battles, and the game no longer pauses for a moment on battle moves, the X menu and the Running Shoes while it reads its files; loading a save is faster too. Build the game again to get them.
- **GBA games: smooth fast forward on the Switch and clock-paced screens** (#352). Fast forward no longer falsely trips the unpaced-vsync fallback or multiplies catch-up ticks by the fast-forward speed (which ran up to 16 frames per shown picture and stuttered even at 120 FPS). Hidden fast-forward frames now skip software PPU scanline rendering and unused audio resampling, fit within each display refresh, and boost the Switch's clocks while fast forwarding.
- **Switch: Report A Bug (`diagnostics.txt`) now includes Horizon OS / memory details and the session logs** (#352), reading `game.log` through the open log stream and attaching `game-previous.log` when reporting from the launcher after quitting a game.
- **Native HeartGold, SoulSilver and Platinum: a card shows how to use the touch cursor.** On the screens played only by touch (the Ruins of Alph puzzles, signing the Trainer Card, the Pokeathlon, Poffin cooking, digging in the Underground and the Ball Capsule seals), where there's no touch screen to tap (on the Switch, when docked), a card slides up saying the right stick moves the cursor and pressing the right stick touches. It's FullDex's own glass card, as for achievements, in every language FullDex has, and goes after five seconds. Build the game again to get it.
- **Switch and PC: native Platinum, HeartGold and SoulSilver start the first time** ("you need sphaira"). A game just built with Put On My Switch (or Put On This PC) closed at once the first time FullDex started it, with "The software was closed because an error occurred" or a black screen: the game looked for the DS's settings file (`firmware.bin`) in its folder and the builder never made one. Starting the game's own `.nro` on its own made the file, which is why it then worked from FullDex too. FullDex now puts the default settings file there before starting the game. Nothing to build again.
- **Native Builder 1.9.2:** FullDex fetches the updated native builder kit automatically so newly built Platinum, HeartGold and SoulSilver games include the single-screen layouts, 60 fps Switch pacing, the touch cursor card, and a clean return to FullDex on Quit Game (stopping the scene worker threads before SDL exits). Existing native games must be built again with the updated kit to receive these improvements.
- **Companion: party and map toggles are now separate** (DS games, Companion menu). COMPANION PARTY and COMPANION MAP can each be turned on or off on their own, so you can hide the minimap while keeping the party panel (or show only the map, both, or neither). HUD LAYOUT chooses Column or Corners when both are on. Existing settings are preserved.
- **Native DS builds: sub-screen VRAM and register writes stay in bounds** (PR #361 by Tripp Lyons), preventing heap corruption on 64-bit native HeartGold, SoulSilver and Platinum builds.
- **HeartGold and SoulSilver: built-in cheats fixed** (#313). Wild Shiny Encounters, No Wild Encounters and Complete National Pokedex now patch the right instructions and pointers across all regional versions.
- **Companion HUD: no ghost trails when dragging the party or map overlay** (#355). The live and frost overlay textures now clear their previous area when the HUD moves.
- **Settings: custom cheats, save states and settings folders stay set after playing a DS game.** Launching and closing a DS game no longer resets custom folder paths or launcher display options in `settings.cfg`.
- **Launcher: Continue Playing banner respects the active console tab** (#359). Switching to the GBA or 3DS tab no longer shows a DS game in the Continue Playing card.
- **Windows and macOS: desktop shortcuts work for DS ROM hacks** (#350). Creating a desktop shortcut for a ROM hack now launches it directly with `--rom` using a safe filename and distinct key instead of failing.
- **Black 2, White 2 and Boundless Black 2: Dowsing Machine shows in the upper right corner** (#365), matching Black and White (#294) so the rods and close button stay visible and touchable in widescreen overworld play.
- **Steam shortcuts: fresh `shortcuts.vdf` files end with Steam's standard `0x08 0x08` trailer, and removing a game also deletes its `<appid>p.png` portrait art.**
- **DS games: 3D Resolution upscaling stays active when Widescreen World is off or Aspect Ratio is 4:3** (#362). Turning off Widescreen World now keeps the chosen 3D resolution (such as 720p or 1080p) inside the 4:3 screen with clean black sidebars instead of falling back to 1x 192p software 3D.
- **DS games: overworld zoom is capped at 1.5x** (#354). At 2x zoom out, Platinum and Black exposed unloaded map chunk borders past the loaded area; capping zoom at 1.5x across all DS games (as HeartGold and SoulSilver already did) keeps the picture clean, and saved 2x settings clamp automatically to 1.5x.
- **DS games: Pokemon cries and battle sound effects stay audible during Speed Up Waits** (#353). When Speed Up Waits speeds up automatically without Fast Forward held, FullDex now keeps live audio instead of switching to the music-only steady track.
- **DS games: touch-cursor hint banner shows once per session.** The right-stick touch cursor hint no longer repeats on every battle turn in Boundless Black 2 and touch-only screens.
- **Launcher: cover art lookup works for `.gb` files and `.jpeg` sidecar covers.** Fixed filename stem trimming for 2-letter extensions and added `.jpeg` alongside `.jpg`/`.png`.
- **macOS: 3DS games recognised and playable instead of stuck on Coming Soon** (#282). The Mac app now looks inside `Contents/Resources/3ds/program` for its bundled 3DS engine, and reports incomplete/truncated `.3ds` dumps clearly before preparation instead of opening a blank screen.
- **macOS and iOS: Put On This Mac and Put On My iPhone native DS fixes.** Mac native builds now use a space-free work folder (fixing `wabt` build failures under `~/Library/Application Support`), the Mac/iOS hosted DS engine checks `FULLDEX_DIR` before `/proc/self/exe` so native Black and White launch properly, the Mac and iOS `libntr` kits include the updated single-screen scene engine and SDK `.tbd` stubs, and iOS now checks `pokemon-ds-wide-ios.ipa` for updates instead of the macOS download.
- **Windows: Put On My Switch finds 3DS dumps with accented filenames.** FullDex writes `game/rom.txt` directly in UTF-8 instead of through `cmd.exe`, fixing 3DS dumps with accents in their filename or folder path.
- **Android dual-screen handhelds: DUAL SCREEN WIDE mode** (#340). When the DS bottom screen is shown on the second display, merged menus keep the top screen alone in widescreen on the main display instead of shrinking or duplicating the bottom screen.
- **Android: Ultra Sun single-screen dialogue expands cleanly in edge-to-edge mode.** Keeps full edge-to-edge cutout geometry so touch controls stay aligned, and expands top-screen-only dialogue scenes to full width when playing with a controller.

## FullDex 1.9.1 (9 December 2026)

- **Switch: no crash as a DS battle starts.** 1.9's RETRY LAST BATTLE keeps the battle's start in the background, and the Switch cannot let such a task go on its own: the game closed ("The software was closed because an error occurred") at the first battle. Cover art fetched online and a slow cloud save did the same in places.
- **Switch: no slowdown in big outdoor views, handheld.** The widescreen world is drawn by the graphics chip, and in handheld it ran at 460 MHz: wide outdoor views (Boundless Black 2 above all) took it longer than a frame, so the game and its music slowed and could stop. The graphics chip now runs at 768 MHz with the processor and memory boost, checked again every 10 seconds, and the game goes on with the last wide picture for a frame or two while the chip finishes the next. Boundless Black 2's lookout: 46 FPS in 1.9, 59 to 60 now.
- **Switch: Switch Frame Tap no longer ends a DS game as its stream connects.** Frame Tap reads the picture as a debugger attached to the game, which FAST JIT's memory cannot work under: with Frame Tap running, DS games use the JIT without fast memory (a little slower, still 60 FPS in our tests).
- **Steam Deck: one press, one action in the game list** (#328, #324). Under Steam Input a press can arrive twice, as the controller's button and as a key (A as Return, B as Escape), or from two controllers: menus took both, so every button acted more than once and QUIT closed again as it opened. The first now acts and the copy is let go.
- **GBA: Emerald, FireRed and LeafGreen in French, German, Spanish and Italian (and Japanese Emerald) are listed as the games they are,** not under ROM Hacks (#327).
- **Bug reports and the Switch's Homebrew Menu show FullDex's own version,** not 0.4.2.
- **No update prompt that keeps coming back** (Android, Mac, new installs). 1.9's release named no build for its downloads, so FullDex went by upload times and kept offering 1.9 to a phone or Mac already on it. A release now has to be a newer version, or name a newer build, to be offered. On Android this was also needed for a phone that installed FullDex by hand, and Android itself now shows FullDex's version (it said 0.1.0).
- **GBA: the sound at normal speed no longer crackles or slows on the Switch** (#296). The songs recorded ahead for fast forward were made on the same processor core as the game; they now use a core of their own there, below the game on every system.
- **ROMs in a .zip: no game listed twice, and a deleted game stays deleted.** A ROM already in the folder under another name is no longer unpacked again beside it (Android after 1.9), and each zip is unpacked once only, so a ROM removed from the list does not come back from its zip.
- **Linux and Steam Deck: Put On My Switch, Put On My Phone and Put On My iPhone, as on Windows.** 3DS games and the native DS games (Black, White, Platinum, HeartGold and SoulSilver) are built from your own clean dump or ROM on Linux too, with the same dialog: put the Switch's SD card in this PC and choose it, or Save To A Folder Instead. The first time, FullDex downloads the tools it needs (for the 3DS games about 110 MB; for the DS games about 35 MB for the Switch and 65 MB for phones and the iPhone). Put On My iPhone needs python3 and a Linux with glibc 2.34 or newer (the Steam Deck, Ubuntu 22.04, Debian 12 and later).
- **Native DS games, Put On My Phone: the last screen names the folder to copy** (`fulldex-native-<game>`), not a `.so` file, in every language.
- **Linux and Steam Deck: HD Texture Pack in a 3DS game's options** (#266), as on Windows: drag the pack's folder or zip onto FullDex's window, then Add The Pack.
- **3DS games show only once you add them,** as the DS and GBA games do: no more Add ROM tiles for games you don't have, and a 3DS game whose dump you deleted leaves the list. **Settings > Game List > Show Games Not Installed** brings every DS and 3DS game FullDex plays back as an Add ROM tile, to see what it supports.
- **3DS: X and Y's maps no longer black in cutscenes** (Windows, Linux, Android, Switch, Mac). Where a scene lights the map with the sun or moon fading out with distance, as Vaniville Town's does when Serena and Shauna come to say hello, the trees, ground and houses came out black against the sky (seen first in Pokemon X Legacy). The 3DS engine now works out a sun's or moon's fade the way the console does. The Windows, Android and Linux 3DS programs carry the fix; the Builder tools 1.9.1 (Put On My Switch, Put On My Phone, Put On My iPhone) bring it to games built for the Switch, phones and iPhone, and FullDex fetches them once, by itself. Build a 3DS game again with them to get the fix there.
- **Native DS games on iPhone, iPad, Android and Mac.** Black, White, Platinum, HeartGold and SoulSilver (English, French, German, Italian and Spanish) are built from your own clean ROM into a native game for your phone or tablet on your Windows or Linux PC (Put On My iPhone, Put On My Phone), or on a Mac with Put On This Mac, instead of playing in the emulator. They play sideways, with FullDex's on-screen controls on a touch screen from the first screen on. For a phone, copy the `fulldex-native-<game>` folder FullDex makes beside the ROM there. Other ROMs and hacks play in the emulator as before.
## FullDex 1.9 (8 December 2026)

- **Native DS games: Put On My Switch.** English, French, German, Italian and Spanish Black, White, Platinum, HeartGold and SoulSilver are built from your own clean ROM into a native Switch program (FullDex Native Builder), each in its own folder, instead of playing in the emulator. Other ROMs and hacks play in the emulator as before.
- **Native DS games: Put On This PC** (Windows, and Linux on x86-64 with the Steam Deck). The same five games as native programs on your PC: FullDex downloads the Native Builder once and builds the game into `ds/native/<game>`. Play then starts that program for a ROM it was built from, with FullDex's save and language, and the list comes back when it ends; what it prints goes to `native.log` beside it. Linux needs python3, tar and curl or wget.
- **Christmas Snow: a snowflake button** beside Search stops and starts the snow, and **Launcher > Christmas Snow** turns snow and button off (the same setting as Settings > Game List).
- **Android, 3DS games: Launch With OpenGL** (#323) in the game's menu, under Play: this launch only, with OpenGL ES.
- **Companion: Pokérus** on the party card (DS and GBA) and **BOXES**, your PC boxes from the save (DS games).
- **HUD LAYOUT** (column, corners, party only or map only), and the HUD's party cards and minimap dragged with a finger or the mouse; RESET POSITION puts them back.
- **BACKGROUND PROGRESS:** a slim strip while a cover, the Theme Gallery or the cloud saves are fetched.
- **The game list stays where you scrolled it** with a finger or the mouse wheel.
- **ROMs in a .zip:** every .nds and .gba in it is unpacked beside it, not the first only.
- **Platinum battles:** the foe stays in place after the Bag or the party, instead of sliding out again.
- **Android handhelds: faster widescreen 3D and fast forward** (PR #318 by Tripp Lyons): less GPU and CPU work for each picture, the game kept off the slow cores, and fast forward paced by what the device manages.
- **Android:** Choose ROMs Folder opens the picker when the All Files Access page does not come up, and a choice left waiting starts again; FIRST START's answers work with no games yet.
- **Settings:** the launcher's own lines (folders layout, Steam, cover art key and the rest) are kept when a game writes `settings.cfg`.
- **Switch:** no crash on QUIT in the Homebrew Menu (every JIT code memory given back at exit).
- **3DS: the Builder tools 1.9** (Put On My Switch, Put On My Phone, Put On My iPhone): the engine with the Switch quit-crash fixes ("The software was closed because an error occurred") and HD packs read only while there is memory to spare. FullDex fetches them once, by itself, the next time you put a 3DS game on a device.
- **Put On My iPhone (3DS) works with Windows' built-in PowerShell:** it stopped with "The name 'ZipFile' does not exist" before adding anything.

- **Two new launcher layouts: Spotlight and Handheld** (Launcher > Layout). Spotlight has your games in a row along the top, the chosen one larger with its name beside it, and under them its details over PLAY and GAME OPTIONS, with its cover large on the right. Handheld is laid out like a custom Switch home: your 12 most recently played games in a row, the chosen game's name in a pill above it, round buttons for the launcher's pages below, and the clock. Its last tile, ALL GAMES, opens the whole library as a grid with the tabs. Both follow your theme, colours, background, Buttons colour and tabs as the other layouts do, work with a controller, keyboard, mouse and touch (slide along Spotlight's row to go through the games), and are on phones upright and sideways and on the Switch.
- **Your progress beside each game.** The chosen game's trainer, Pokédex count and hours played now show beside it (Sidebar's banner, Tiles and the new layouts), read from its save, with when it was last played. Hours are now counted for each game, not only in all; a game played before this update starts from 0.
- **BATTLE INFO: the battle's numbers** (the DS games). Each of your moves now says how many hits it takes to faint the foe from its HP now ("2-3 hits", "KO"), the best of them is marked BEST, the foe's moves say how many hits they take to faint yours, and MOVES FIRST says who acts first (by Speed and its changes; a paralysed Pokemon at a quarter). In a wild battle, CATCH CHANCE lists each ball in your bag with its chance to catch the foe now, by the game's own formula (Gen 4's four shakes; Gen 5's three, with its critical capture). Balls whose bonus depends on the turn, the time or the place (Timer, Quick, Dusk, Dive, Lure, Love, Moon, Heavy) are not listed.
- **简体中文 (SIMPLIFIED CHINESE)** in LANGUAGE: the menus, the pause menu, the Guide and the launcher (the Companion pages kept to English, as for Japanese and Korean). Place, Pokémon, item and move names in the Guide stay as the English games show them. The launcher draws it with a cut of Noto Sans SC (SIL OFL 1.1), the in-game menus with the same Noto CJK pixel font as Japanese.
- **UNDO TURN** (the DS games; Load, during a battle). Back to the start of the last turn to choose again: while the battle asks for a command it goes to the turn before, during a turn to that turn's start. Kept in memory as the battle goes (nothing is written each turn); your in-game save stays as it is.
- **QUICK HATCH** (the GBA games: Settings, Gameplay; off to start). An Egg's page in the party gets HATCH: it hatches on your next step on the field, with the game's own "Huh?", hatch scene and nickname question. Refused while an Egg higher in the party is about to hatch (that one would come first). Retail Ruby, Sapphire, Emerald, FireRed and LeafGreen.
- **GBA widescreen for more ROM hacks** (new, not checked in FullDex yet): Amethyst 1.4.3, Clover 1.3.3, Elysium 2.5.0 Parts A and B, Crystal Advance Redux (22-11-25), Heart and Soul Legends M9.16 and M9.17f, Modern Emerald 3.6, Platinum Emerald 0.52.1, Wishes of Tomorrow 1.2.6, Team Rocket Edition (Dragonsden 1.5, 2026 3.1 Spanish), Ceruleum 1.1.1, RecordKeepers 1.2.1, Dreamstone Mysteries, Azoth Beta 33, Super Dark Worship 2.0.3, Rhythm 1.4.0 and 1.6.0, Oops All Eevees 1.3.2, Pisces 1.5.4, FireRed & LeafGreen+ 1.5.1, Unbound 2.1.1.1 Italian and Spanish; R.O.W.E. 2.1.9.1 now drawn wide too.
- **3DS games: add an HD texture pack when you put a game on your Switch or phone.** While Put On My Switch or Put On My Phone is open, drag the pack's folder (or its .zip, .7z or .rar) onto FullDex's window: it is checked at once (how many pictures it has) and goes with the game, into the game's `data/hd-textures` on the Switch, or into `<title id>-hd-textures` beside the phone's `<title id>.so`, which FullDex on the phone finds in your ROMs folder. Several packs can be dropped; Remove The Texture Packs takes them off again (#266). The dialog says the pack is optional.
- **3DS games on PC: HD Texture Pack in the game's options** (Windows). It says what a pack is and that the game plays as normal without one; drag a pack's folder or zip onto the window and Add The Pack puts it in the game's `data/hd-textures`, with how many pictures it has. Remove The Installed Pack takes it out again, and HD textures in the game's own menu (3DS) still turns it off at any time.
- **HD texture packs are new: a pack can cause crashes or other bugs**, most of all on the Switch, where a large pack can use up the game's memory (Omega Ruby with the ORAS pack closed with "The software was closed because an error occurred"). If a 3DS game crashes or looks wrong with a pack, take the pack off (Remove The Texture Packs, or Remove The Installed Pack on PC, or turn HD textures off in the game's own menu) and play without it. The game plays as normal without one.
- **3DS games: the first-launch setup card is new.** It is the same size in any window (at 4K its words ran over each other), lists its steps, counts the files built ("52 of 1021 files") and says how long is left from how fast it has gone, rather than always "5 to 15 minutes".
- **Monomyth 1.0 in widescreen**: 1.0's code sits a little earlier than 1.1's, so 1.1's patch never fitted it and 1.0 played in the GBA's shape. It now has a patch of its own. The list of games FullDex has already looked at is also checked again after an update, so a game that gains a patch gets it: Monomyth 1.2 added before FullDex 1.7 had stayed in the GBA's shape, as FullDex kept its old answer of no patch. A Monomyth made from another Emerald (its patch copies much of the Emerald it goes on, so a few places in its code differ) now plays in widescreen with Zoom too, as the build it is: a GBA hack whose code matches at least three in four of the places its widescreen patch hooks, with nothing else in the way, takes that patch. One too far from any build FullDex knows says so, and that a clean Emerald (USA) or the .bps in the roms folder gives the build it knows.
- **Android handhelds: SELECT can be given an action in KEYS AND BUTTONS and the game's CONTROLS** (#276; Ayn Thor, Retroid Pocket 6). These send their SELECT as Android's Back key, which the wait for a button took as "leave it as it was". While waiting for a controller button, Back is now SELECT.
- **GBA games follow KEYS AND BUTTONS** (Reddit). A key or controller button changed in the launcher's KEYS AND BUTTONS now works in the GBA games too, as it already did in the DS games: A, B, L, R, START, SELECT, the directions and fast forward. The GBA games kept their own buttons whatever was set there. With nothing changed, the buttons are as before.
- **Ultra Sun and Ultra Moon: the battle buttons show their names and settle at once** (PR #247 by CharizardMT). FIGHT, BAG and POKÉMON were blank in the strip of buttons: each name is now cut from the game's own lettering as it is drawn, in any language (and kept through FIGHT's shine, which blinked it out), so the buttons stay in the strip instead of changing to another layout after a moment. The bottom screen's box no longer shows over the battle's opening, and the add-on also turns on when `settings.toml` has no `battle_buttons` line.
- **3DS games in widescreen: battle openings that reuse the screen's own picture look right.** Ultra Sun and Ultra Moon's wild-battle swirl went dark and grey, with a hard edge about a quarter of the way across and a darker band down the left side; Omega Ruby and Alpha Sapphire's trainer-battle flash was flat grey and then black, with the scene behind it missing. Both draw a copy of the top screen the game keeps, and with real widescreen that copy was old or empty. It now comes from the wide picture, sides included, also for the 60 FPS in-between frames. X and Y's wild-battle opening was checked and is unchanged.
- **X and Y: no dark boxes after choosing a target in a double battle.** With battle buttons in the One screen layout, the target picker stayed up for a moment over the dimmed screen the game shows once a target is chosen, its plates cut from that screen as dark empty boxes.
- **GBA games: `aspect=` in `gba-settings.ini` counts.** The GBA games keep ASPECT RATIO there as `widescreen=`, so a hand-written `aspect=3:2` (the DS games' name for it) was ignored. It is now taken as ASPECT RATIO, and passed on to the DS games' settings, which each GBA game starts from.
- **GBA games: the sound at its own speed again with fast forward off** (#271). Since 1.8, where the graphics driver takes each picture at once without waiting for the screen, FullDex paces the pictures itself, and it waited a 60th of a second less the frame's work after each one: every sleep's overshoot added up, the game's frames came two at a time, and the sound ran short between them, slow and crackling (Emerald, Sapphire, FireRed; on Windows, Linux and Android). Each picture is now due a 60th after the one before, and one already late isn't waited for again.
- **The Hub's Pokedex: Alola ends at 807**, and a row ends at the highest number the saves know. Meltan and Melmetal (808 and 809) are in no 3DS game, and with only Sun or Moon (802) Ultra Sun and Ultra Moon's new Pokemon were counted as missing (Discord, KazutoKaen).
- **Steam Deck: one D-pad press moves the game list once.** Steam Input can send a press as both a controller direction and an arrow key, and the list moved two games; the second of the two is now let go for 150 ms (Discord, dilfat).
- **Launcher in fullscreen: the mouse pointer hides once a controller is used**, and comes back when the mouse moves, as in the games (Discord, Hardscope).
- **DS games: MUSIC turns the music down after a game is resumed** (#291). A song already playing when the game came back from its auto-resume state or a loaded state counted as a sound effect: MUSIC at 0 left it at full and SOUND EFFECTS turned it down. The songs playing are now read from the game's sound players when a state is taken in.
- **Black and White: the Pokedex's AREA page and the Dowsing Machine in the one widescreen picture** (#293, #294). AREA showed only the map, without the top screen's "<Pokemon>'s AREA" and the places it lives (and CRY without the Pokemon's name and picture): both screens are now side by side on those pages. The Dowsing Machine's rods were on the touch screen and not shown at all: they now show in the upper right corner over the overworld, and can be touched there.
- **Switch: HeartGold (US) no longer flashes dark lines across the sides of the widescreen field** (PR #287 by Parm-1), where the DS picture's 3D left a pixel without colour at its edge and its backdrop was stretched to the edge of the screen.
- **Pokémon Boundless Black 2** (PR #281 by Volcano08; a ROM hack of Black 2 with a game code of its own, `IMWE`). Its `.nds` in your ROMs folder is listed in the DS and Romhacks tabs by its file's name, with a save of its own (`boundless-black2.sav`, never Black 2's), and plays with Black 2's widescreen and layouts. A save named after the ROM, as other emulators make it (`Boundless Black 2.sav` beside `Boundless Black 2.nds`), is played from while it has none of its own.
- **Boundless Black 2: the Mega Evolution button in battle.** The hack's Key Stone, below the moves on the touch screen, is a button at the right end of the moves, as tall as both rows, as Heartfelt Gold's is: grey until you press it (Y, or a click or tap on it) and in colours while your Pokémon is set to Mega Evolve. From the last move in a row, D-pad Right highlights MEGA, A toggles it, and Left returns to that move. On every BATTLE BUTTONS style.
- **Boundless Black 2: TERRAIN and WEATHER in the corner.** The boxes the hack draws on the command menu's touch screen (Electric Terrain's yellow, the rain) stand in the top left corner of the battle while you choose, as Ultra Sun and Ultra Moon's weather does: above the foe's HP box, right of the foes' boxes in a double battle. The cursor on FIGHT covers the end of the right-hand box's name on the touch screen: that part is shown as it was the last time the cursor was elsewhere (or left dark), not the cursor.
- **Boundless Black 2: Mega Evolution in double and triple battles is on screen.** The hack places its Mega Evolution sphere where the Pokémon is with the camera every turn starts from, which leaves the player's left Pokémon at the screen's edge in a double battle and past it in a triple one (and the right one at the edge): the sphere was half or nearly all beside the screen, on a DS too. The camera now moves to the Pokémon as the effect starts (the move the hack makes later anyway) and stays on it until its new form has been shown.
- **Boundless Black 2: trainer intros across the view, and the badge.** A gym leader's VS band (Elesa's, Burgh's, Clay's), Benga's and the hack's Team Plasma intros cross the whole view, the room beside the screen darkened as it is on it (and whitened with their flashes), their sparks soft glows: the band's red and yellow no longer run down the sides, and Colress's and Team Plasma's panels no longer have blue bars beside them. Getting a badge: the glow and the rings around the badge are see-through as on a DS, not solid white, the view stays 4:3 rather than flicking to wide and back as the rings cross the screen's edges, and the rings and rays go on beside it; the light streaking over the badge case no longer leaves white teeth above and below it. Walking through a door no longer shows black beside the screen for a frame as its zoom begins.
- **Boundless Black 2: Pokéstar Studios' shoots.** The battle buttons on the message box read SCENARIO and RETIRE in full (they came out as "ENAR" and "RETIRI"), and with SUN AND MOON buttons too, rather than BAG and RUN. SCENARIO's page (the film's title, plot, mission, script and cast) is shown whole while it is open, rather than not at all. When you choose your line, every speech bubble is shown whole, under the line it answers, rather than two cut pieces of the middle ones. After loading a state in the middle of a shoot, a scene's SCENE banner and the film strip above the foe's HP box are no longer cut up and moved with the HP boxes.
- **Boundless Black 2: watching your film in Pokéstar Studios' theater.** The countdown, the studio's logo, the film's title, the narrator setting the scene and the cast list at the end fill the view between black bars, as a film does. Before, they shared the view side by side with the audience on the touch screen, and the countdown flicked between the two. The film itself plays in widescreen with its black bands across the whole view and its lines on the lower band. Before, the scene showed through the bands, the lines sat in strips over it, and the actors' portraits in the cut-ins were cut into pieces and moved about.
- **Boundless Black 2 v1.0.8.** Its 1 MB save is the size expected (no size warning). The save screen, Juniper's intro, leaving the PC and the Name Rater no longer flip to side by side for a moment; a door's zoom and fade into a building stay merged; the Pokédex shows both screens on the pages that use them. In battle: FIGHT's label is whole where a double battle's move icons cover it, choosing a target no longer flickers, the Mega Evolution button can be reached with the D-pad (right from the moves; A to switch it, left or B back), the terrains' glow and Headlong Rush's dust cover the whole battle, Agility's, Psychic's and Aura Sphere's backgrounds reach the edges of the view, and the Mega mark beside your Pokémon's name no longer leaves a line behind. With fast forward, the music goes on after the Pokémon Center's tune and after a battle, and move sounds no longer go on after they stop.
- **Boundless Black 2: the DexNav.** While its DexNav searches (a Pokémon hidden near you), what it is after is on the touch screen, which the widescreen overworld doesn't show: the place and search level, the Pokémon with its level, chain and egg move, its potential, held item and ability, and the steps left now stand in a panel in the top right corner. The Companion reads the hack's 1,025 Pokémon too: the Location page's DexNav lists its wild Pokémon with their icons and Caught or Seen, and the Pokédex numbers its later ones as the hack does (Fletchling No. 661), with their pictures and Pokédex text. Their Caught and Seen come from where the hack keeps them, outside Black 2's save.
- **Boundless Black 2: saves, transitions and Mega on the D-pad** (PR #300 by stick2510; #288). The hack's save is its full 1 MiB, so it no longer reads as corrupt; leaving the PC returns to the widescreen field as it fades in; the intro, Save and Pokedex keep their layouts; the map music keeps playing after a battle with fast forward held. From the rightmost move, RIGHT highlights MEGA, A turns it on or off, LEFT goes back.
- **Saves written to disk as soon as the game finishes saving** (FD-01). The save went to disk every 2 seconds while the game changed it and when FullDex closed; it is now also written a quarter of a second after the game's last write, so closing right after saving (after the Elite Four's save, before the credits) keeps it. On Windows the file is also made to reach the disk before it replaces the old save, as on Linux and Android.
- **Phones and the Switch: fast forward reaches the speed set again** (FD-07, Galaxy S23). Since 1.8 a picture was shown every refresh with only the frames that fit in one, so a phone that fits two or three was held to 2-3x whatever the speed set. That smooth mode is now used only where it reaches at least half the speed set (a Steam Deck's 4 of 8); otherwise fast forward runs at the speed set, as in 1.7.
- **Controllers: a D-pad that drops out for a moment no longer takes two steps** (#202, 8BitDo Lite 2 on an iPad). A direction let go for under 45 ms counts as still held in the game too, as it already did in the menus. game.log now also lists each controller's mapping.
- **Origin HeartGold: the Companion works** (#295). Built on the Japanese HeartGold, the hack keeps its text in other places, and the Companion was turned off; its Pokemon, moves, items, places, trainers and Pokedex text are now found (also in translated copies). The abilities of its added Pokemon may still show wrong.
- **The map zoom stays as you left it** (#298). The ZOOM step chosen on the overworld (1.1x to 2x) is kept between launches, instead of going back to 1x each time the game starts.
- **GBA games: no more picture stuck at the left of the screen** (#303, Discord). Where a game drew only its usual 240 columns while FullDex laid the picture out wide, it stood at the left with black on its right. FullDex now notices within a second and shows the picture centred until the wide columns are drawn again (game.log says when).
- **GBA games: a party Pokemon's MOVE ADVICE stays readable** (#297, LeafGreen on a Steam Deck). With a row for every TM in the bag it can learn, the rows shared the list's height and shrank until their text couldn't be read. They now keep a readable height and the list scrolls.
- **Language menu: Portuguese now follows German** (English, Spanish, Italian, French, German, Portuguese, Japanese, Korean). The choice is saved by language code, so your setting carries over. Inside the app no file depends on a language's position any more: each language is named in one place, and a test checks the catalogues keep the same order.
- **The launcher in Portuguese.** The sidebar, tabs, Game Options, themes, cloud saves, trading, updates, the first-start questions and the rest of the launcher's words are now in Portuguese (they were in English). The Settings pages are finished too: Optional Features, Game List and Shortcuts.
- **Heartfelt Gold in widescreen: the battle introductions** (PR #277 by Volcano08). The Elite Four's (Will's and the others') show their picture at 4:3 with soft bars beside it; the sides had copies of the trainers' pictures, black and a grey band. In the Gym Leaders' introductions the band goes on beside the screen where the leader's arm, hair or cape reaches its side (Brock, Sabrina, Janine), instead of streaks in their colours.
- **Heartfelt Gold: the picture on entering Viridian Forest** shows at 4:3 with soft bars, and fades into the forest without streaks beside it (HeartGold and SoulSilver hacks: a picture in tiles covering the screen with no 3D on it).
- **HeartGold and SoulSilver: the field move cut-in in widescreen** (Cut, Rock Smash and the others). The clouds crossing the band at the screen's side left gaps in it and white streaks to the edge of the view, there and over the world after the band closed.
- **HeartGold and SoulSilver: text box frame 18 has no blue bars beside it** in widescreen again. The rule for Fly's sky took the box, a pixel in from both sides, for a band across the screen.
- **HeartGold and SoulSilver battles in widescreen: the level-up stats go to the right edge**, with the name above them when the Pokémon is not on the field; they stood a little in from it, the battle showing in the gap. The ability banner (Intimidate) goes to the left edge. The same in the hacks made from them.
- **HeartGold and SoulSilver battles: the other side's Pokémon and its platform stay where they are** in widescreen. A move's or an ability's sprites over them (Intimidate's) were taken for the platform sliding in, and both went back to the middle and slid out again, over and over.
- **Magma Storm's fire fills the widescreen view** (Heartfelt Gold); the sides were white.
- **HeartGold and SoulSilver double battles: choosing a target shows the target screen whole**, as a card at the lower left. It was taken for the move list and shown cut, so a move that hits both foes could not be chosen properly. It is told from the move list by the buttons themselves (a move's is white where its name is), so it works whatever colour the room's touch screen is: in the Elite Four's Will's room, whose touch screen is blue all over, the moves and the commands are shown along the bottom as anywhere else, and nothing shows between the choices.
- **SPEED UP WAITS** (Settings > Playback, off to start). Fast forward runs by itself while the game has stopped to work something out or to load, reading no buttons for a third of a second, and normal speed comes back as soon as it reads them again. Heartfelt Gold's double battles stop for about two and a half seconds for each of the other side's Pokémon before you first choose (5 seconds in all); at 4x each is under a second.
- **MUSIC THROUGH JINGLES** (Settings > Sound, off to start). When the game pauses its music for a jingle (a level up, an item), the music goes on unheard instead and is whole the moment the jingle ends, not back a note at a time. While unheard it gives way to every other sound for the DS's 16 sound channels, and after 8 seconds it is held still, so after a battle a route's music goes on from near where it stopped.
- **Pokémon X Legacy and Y Legacy** (3DS ROM hacks with a title ID of their own; Windows and Linux). A decrypted `.3ds` of either in your ROMs folder is listed in the 3DS and Romhacks tabs beside Pokémon X and Y, with a save of its own (`hack-<file name>.sav`), and plays in the One screen layout like the games. The 3DS program plays only the six games' own title IDs, so the first launch copies the dump into the hack's own folder with its game's title ID (about 1.7 GB, once; your file is not changed), then builds the game code as for the games. A new version of the hack is copied again by itself, and its game code is built again only when the code itself changed. Put On My Switch and Put On My Phone aren't offered for them yet, and the Switch and Android lists say why they don't list them. Known issue: the 3DS program's Companion reads X and Y's memory, which the Legacy games keep 16 bytes further on, so its Party, Party Strip, Bag and Pokédex show the wrong Pokémon and items until the 3DS program itself is updated; Location and the Mini Map are right.
- **Older 3DS ROM hacks** (Windows and Linux; Rising Ruby, Sinking Sapphire, Glowing Garnet and others that keep their game's title ID). A hack that comes as a folder for Luma3DS or Azahar plays from a folder of its own in your ROMs folder: put the folder with `luma/titles/<title ID>` (or `mods/<title ID>`) inside it there, beside your own decrypted `.3ds` of its game. It is listed in the 3DS and Romhacks tabs under the folder's name, with a save of its own (`hack-<folder name>.sav`), and plays over your dump: its RomFS files in place of the game's, and its `code.bin`, `code.ips`, `code.bps` and `exheader.bin` in place of the game's code, which is built once with them. Your dump and the hack's files are not changed. A new version whose data alone changed is ready at once; one whose code changed is built again. A hack made into a `.3ds` that kept its game's title ID is told from the game by the title in its icon and gets its own folder and save too (one that kept the game's own title is still taken for the game). The 3DS program also no longer runs the game's own built code for a module (`.cro`) that a mod replaces, which made such mods misbehave.
- **X and Y: an X menu made for one screen** (X Legacy and Y Legacy too; Windows and Linux, including the Steam Deck). With Menus: Laid out in the One screen layout, the X menu's options used to be rectangles of the bottom screen, each with the menu's grey around its pill. Now each pill, its icon and its name are cut out along the pill's outline and stand on their own over the scenery with a soft shadow, the game's red cursor on the chosen one and a white rim under the pointer; clicks reach the game as before. It is the add-on Ultra Sun and Ultra Moon have on Windows, now on Linux too (`usumfix.so`, which FullDex loads with the game; no other hooks, such as Steam's overlay, are affected), and a game's folder gets a newer add-on from FullDex by itself. An empty `usumfix_off.txt` in the game's folder brings back the program's own layout.
- **3DS games: OUTLINES in the options of X, Y, Ultra Sun and Ultra Moon** (#275, Reddit). A game first set up with an older FullDex kept that version's list of the game's options, so OUTLINES, added for these four later, never appeared there (seen on Linux). The list is now brought up to date each time the game starts; your own choices stay as they are.
- **SAVE STATE's state shows on the LOAD page** (FD-06, Retroid Pocket Flip 2). The SAVE STATE button (or key) keeps its state apart from the ten slots, and it showed nowhere, so a state saved that way seemed lost. LOAD now has it as the first card, SAVE STATE, with when it was made and its picture.
- **GBA games: cheat codes of your own** (Reddit, Odin 3). Action Replay, GameShark and CodeBreaker codes now work in the GBA games, as they do in the DS games: a text file in the cheats folder named after the game's code (`BPEE.txt` for Emerald) or after the ROM, a cheat's name on a line and its code under it. They are listed in CHEATS after the 15 built-in ones, ROM hacks included, and which are on is kept.
- **DS fast forward held on its button stays fast in menus** (Discord, Totakeke). A new direction pressed in a menu or battle no longer drops to normal speed for a quarter second; that cursor help now comes with SMART FAST (Settings > Playback), which already keeps text and choices at normal speed.
- **Android: the touch controls' MENU button can be hidden** (Discord, Obby). In the layout editor, HIDE now takes MENU off too, as the phone's Back button opens the menu as well. The editor's hints are now in every language.
- **GAME CLOCK** (Settings > Playback, Discord request). Moves the DS clock ahead of the real time, by 6 to 18 hours, 1 to 3 days or 1 to 3 months, for events tied to the time of day, the weekday or the season (Black and White's seasons change each month). REAL TIME, the default, keeps it as before.
- **Switch: ROMs in folders by system** (Discord request). The game list also looks in the folders inside `/switch/pokemon-ds-wide/roms/` (`roms/NDS`, `roms/3DS` and so on), as it already did for `roms/GBA`; saves stay in the `saves` folder as before.
- **MORE ROM FOLDERS** (Windows and Linux, #232 and Discord). Settings > MORE ROM FOLDERS adds more folders to look in for games, besides the ROMs folder (another drive, an emulator's folder): their games join the list, their saves go in the saves folder as usual. Choosing a folder already added takes it out again.
- **Game list: a long name no longer runs into NOT PLAYABLE** on its card; the name is made smaller, or shortened, to leave room for it.
- **Touch controls editor: controls snap to a grid** (Discord, Miowo). A control you drag lands on a grid of 2% of the screen, so buttons line up with each other, and - / + change a control's size in exact steps.
- 3DS: compressed dumps from Azahar (.zcci) are played. Each is unpacked once to a .3ds beside it (Windows, Linux and Android), using zstd's decoder (BSD licence, frontend/thirdparty/zstd).
- DS: a HeartGold hack that reports Platinum's game code (Light Platinum DS, #286) is no longer taken for Platinum: it plays as a hack of the Spanish HeartGold it was made on, with HeartGold's widescreen and layouts and a save of its own.
- Launcher: Sort Games By has A To Z (by the name shown, within each kind of game). On the Switch, Sort steps through it too.
- GBA: codes of your own are also found in the cheats folder chosen in FOLDERS, with the DS games' codes, as well as beside the GBA saves; the README says where.
- Fast forward on phones: where the frames shown a picture came to less than normal speed (a Pixel 9 Pro XL in Black ran at 0.7x with fast forward on), it now times what it really does and runs more frames a picture: 1.3x there.
- Black and Black 2, one screen: the save screen's card and YES / NO sit a little lower, below a phone's touch R button and the FPS counter, which covered YES.
- Pause menu: moving between its tiles draws less (the chosen tile's glow), for phones where each move took about 25 ms.
- European HeartGold and SoulSilver (English, revision 10): FLY, OPEN PC and the other quick actions, and the field-aware fast forward, now work there as in the US carts.
- Diamond and Pearl: the COMPANION now reads them (party, bag, Pokedex, money, badges, where you last went through a door), with their own names, pictures and wild Pokemon from the ROM. The Repel prompt is not in them yet.
- Pause menu on phones: each tile is kept as drawn when chosen and put back on the next move, so moving round it takes about 7 ms a step instead of about 20 (Pixel 9 Pro XL).
- Phones: the Companion Window and the HUD are larger and readable, the window sitting right of the middle out to the face buttons, the HUD half as large again and moved beside the D-pad when a full party would not fit above it.
- Companion Window: compact, only as tall as the tab needs, with only the Pokemon you have in Party, so it covers less of the game.
- Companion Window: drag it anywhere by touch or with the mouse; it stays where you leave it.
- FPS counter: drag it anywhere, and choose its size (Small to Huge), what is round it (Dark Box, Light Box, Outline or None) and its colour (White, Black, Green, Yellow, Red, Blue, Pink or By Speed).
- Reset Position for the Companion Window and the FPS counter, in their settings, after dragging them.
- Phones: the touch buttons keep working under the Companion Window and the FPS counter.
- Black 2, White 2, Black and White: in double battles the target buttons on the STRIP no longer flicker while you choose a target.
- Controls: SELECT SHORTCUTS (off to start): hold SELECT, then L saves a state and R loads it. SELECT pressed on its own still reaches the game.
- GBA games: the SAVE STATE, LOAD STATE and RESET GAME shortcuts from KEYS AND BUTTONS work there too (F5 and F8 to start), for a quick restart without the menu.
- **A save in progress finishes before the game closes (DS and GBA, every platform).** Quitting, or a phone closing FullDex in the background, while the game was still writing its save ("Saving... Don't turn off the power") could keep the save before it. The game now runs on for a moment with no buttons held until the save is written, then closes (at most 3 seconds; 1.5 on a phone going to the background). Tested on Windows: Emerald and Black 2 quit in the middle of a save now keep the complete new save; 1.8 kept a half-written one.
- **New players see the companion and pick up where they left off.** The HUD (party and mini map) is on to start with, and AUTO SAVE STATE and RESUME ON START are on, so Continue opens the game where it was closed (DS and GBA; the in-game save is kept as before). Only for a new settings file: settings already saved stay as they are.
- **Names written as they should be.** "Nintendo WFC" (was "Nintendo Wfc"), "FullDex" in the pause menu and the settings header (was "Fulldex"), and a hack's version kept as written ("Emerald Rogue 2.2.1-EX", was "2.2.1-ex"). The Companion page before a game's data can be read now says "Your team and bag show here once you're in the game" (was "Start or Load A Game to Read Its Data"), in all 8 languages.
- **Launcher hints readable on light backgrounds.** The labels beside the keys at the bottom (Play, Tabs, Quit) were white on a light theme or a light game picture and could not be read; they now turn dark where the background behind them is light (and light where it is dark).
- **Emerald Rogue in widescreen on the map.** A GBA game with no widescreen patch that FullDex's map drawing knows is now widescreen while you walk around: the sides are drawn from the game's own map, as ZOOM does. Battles and menus stay in the GBA's shape. Choose ASPECT RATIO 3:2 to play it as before. First game: Emerald Rogue 2.2.1-EX.
- **Christmas snow on the launcher**: in December, snow on the game list's background (drawn once with it, so nothing extra runs on a phone). Settings > Game List > CHRISTMAS SNOW turns it off.
- **GBA games resume where you left off for new players too**: the DS games' new RESUME defaults (on unless turned off) now reach the GBA games, which had them off unless set.
- **Settings: a group of one option says what it does** (LANGUAGE's side panel said just "Language.").
- **Game Info in Manage Saves**: the ROM's file, size, CRC32 and SHA-1, the save, its backups and save states and FullDex's version in one place, and Save As A Text File to send with a question or a bug report.
- **A line under every setting**: each option and group in Settings now says what it does under its name (the whole text stays beside the list). Settings > Game List > DESCRIPTIONS UNDER OPTIONS turns it off for a shorter list.
- **Cut text no longer ends in a broken letter** in Japanese, Korean and other languages (a line cut to fit kept half of a letter).
- **Search the settings**: SEARCH SETTINGS, the first row of Settings, finds an option by a word from its name, what it does or another word for it (turbo finds FAST FORWARD BUTTON, rebind KEYS AND BUTTONS). On Windows, Mac, Linux and Android.
- **GUIDE: ALL BOSSES** (Black, HeartGold, SoulSilver, Platinum): every gym leader, the Elite Four and the champion in the order they come, with each one's highest level and the ones your badges say you have beaten. Behind Reveal like the rest of the Guide.
- **COMPANION: SHINY HUNT** (the DS games): counts each wild battle and the time you hunt, the first wild Pokémon met becoming the target, with the odds (1 in 8,192) and the chance of a shiny by now. +1 ENCOUNTER for soft resets and eggs, HUNT THIS POKEMON in a battle, NEW HUNT. Kept beside the save, apart from it and from save states.
- **COMPANION: SHOW SPOILERS**: on, the Guide's answers and the Pokédex's Pokémon you have not seen yet show at once, without Reveal (A still hides one again). Off, as before: each stays hidden until you ask for it.
- **RETRY LAST BATTLE** (the DS games, Load page): a state is kept as each battle starts (taken at once, written in the background), to go back to the battle's start after a loss or a bad turn. Your in-game save stays as it is, and UNDO LAST LOAD works after it.
- **Readable on a light background**: the game list's heading, its count and the empty list's line turn dark on a light background of your own, as the hint labels do.
- **SEARCH SETTINGS on the Switch too**, with its own on-screen keyboard (+ searches, B goes back to the settings).
- Resume after closing never goes back over a save that changed since: if the save file is different (another device, a restored backup), the game starts from the save and says why.
- When FullDex closes unexpectedly it writes crash.txt beside game.log; the game list says so once on the next start, and Report A Bug includes it.
- RetroAchievements (#272): a login or a game's list that fails on the connection (often the network not up yet as the game starts) is tried again on its own, up to 5 times, instead of leaving achievements off until the next start. A request that goes wrong can no longer stop the request thread.
- Settings: Export Settings and Import Settings (Game List) save your settings as a file in the exports folder and load it again, on this device or another. The RetroAchievements login, folders and paths are left out.
- Windows: a save's last step (the new file taking the old one's place) is written straight to the disk, so a power cut just after saving keeps the new save.
- What's new: the first start after an update says FullDex was updated and where to see the changes (once; a first install says nothing).
- A new game (no save yet) shows a banner a few seconds in: spoilers are hidden in the companion, and where to show them.
- DS games: SETTINGS FOR (first in the pause menu's Settings): ALL GAMES or THIS GAME. With THIS GAME, what you change while playing it is kept for that game alone, in a file beside its save; everything else still follows the settings for all games. ALL GAMES again forgets them.
- Options a game can't use now say N/A instead of being hidden or showing greyed switches (Other Version Pokemon, HMs Without Teaching, Wide Map Loading), so they don't look missing or broken.
- GBA games: resume after closing also never goes back over a save that changed since (as DS games).
- Windows: game.log is written line by line, so a crash or a program closed from outside no longer loses the end of the log (the lines a bug report needs).
- SHINY HUNT: Platinum, HeartGold and SoulSilver now check each wild Pokemon you meet and say when one is shiny (SHINY FOUND on the page: which one, and after how many encounters). Other games show the check as N/A for now.
- Loading a state while a shiny wild Pokemon is in the battle now asks LOSE THIS SHINY? first (Platinum, HeartGold, SoulSilver).
- GBA games: RETRY LAST BATTLE, as the DS games have it: the start of the last battle is kept, and LOAD shows it as a pill over the slots.
- SHINY HUNT's shiny check works in Black, White, Black 2 and White 2 too.
- Android without song names allowed: the YOUR MUSIC card shows only while some app's sound is playing, not all the time.
- CHRISTMAS SNOW falls now, and piles up behind the game list: from a drift along the bottom to the top of the screen over ten minutes on the list, starting again after a game. The cards and buttons stay on top.
- Companion, Bag: a TM or HM's page lists your party with KNOWS IT, CAN LEARN or CAN'T LEARN for each. Black and White's TMs and HMs now show the move they teach too.
- Phones: CONTROLS, FADE WHEN IDLE: the on-screen buttons fade to faint after a few seconds without a press, and come back with any press (off unless turned on).
- Companion, Party: POKEMON CENTER heals the party anywhere, as a Pokemon Center does (HP, status, every move's PP), outside battles. Platinum, HeartGold, SoulSilver and the Black and White games; checked against the game's own checksums.
- Phones: CONTROLS, BUTTON LOOK: the on-screen buttons as glass (as before), solid, or outlines only.
- Companion, a party Pokemon: MOVE REMINDER lists the moves it could have learned by now and doesn't know; choosing one teaches it (into a free slot, or in place of the move you choose to forget). Outside battles.
- Change Picture, FIND ARTWORK ONLINE: with your own free SteamGridDB key (Settings, Game List, COVER ART KEY, or steamgriddb-key.txt beside FullDex) the game's cover comes in by itself, square ones first; again for the next one. ROM hacks named with a version (Blaze Black 3.1) are looked up by their name alone. Without a key, the browser search as before.
- Save editor in the companion: a party Pokémon's level, nature, shiny, IVs and EVs (its stats worked out again), an item's count and your money.
- Area maps: Where You Are shows the building, cave or route you are in from above, drawn from the game's own map data, with you on it (A or a tap switches to the region map). Platinum, HeartGold, SoulSilver, Black, White, Black 2 and White 2.
- GBA link cable: Settings, Link Cable joins another of your GBA games to the one you are playing, so they can trade and battle at the Cable Club. Switch Player moves your buttons to the other game; it shows in the corner.
- Web Companion: turn it on in Companion and open the address it shows on a phone or another computer on the same Wi-Fi: your party, bag, map (with you on it) and battles, updating as you play. Read-only.
- Settings: Language, Sound and Shortcuts (one option each) are now one General group, so every group fits on the screen without scrolling
- Hub: taller rows, and the preview shows each one's icon and how it stands under its text
- GBA Link Cable: games listed by the names the game list uses (FireRed, Monomyth)
- Web companion: the map fills the width on a phone; its description says Chrome on a phone asks to connect to nearby devices
- Android and touch: tapping a game just after a search plays it, instead of opening the search keyboard again
- DS battles with fast forward: the Bag and the party stay on screen (they could flash back to the battle, #309)
- ROMs in .zip files: a .zip holding a DS or GBA ROM is unpacked beside it once and listed (PC, Linux, Android)
- Android: TOUCH VIBRATION (Settings, Controls): a short buzz as a finger lands on an on-screen button (off by default)
- GBA widescreen stuck at 240 columns, centred, after the first run (#303): a game resumed from a state made at another width (4:3 or 3:2, or before an update) kept that width, and each quit saved it again. Such a state is no longer resumed (the game starts from its save, wide); an older one found drawing 240 columns is dropped, with a message. game.log now says how wide the picture is asked to be
- Mac and iPhone/iPad: the GBA games are built from the same sources and widescreen patches as every other download (they had a copy from 12 November, without the ROM hacks' patches and the GBA changes since)
- BATTLE LAYOUT (Display): a layout of its own for battles, such as the wide view walking about and the DS's two screens side by side in a battle (asked for on Discord)
- **Big + Small: the small screen where you want it** (Display; Discord, Jvtrovao). SMALL SCREEN SIDE puts it on the left or the right of the large one, SMALL SCREEN PLACE at the bottom, in the middle or at the top, and SMALL SCREEN SIZE makes it 20% to 60% of the large one's width (too large to fit beside it, it goes over the large one's corner). Shown when SCREEN LAYOUT is one of the Big + Small choices.
- **Steam Deck and ROG Ally in Steam's gaming mode at 120 Hz: DS games at normal speed** (Discord). gamescope took FullDex's request to hold each picture for two refreshes and showed one every refresh, so the games ran twice as fast unless the frame limit was set to 60. FullDex now notices pictures coming back sooner than they should and paces them itself.
- **KEYS AND BUTTONS: a key or a button, whichever you press** (Discord). With a controller in, CHANGING started on CONTROLLER and a key pressed for an action did nothing; now a key changes the keyboard's and a button the controller's, and the list shows the one you changed.
- **Diamond and Pearl: the Repel prompt** (Discord). When a Repel wears off, FullDex offers to use another, as in Platinum, HeartGold and SoulSilver: the COMPANION now reads Diamond and Pearl's Repel steps (where their Action Replay codes write them).
- **FAST FORWARD MUSIC** (Settings > Sound; Discord, Jvtrovao and Shiro). STEADY, as before: the music goes on at its own speed while the game runs fast. SPED UP: all of the game's sound plays faster and higher with it, as other emulators do, so the sound effects stay with what you see and the music doesn't jump when you let go.
- **GBA GAME IN SLOT 2: Pal Park in Diamond, Pearl and Platinum** (Settings > Optional Features; Discord). One of your GBA games (Ruby, Sapphire, Emerald, FireRed or LeafGreen, as the game list found them) goes in the DS's second slot, as on a DS Lite: MIGRATE FROM <GAME> shows on the game's first menu once you have the National Pokedex, and the dual-slot Pokemon appear in the wild. Pal Park takes the Pokemon off the GBA game's save, as on a DS; a copy of that save goes to backups before anything is written to it.
- **3DS games: Delete in Manage Saves starts a new game** (Discord, Omega Ruby and Y). The game's own copy of the save, in its folder, came back at the next start as the newer one; it is now set aside too (as main.deleted beside it), after the backup Delete already makes.
- **3DS games: build several in a row** (Windows and Linux; Discord, der). While one 3DS game is being built, Play on another queues it: each is built when the one before is done, and the list then says they are ready, instead of waiting by each one.
- **Origin HeartGold on one screen** (Discord, supersora22): the battle's FIGHT / BAG / RUN / POKeMON buttons and the moves show as the strip under the battle, the X menu shows beside the overworld, and the overworld and the battle's opening no longer show both screens joined. The hack's battle and menu code differ from HeartGold's, so FullDex tells them by what is on screen.
- **Origin HeartGold: wide overworld** (Discord, supersora22): the overworld fills the wide screen as HeartGold's does, with the X menu over it. FullDex now knows where the hack keeps the functions it watches (its code is HeartGold's moved about), so the overworld, saving, the evolution scene and the touch menus are recognised as in HeartGold. A short black line that could cross the right of the wide view while standing still is gone.
- **Origin HeartGold: the menus' own layouts** (Discord, supersora22): the Pokedex, the Bag, the Pokegear and the hack's other screens are recognised by their own functions too (169 of HeartGold's watched functions found in the hack), so they get their one-screen layouts as in HeartGold.
- **GBA ZOOM on phones and tablets**: the touch controls have a ZOOM button beside R (in a widescreen game with ZOOM AND LOOK AROUND on), which zooms out a step as a click of the right stick does. Before, a phone without a controller could not zoom at all. It can be moved or hidden in the touch controls editor like the others.
- **Monomyth and the other GBA games with ZOOM: zooming in a battle** (Discord, Beforedeth): a zoom step chosen in a battle, a menu or a text box drew the battle smaller between repeated strips. Zoom now works on the map only and says so elsewhere.
- **HeartGold and SoulSilver: ZOOM stops at 1.5x** (Discord, Steam Deck report): at the last step, 2x, a black band showed along the top past the part of the map the game had loaded. The other DS games keep 2x.
- **CHEATS: the cursor stays on the code you turn on or off** (Discord, LastXWar, Switch). ON NOW appears above the codes with the first one on and goes with the last one off; the cursor stayed on its row, so it slipped onto the next code or the folder (where A closes the folder), and a code looked as if it could not be turned back off.
- **Switch: SCREEN LAYOUT and BATTLE LAYOUT** (Discord, supersora22): the layouts the other versions have (Big + Small, Side by Side, Stacked, Top or Bottom only) are in Settings, Display on the Switch too. A layout saved by an older Switch version is still ignored: the Switch keeps the one wide screen until a layout is chosen there.
- GBA ZOOM: works again on the map straight after starting a game (the scene is read before the step)
- 3DS games: Play no longer says the save has a problem (it checked a 3DS save against a GBA save's 128 KB)
- GBA FAST FORWARD MUSIC: each map's and battle's song is recorded ahead in the background, so fast forward has its music the first time too
- DS fast forward: a map loading no longer holds it back for a second or more after (a stalled frame is left out of its measure)
- GBA sound: a missed screen refresh no longer runs the sound low (the next frame runs at once instead), for the crackle some phones had
- **Black and White at 60 FPS: buildings and curbs no longer split while running.** On every in-between frame the parts nearest the camera (a tall building's roof, the curbs at the bottom of the picture) were drawn a step ahead of the rest: they move further across the screen than the rest of the scene, and the 60 FPS frames only allowed for that at walking speed. Each piece is now also recognised by moving exactly as the still scene does before perspective is applied, whatever its distance from the camera, so look-alike trees and tiles are still told apart.
- **Windows: build the PC program on Windows itself** with `tools/pc/build_windows.sh` in MSYS2's MINGW64 shell, without Linux or WSL (the program only; no GBA games, online parts or game-list pictures). Thanks to LowPolyKiwi (PR #305).
- **Switch: faster, steadier fast forward.** Fast forward now holds each picture for two refreshes when the Switch can't fit all the frames into one, so it runs at about 2x instead of 1.5x, at a calmer 30 pictures a second.
- **Switch: fast forward music at its normal speed and pitch.** The Switch now plays the song from a silent copy of the game while fast-forwarding, as Windows, Linux and Android already did, so music no longer sounds chopped or sped up and the crackling is reduced.
- **Switch: no crash on the way back to the game list** after fast-forwarding.
- **DS games: fast forward music right after resuming.** When a game resumed from its automatic save state, fast forward played the older, choppier sound until the next song started. It now plays the song already playing at its normal speed straight away (it happened when MUSIC and SOUND EFFECTS were both at 100).
- **Switch: HOME Menu icons for the 3DS games and ROM hacks (#304).** HOME MENU ICONS now also makes icons for Omega Ruby, Alpha Sapphire, X, Y, Ultra Sun and Ultra Moon once they are built for the Switch, and for ROM hacks such as Boundless Black 2 (with the hack's own name and picture; before, an icon could only start the game a hack was made from). The icon opens FullDex, which starts the game straight away, so it gets the same memory and settings as starting it from the list (a forwarder made straight to a 3DS game's own .nro could close at once, #302).

## FullDex 1.8 (26 November 2026)

- **Black and White: trees no longer stretch at the side of the widescreen view.** Looking down on a forest from a rooftop, a treetop at the top of the picture was taken for part of the distant backdrop and stretched out to the view's edge as it left it. A cut-out picture under a quarter of the view wide now counts as a tree, not as the backdrop.
- **Repel Prompt** (DS and GBA games; Settings > Display, on to start). When a Repel wears off and the Bag has another, FullDex Nav opens on its Repel app: A uses the strongest one, B closes it. In the GBA games the watch waits until you close the game's "REPEL's effect wore off..." text. Black 2 and White 2 already ask by themselves, so nothing changes there.
- **European Platinum: Fly and Open PC** from FullDex Nav and the Companion (the European cart, CPUE rev 10, uses the US cart's code at the same places). European HeartGold and SoulSilver already had them.
- **Damage ranges in Battle Info** (Platinum, Black, White, Black 2 and White 2, where Battle Info reads the battle). Each of your moves shows the share of the foe's HP it takes, lowest and highest roll ("1x · 29-42%"), from both Pokémon's stats and stat changes, and a new section shows the foe's moves and what each would do to yours. Weather, held items, critical hits and most abilities are not counted.
- **Black, White, Black 2 and White 2: a move's kind is right again in the Companion.** Status moves (Tail Whip, Leer) were shown as damaging moves with a matchup, and physical and special were swapped on the move pages.
- **DexNav on the Location page** (DS games): how many of the wild Pokémon here you have caught ("3 of 17 caught here"), and Caught or Seen beside each one, from your save's Pokédex. FullDex Nav's Map app opens it.
- **Level caps on the Nuzlocke page** (Black, HeartGold, SoulSilver, Platinum): the cap is the highest level in the next gym leader's or Elite Four's team, from your badges, and the page lists the Pokémon in your party over it. WARN OVER THE CAP (off to start) puts a note on screen when one levels past it. The game itself is not changed.
- **HeartGold and SoulSilver: Fly's sky goes on to the right edge in widescreen** again. The text-box rule (the world beside a box inset from the edge) also caught the sky band, scrolled a pixel in on the right, and the speed streaks crossing the edge left gaps in it.
- **Black, White, Black 2 and White 2: Fly fills the widescreen.** While the game shows its still picture of the map, the sides show the world as it was a moment before, in place of the blurred bars, and the sky band and the white flash go on to both edges. If the picture is of another place, the bars stay.
- **Spanish Platinum's FIGHT button fits inside its outline** (#177). Beside the wider message box of a translated game the button is narrower than the game's own, and it was drawn at full width, over its outline, its ends unshaded when another button was chosen.
- **Free Flight in every DS Pokémon game** (Companion, FLY, FREE FLIGHT): Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2 and White 2, outdoors, in any language, and hacks built on them such as Renegade Platinum. You ride on its back, sitting as the game draws you surfing. Clouds drift by under you as in the GBA games' Free Flight, and thick cloud covers the places you haven't been yet (FullDex notes each map you stand on; for a save from before, the towns you can fly to and around them count as seen) and the edges of the map. Fly over the map yourself, through trees, water, mountains and cliffs, into the next route or town, its name, music and wild Pokémon changing as you cross. The D-pad steers and B lands on the nearest place you can stand (over water or a forest it looks further out, up to 25 steps, and glides there). The camera rises while you fly and the edges of the map keep you in. No wild battles, trainers or doors on the way. It asks what Fly asks: a Pokémon that knows Fly, and you ride it: the Pokémon that knows Fly carries you, in its own sprite from your HeartGold or SoulSilver (in the same ROMs folder), facing the way you fly, with its shadow on the ground below. Without HeartGold or SoulSilver you fly as yourself, raised above the ground.
- **Platinum's weather reaches the edges in widescreen.** The sandstorm's dust (Route 228), the blizzard's snow (Route 216 and 217) and falling ash are a background layer as well as falling specks, and only the specks went on beside the 4:3 picture. Cloudy weather, heavy rain, thunder, fog and deep fog no longer leave a dark line down each edge of the 4:3 picture.
- **Android: a big ROMs folder no longer leaves a black screen** (#232). FullDex walks the folder once and only looks again in the folders that hold games. Settings > GAME LIST > ROMS FOLDER picks the folder again.
- **Report A Bug: the details, ready to paste** (Settings in the pause menu, and About in the launcher). It copies the version, platform, game, display settings and the last 200 lines of `game.log` to the clipboard, and writes `diagnostics.txt` beside the log for attaching. Nothing is sent anywhere: paste it into Discord or a GitHub issue.
- **3DS games: setting up from a folder on another drive works again** (#235, PR #236 by OzWookiee). Short paths are copied without the long-path prefix that some drives refuse, and a failed copy says which step failed and why.
- **Switch: full speed in busy places without sys-clk** (#257). Games ran at the Switch's standard speeds (processor 1020 MHz, memory 1331 MHz in handheld), so HeartGold's Goldenrod City needed 22 ms a frame and played at 41 to 46 FPS. While a game runs the processor is now at 1785 MHz and the memory at 1600 MHz, as the old CPU BOOST had it, back to the standard speeds in the pause menu and when you leave the game: Goldenrod now takes about 14 ms a frame and runs at a steady 60. The clocks are set once and checked every 10 seconds (docking can change them back). It uses more battery; `cpu_boost=0` in settings.cfg turns it off, for example if sys-clk sets your clocks.
- **Switch: less work per frame in 3D places** (#257). The DS hardware is compiled with more optimisation, the 3D command lists games send by DMA go straight to the geometry engine, and the widescreen polygon lists are waited for by the thread that sends them to the graphics chip instead of by the emulation. Goldenrod went from 13.7 to 12.9 ms a frame (same game state, checked frame by frame on PC).
- **Switch: smoother with fast forward and LOWER RES WHEN BUSY** (#257, #129). Going in and out of fast forward's low resolution rebuilt the 3D picture's memory every time, and the graphics chip stopped while it did; one player's session did it 461 times. The size before is now kept and reused (55 rebuilds in the same session), and LOWER RES WHEN BUSY sticks to a few sizes and waits longer before trying full detail again after it has had to drop.
- **Switch: no more crash when fast forward or LOWER RES WHEN BUSY changes the 3D picture's size** (#129). The memory of the old picture was freed while the screen could still be showing it; it is now kept a moment longer. The same goes for the PC, Android and the other platforms, where it could show a wrong frame.
- **Platinum's party screen keeps its blue-grey sides** (#245). With the third Pokémon of the left column chosen, the bars beside the screen turned orange.
- **One D-pad press moves a menu once** (#202). Some pads (an 8BitDo Lite 2 on an iPad) let go of the D-pad for a moment while it is held, and the game list or the pause menu then moved twice. A direction let go for less than 45 ms now still counts as held.
- **The games' soft reset works from a controller** (DS games). L + R + START + SELECT restarts a DS Pokémon game, but START + SELECT (or START alone, on phones, the Switch and the Steam Deck) opened the pause menu first. With L, R and SELECT held, START now goes to the game.
- **On-screen controls stay hidden while you play with buttons** (DS games, touch screens). Once a controller or a handheld's own buttons hid them, any finger on the screen brought them back, so on a Retroid Pocket and similar handhelds they came back every time you used the DS touch screen. Now only a finger where a control is brings them back.
- **Game Options works from the launcher's banner** (#269). Opened with the GAME OPTIONS button, the game's menu went back to its first row on every click or Enter, so nothing in it could be chosen.
- **DS games: smoother, faster fast forward on phones and handhelds.** Where a device can't fit all the frames of 2x, 4x or 8x fast forward into one refresh, FullDex now shows a steady 30 pictures a second and fits as many frames into each as it can, instead of dropping to a few pictures a second in busy scenes. On a Pixel 9 Pro XL at 4x, Black 2's Aspertia lookout went from about 1.3x to 3x-4x speed. Thanks to tripplyons (PR #318).
- **Android: faster widescreen.** The widescreen 3D is drawn straight to the screen without an extra copy, with lighter graphics work and the game kept on the phone's faster cores, so busy scenes run more smoothly. Thanks to tripplyons (PR #318).
- **Ultra Sun and Ultra Moon on Windows: battle buttons and an X menu made for one screen.** In the One screen layout the battle's bottom screen is no longer a box in the corner: the commands, moves, Z-Moves, Mega Evolution, targets and an info column of the Pokémon on the field are panels of their own over the battle, made live from the game's own pictures, and clicking one presses it (PR #247 by CharizardMT). With Menus: Laid out, the X menu's six options stand on their own without the yellow background, with labels you can read over any scenery and L and R together above them (the page dots are gone; the green "!" of news on the other page moves onto its key). It works with Vulkan and OpenGL, every Resolution and Aspect Ratio and any window size. An empty `usumfix_off.txt` in the game's folder brings back the program's own layout.
- **Blowing into the microphone: hold L and R together** (DS games; Discord). The Underground's fire trap in Diamond, Pearl and Platinum, and anything else that asks you to blow, heard nothing, so the fire never went out. While a game listens, L and R held together blow into it, and a note says so every time.
- **GBA SHINY ODDS works when you hunt by loading a state** (Discord). A wild Pokemon that was already made when the state was saved (Birch's Poochyena, a legendary in front of you) got one roll only, so loading the state again never changed it; now every load or reset rolls again, and the rolls no longer start the same each time the app opens.
- **HMS WITHOUT TEACHING** (Diamond, Pearl, Platinum, HeartGold and SoulSilver; in CHEATS, off to start, suggested in #dev-collab): Cut, Surf, Strength, Rock Smash and the other field moves work without a Pokémon that knows them, once you have the badge. The first Pokémon in the party uses the move. Achievements are not followed while it is on.
- **NEXT BOSS shows the Elite Four's rematch too** (Black, Platinum, HeartGold and SoulSilver). Under the Elite Four's first teams, a line gives their stronger teams for once you are Champion, with each member's levels, read from the game's own trainers.
- **Two ROMs of one DS game no longer share a save.** A full-size hack that matched no release (a Renegade Platinum beside Platinum) was taken for its game and played from the game's save, each over the other's. The ROM that is not a clean release now plays as a hack with a save of its own, a copy of the game's save the first time so nothing is lost.
- **GBA Ruby and Sapphire are listed as games, not ROM hacks** (#238, PR #240 by OzWookiee). Their cartridge codes were missing, so every revision went into the ROMHACKS tab.
- **3DS games: kanji in Japanese** (#239, X, Y, Omega Ruby and Alpha Sapphire). Characters the game takes from the console's own font (every kanji, and some words on the language screen) showed as grey boxes or not at all: the font was put where the game's next block of memory covers part of it. Without a font dumped from a 3DS there is now a built-in one with every common kanji (Noto Sans JP), where before it had only English letters.
- **Omega Ruby and Alpha Sapphire: the battle buttons stay still in a single battle** (#242). They moved up whenever your Pokémon's HP box showed and back down while the text box hid it. They still go up above the HP boxes in double, triple and rotation battles.
- **Omega Ruby and Alpha Sapphire: the X menu's cursor no longer hops** while it moves between buttons on a phone (#243).
- **FireRed and LeafGreen in widescreen: Route 12's bridge** (Discord). Coming from Route 11, the wider view showed Route 12 before you stepped onto it, drawn with Route 11's tiles, and it kept them after you crossed (roofs and signs where the bridge is). The view is now redrawn when you step into the next map. Every FireRed and LeafGreen widescreen patch (English 1.0 and 1.1, French, German, Spanish, Italian).
- **GBA games: SHINY ALERT** (Settings, Gameplay; on by default; from PokeDaisy 1.6). A message when a shiny Pokemon comes out against you in a battle, so you don't miss it.
- **GBA games: ITEM POPUPS** (Settings, Gameplay; on by default; from PokeDaisy 1.6). A message when an item goes into the bag, such as "OBTAINED POTION x2", whether it was picked up, given or bought. Loading a save does not count.
- **GBA games: MOVE ADVICE** (Settings, Gameplay; on by default; from PokeDaisy). A party Pokemon's page lists its next level-up moves and the TMs in your bag it can learn, each with LEARN, SKIP or FORGET <move> and why, worked out from the game's own move data and type chart. For the original games' moves; a hack with its own moves gets none.
- **GBA games: EGG PREVIEW** (Settings, Gameplay; on by default; from PokeDaisy). An egg's page shows what will hatch from it: its name, picture, types, stats and moves.
- **GBA games: LEVEL CAP** (Settings, Gameplay; off by default; from PokeDaisy). No Pokemon goes past the top level of the next gym leader's team (by the badges in the save), and with all eight badges the Champion's. FireRed, LeafGreen, Emerald, Ruby and Sapphire in every language; not a known ROM hack.
- **Hub: Kalos and Alola Pokemon icons.** The combined Pokedex drew a dot for each Pokemon from #650 on, as no DS game has their icons; they now come from Ultra Sun / Ultra Moon (or Sun / Moon) when one is in your games, read from its ROM.
- **Launcher: first start setup.** A new player is asked a few questions: one screen or two (Android's dual-screen devices), how a DS game's two screens show, fill the screen or keep the DS shape, touch, controller or keyboard, and where the ROMs go (Choose ROMs Folder). Each answer sets the matching setting; Settings > SET UP AGAIN asks again.
- **Launcher: Add ROMs.** An empty library, or an empty DS, GBA or 3DS tab, has an Add ROMs button: where the ROMs go on this device, and Choose ROMs Folder.
- **DS games: Pokedex search.** The companion's POKEDEX has a SEARCH row: a Pokemon's name (or part of it) or its number. One not yet seen is found by its number only. The GBA games' POKEDEX has the same SEARCH row, with the same on-screen keyboard (a keyboard's own keys type too; B clears the search).
- **Android: a change of screen density no longer restarts the game** (#176, a Galaxy Z Fold opened or closed, or Display size changed in Android's settings while playing). Android started the game's screen over and FullDex closed; now the game keeps running and draws at the new size.
- **Linux, a 120 Hz or 240 Hz variable refresh screen (G-Sync, FreeSync): DS games no longer drop to about 9 FPS** (#250). FullDex asked the driver to hold each picture for 2 or 4 refreshes, which on such a screen can last 100 ms; when the pictures are held far longer than that, FullDex now paces them itself. The GBA games the same (they looked choppy there, a picture every 30 ms). FullDex's window also asks the driver for the screen's fixed rate (NVIDIA's __GL_GSYNC_ALLOWED and __GL_VRR_ALLOWED, Mesa's adaptive_sync), unless you set them yourself.
- **A new game's blank save is no longer a "Problem".** A GBA game makes its save file at once, empty until you save in the game: Manage Saves said Problem and Play asked about it every time. Now it says No Save Yet; a blank save after one that had a game in it (its backup) still asks.
- **Settings, ROMS FOLDER:** shows the folder's name; the whole path ran over the row's name.
- **No games yet:** the library is one card, Add Your Games, saying where the ROMs go with the Add ROMs button, in place of an empty "Your Games, 0 Games" page.
- **Two screens (AYN Thor and other dual-screen handhelds, Android).** With SECOND SCREEN on DS SPLIT, a COMPANION button under the DS touch screen on the bottom display swaps it for the Companion Window (party, bag, map, Pokedex, battle, guide) and back, as PokeDaisy does; the top screen stays one wide picture. The GBA games now show the Companion Window on the second display as you play (tap its tabs), where they left it empty.
- **GBA games: a party Pokemon's page.** Its card is headed by its name (it showed the chosen row's, "Put in"), and PUT IN names the box (it could show none).
- **Launcher: ROMs page buttons after choosing a tab.** Having picked a tab (DS, GBA...) and then opened ROMs, a tap on Choose ROMs Folder opened that tab's Move / Hide menu instead.
- **GBA companion: a party Pokemon's page opens with A again** (keyboard and controller). Its rows took only a tap, so TAKE ITEM and PUT IN BOX were out of reach without a touch screen.
- **GBA games: NO HMS NEEDED** (Settings, Gameplay; from PokeDaisy 1.6). Cut, Surf, Strength, Rock Smash, Waterfall and Dive work once you have their badge, without a Pokemon that knows them: the first Pokemon that isn't an egg does it. Ruby, Sapphire, Emerald, FireRed, LeafGreen in every language and the hacks that keep their code.
- **GBA games: EXP SHARE** (Settings, Gameplay; from PokeDaisy 1.6). The whole party gets EXP from a win, not only the Pokemon that fought: SPLIT shares it out, FULL EXP gives each what one Pokemon alone would get. Eggs and fainted Pokemon get none. Ruby, Sapphire, Emerald, FireRed, LeafGreen and the hacks that keep their battle code; not offered where a hack runs its own (Radical Red, Unbound).
- **GBA games: fast forward held stays on while you walk** (Discord). A direction pressed with fast forward held ran at normal speed for a quarter of a second, so walking stuttered at every turn. On the overworld with nothing open it now stays fast, as in the DS games; in menus, text and battles a quick tap still moves the cursor once.
- **Pokémon X and Y saves can be imported** (Discord). The Saves page expected every 3DS save to be Omega Ruby's size (472 KB), so an X or Y save (405 KB, from Azahar or a 3DS) was refused as the wrong size. Each 3DS game now checks its own size: X and Y 405 KB, Omega Ruby and Alpha Sapphire 472 KB, Ultra Sun and Ultra Moon 435 KB.
- **X, Y, Ultra Sun and Ultra Moon: an Outlines option** (#262), as Omega Ruby and Alpha Sapphire have. In a 3DS game's settings, Outlines off takes away the black lines the game draws around people and buildings from the depth of the scene; the characters' own shading stays. On by default. (Found and checked in X's and Ultra Sun's fields; Y and Ultra Moon use the same passes.)
- **Android: the game list starts full screen** (#265, PR #267 by JediRhymeTrix), set before its first picture, so the Anbernic RG Rotate (720x720) no longer freezes or goes black at the start.
- **DS games: fast forward stays smooth on slower PCs such as the Steam Deck** (#246, #244, PR #260 by Volcano08). It chooses how many frames to run for each picture from each picture's real cost as measured on your machine (drawing it, and the music kept at normal speed, had been left out), so it no longer picks more than fit and drops pictures the whole time. On a PC it now always shows a picture every refresh where two frames or more fit in one: 8x on a Steam Deck, which cannot run eight frames a refresh, had shown fewer than 30 pictures a second to run them. And it no longer draws a widescreen world that is never shown (a whole picture at the 3D RESOLUTION, every picture of fast forward), which helps most at 2K and 4K; FAST FORWARD LOW RES makes it lighter still.
- **DS games: the music in fast forward stays at its normal speed.** Where fast forward shows a picture every second or third refresh, the music had played at half or a third of its speed. Pressing fast forward, or a new song starting, no longer holds the game up for a moment (a tenth of a second the first time, about 30 ms after that), and tapping a direction in a menu with fast forward held no longer starts the song over.
- **DS and GBA games: Fast Forward Sound off stays silent in menus and battles.** Moving the cursor with fast forward held, to choose a move or an item, played a short burst of the game's sound each time.
- **HeartGold and SoulSilver (and the hacks built on them, as Heartfelt Gold): the Move Relearner and the move tutors keep both screens up in the merged view.** Moving down the list of moves to teach used to drop back to the top screen alone (the Pokémon's own moves) at every press; now the list stays beside it the whole time.
- **HeartGold and SoulSilver (and the hacks built on them, as Heartfelt Gold): the Safari Zone's Area Customizer and Mom's savings show both screens in the merged view.** Arranging the Safari Zone's areas (or placing their objects) showed only the top screen's card, and putting money into Mom's bank or taking it out showed only the overworld with the money windows: the areas to arrange and the keypad for the amount, on the touch screen, could not be seen. Both screens now stand side by side the whole time.
- **HeartGold (and the hacks built on it): the leaves that fall while the Kimono Girls dance for Ho-Oh fill a wide view.** They fell only over the middle 4:3 of the picture, and each leaf touching the screen's edge was drawn out into an orange streak to the side of the view; now they fall across the whole width, without streaks, at any 3D resolution.
- **Black 2 and White 2: the Memory Link, without a second DS.** Manage Saves has a Memory Link row for Black 2 and White 2: choose your Black or White save (the one FullDex plays, or a .sav in the import folder) and the game gets its memories as the Unova Link brings them over the wireless: the Memory List and its events, the musical's props, and what the game remembers of the first story. As in the game, linking another player's save asks first. Only the key data kept beside the save changes, the save is backed up first, and the Black or White save is only read.
- **HeartGold and SoulSilver (and the hacks built on them, as Heartfelt Gold): the X menu meets the view's right edge, with the Running Shoes button under it.** On the single-screen view the menu's panel now reaches the right edge (it stopped just short of it), and the Running Shoes button is a bar as wide as the panel, under it, with its button and RUN ON or OFF named below (it was a small copy of the game's button left of the panel's foot). The two stand together in the middle of the view's height, a little smaller to fit, and while running is off the whole bar is grey (the game leaves the button's border orange).
- **HG-Engine hacks (Heartfelt Gold and others): the Pokédex has every Pokémon, to #1025, in national order.** HG-Engine moves and grows most of HeartGold's tables, and the Companion read them as HeartGold's: the list stopped at Arceus, and an entry had no moves by level, no TMs, no egg moves and the wrong ability when its number was past 255. Each table is now found in your ROM by its shape (hacks build different versions of the engine, which keep them in different places), so an entry has its picture and shiny picture, its Pokédex text, height and weight, its types (the Fairy type among them), base stats, abilities with its hidden one, how it evolves (the engine's new ways too: at night, at dusk, in the rain, knowing a move of a type, with a Dark type in the party, by nature, and the rest), the moves it learns by level (those it learns as it evolves as Evo), its TMs and HMs by the game's own names (TM001 to TM229, HM01 to HM08; the TRs and Omega Ruby's HM07 only when the game hands them out somewhere), its tutor moves (159 in Heartfelt Gold) and its egg moves, and whether you have seen or caught it, from the larger Pokédex the engine keeps in your save. Victini on have their national numbers (#494 on; the engine keeps them 50 further on).
- **Forms in HG-Engine hacks:** Megas, Primal Kyogre and Groudon, regional forms and the rest each have their own entry, under FORMS on their species' page, with their own stats, types, abilities, moves and pictures (a form with no moves of its own, as a Gigantamax one, has its species'; Back goes to the species). The engine names none of them, so a Mega is named by its stats (100 more than its species', as every Mega's, and only among the forms that revert after battle; X, Y and Z by their Mega Stones' names) and the others by their form number in the game's own list. A species' WHERE TO FIND has its forms' places too, and a party or trainer's Pokémon in a form (as Heartfelt Gold's Hisuian Typhlosion) shows as that form: its icon, types, stats and moves (it showed as its species).
- **The Fairy type and the game's own type chart in HG-Engine hacks:** TYPE MATCHUPS and an entry's TAKES FROM ATTACKS follow the hack's own chart, read from its battle code (Fairy's matchups, and Steel no longer resisting Ghost and Dark where the hack has it so), and the Pokédex's TYPE filter has Fairy.
- **Party, Bag and Location in HG-Engine hacks:** the party's Pokémon past #493 are shown (they were left out) with abilities past 255; the Bag reads the engine's larger pockets (245 items, 92 key items, 26 balls; the pockets after Items were read from the wrong place) and has every item's name, icon and description (2,685 in Heartfelt Gold); places, wild Pokémon and where you are on the map come from the hack's own map headers (DSPRE's dynamic headers, as Heartfelt Gold has; they were missing); and a Repel's steps, and FullDex Nav's Repel, use the place the hack's save keeps them (HeartGold's place was used). A hack built without the engine's save changes keeps HeartGold's own save, and is read as that.
- **PARTY no longer leaves out a Pokémon the game is part way through changing as it is read.** Its words already changed and the rest not are told apart by its checksum. Heartfelt Gold goes over one party Pokémon every other frame, and a read on that beat, as every half-second read could be, left it out every time.
- **Key trainers first in TRAINER TEAMS** (SEARCH REFERENCE; HeartGold, SoulSilver, Black, White, Black 2, White 2 and their hacks): with nothing searched for, the Gym Leaders, Elite Four, Champions, rivals, Team Rocket's bosses and the other named trainers are listed first, each with its levels (a hack's rematch teams among them), then the other trainers. A team shows each Pokémon's level, held item, and its ability and nature where the trainer sets them, and its moves; HG-Engine's trainer records (abilities, natures, balls, IVs and EVs, and the rest) are read as the engine writes them. Trainers' names in HeartGold, SoulSilver and their hacks show (the game keeps them compressed, and only their classes showed), and PKMN TRAINER has its PK and MN.
- **Where to find each item** (HeartGold, SoulSilver and their hacks): an item's page (from BAG, or SEARCH REFERENCE's ITEMS) lists the places it is given to you, lies in an item ball or is hidden, and how many, read from each map's own scripts and events; a TM or HM says the move it teaches. In HG-Engine hacks, GUIDE's pages for the HMs and key items are made from the same (where the hack puts them), with the hand-written pages about the story kept.
- **HG-Engine hacks made with the engine's earlier versions are known too** (Garbage Gold, Mythic Silver, HeartGold Generations, Golden Shield, Iridium, Shadows of Time). They keep a file of moves for each Pokémon, HeartGold's own egg moves, TMs and one-byte abilities, and their forms and icon palettes in tables of their own, so the Companion took them for HeartGold: the Pokédex stopped at Arceus, moves by level were nonsense, forms were "-----" and the newer Pokémon had no icons. Their Pokédex now goes to #1025, each form named (a Mega by its stone where the hack marks only the forms battles change), with its icon, abilities, moves, TMs, height and weight; GUIDE's HM pages name their moves; and their trainers' teams are read, the older extra fields too (a nicknamed Pokémon left the rest of its team unread).
- **Trainer teams in HG-Engine hacks:** a Pokémon whose level the hack sets as you go (Mirror Gold's level scaling) shows its level as "?" instead of the whole team being left out, and a level no Pokémon reaches in a hack's moves (981, on Koraidon) is left out of its moves by level.
- **Item descriptions in HG-Engine hacks with items of their own** (Hardlove Gold, Mirror Gold): the engine's descriptions are read even when the hack adds items after them. Every item had none, and the Master Ball the hack's own Starter Card's.
- **A hack's own types past Dark (Iridium's) no longer stop its type chart being read.**
- **A hack whose text is laid out unlike its game's turns the Companion off** (Origin HeartGold, made from the Japanese game): its pages showed other text, as dialogue for trainers' names, where the names should be.
- **GUIDE's NEXT BOSS and GYMS in ROM hacks** (Heartfelt Gold and the other HG-Engine hacks, and other hacks of HeartGold, SoulSilver and Platinum the same way): each leader's team is the hack's own, read from its trainers, instead of HeartGold's or Platinum's. A hack whose gyms are not its game's eight leaders (Mythic Silver, Iridium, Garbage Gold) has neither, as its badges would point at the wrong leader.
- **The evolution family in HG-Engine hacks** (POKEDEX, and PARTY's evolutions ahead): an evolution into a form is listed (Pikachu into Alolan Raichu) and the engine's unused records are left out.
- **GBA ROM hacks: POKEDEX reads each hack's own Pokémon** (Radical Red, Unbound, Ultra Violet, Emerald Legacy, Emerald Imperium, Heart and Soul, Wishes of Tomorrow, Generation 3 Evolved, Inclement Emerald, Elite Redux, R.O.W.E. and Monomyth, and the hacks built the same ways). Each table is found in your ROM by what it holds, as the hacks move and grow them: pokeemerald-expansion's (Imperium, Heart and Soul, Wishes of Tomorrow, Generation 3 Evolved: every Pokémon to #1025 and their forms, read from the expansion's own records, with their compressed pictures), the Complete FireRed Upgrade's (Radical Red, Unbound: found where FireRed's own code now loads them), and the hacks with records of their own shape (Inclement Emerald, Elite Redux and its pointed-to names and abilities, R.O.W.E., and Monomyth's own Pokémon). An entry has its stats, types, abilities with the hidden one, moves by level (those it learns as it evolves as Evo), TMs and egg moves where the hack keeps them as the games do, its picture, and where to find it with the time of day where the hack has one.
- **GBA ROM hacks: PARTY, BAG, LOCATION, the POKEDEX's seen and caught, and BATTLE INFO read each hack's own memory.** The twelve hacks above are known by your ROM's exact version (as PokeDaisy, from whose gamedata and checks most of their addresses come: Wishes of Tomorrow 1.3, Generation 3 Evolved, Inclement Emerald and Elite Redux 2.65.5.2b were found for FullDex): their Pokémon as each keeps them (the expansion's packed fields, the Complete FireRed Upgrade's unencrypted ones, R.O.W.E.'s and Elite Redux's own 76-byte records, Monomyth's own key), their own bag pockets by the game's own names (Medicine, Mega Stones, Power Ups and the rest; Elite Redux's bag, which keeps no quantities, as one list), their money, their larger Pokédex, and their own battle records for BATTLE INFO, with the Fairy type. A hack rebuilt from source that FullDex doesn't know turns these pages off instead of showing another game's memory as its own.
- **The Fairy type in GBA hacks** that have it: types, TYPE MATCHUPS and BATTLE INFO follow the newer chart (Fairy's matchups, and Steel no longer resisting Ghost and Dark).
- **BATTLE INFO in HeartGold and SoulSilver (US and Australian carts), and the HG-Engine hacks built on them (Heartfelt Gold and the others):** the foe with its level, HP, types, ability and held item, how each of your moves does against it and your party's matchups, in the Companion Window's Battle tab too. It said "cannot read this game's battles yet". A Mega or regional form in battle shows as that form, and the engine's earlier versions (one-byte abilities) are read their own way.
- **Item icons sit in the middle of their space** (BAG and an item's page). The DS games draw each item in the top left corner of its 32 x 32 picture, so the icons sat high and to the left of their row.
- **iPhone and iPad: games have sound with the Ring/Silent switch on silent** (#116). The switch muted the game, as it mutes a phone's alerts; now the game plays like a video does, and the player's own music still plays alongside it. GBA games too.
- **Ultra Sun and Ultra Moon: the battle buttons keep their words after the X menu** (#264). Opening the X menu and then starting a battle left the battle's FIGHT, POKÉMON, BAG and RUN buttons blank, with the X menu's L and R stretched across FIGHT: the words were written into the picture the X menu's labels had used, at its old size. The 3DS programs now make that picture again at the new size (in 1.7.1's rebuilt 3DS programs, on every platform).
- **3DS games in Spanish, Italian and French: the help for settings that can be turned off reads right.** "Off" is "No" or "Non" there, and five help lines read as "not" (the Outlines help said turning it off does not save the graphics card any work); the setting's name is now in quotes.
- **Portuguese (Brazil)** interface language, for the launcher, Fulldex menus and the Guide. DISPLAY > LANGUAGE > PORTUGUÊS, or AUTO on a Brazilian system locale. The Companion pages (PokeDaisy) stay in English for now, as they do for Japanese and Korean.
- **3DS games: the Mega Evolution button shows in ordinary battles** (#199), not only in the Battle Maison.
- **3DS games: building a game no longer stops at one part that fails to compile** (#204). That part is built again on its own, then without optimisation, and the rest goes on.

### Guides

- Guide: explain Hold-mode cursor assistance and how to keep fast forward continuous while selecting DS battle commands (#246).
- Explain custom DS Action Replay files on Android, accessible Cheats Folder selection, exact ROM filenames and the current lack of an in-app text editor (#259).
- Guide: replace obsolete Builder 0.1 instructions with the current Put On My Switch/Phone setup flow (#261).
- Guide: explain the existing custom 3DS PNG texture-pack loader, supported folders and filenames, and the HD textures setting (#266).
- Linux guide: explain x86_64 versus aarch64 downloads and how to diagnose an exec format error (#254).

### DS and GBA

- DS and GBA zoom offer finer 1.1x, 1.2x, 1.3x and 1.4x choices (#253). GBA keeps larger whole-pixel choices and limits fine choices to its supported map window. Text, menus and battles still pull the camera close automatically.
- GBA: pace presentation at 60 pictures per second when the graphics driver accepts vsync but does not wait for it (#250). This addresses the runaway presentation counter; the broader DS/3DS slowdown still needs device verification.
- DS games on phones can use the explicit Vertical layout in portrait orientation, with touch controls below the stacked screens. Other layouts stay in landscape; GBA and 3DS portrait support are unchanged (#58).
- Save-state dates classify Today and Yesterday using local calendar dates, including 23-hour and 25-hour daylight-saving days. Future-dated files show their actual date. FullDex DS/GBA state timestamps on Switch use the console time zone rather than newlib UTC.
- DS save states refuse directories or special files at a slot or previous-state path, preserving those paths instead of moving or deleting them during a save.
- DS and GBA state recovery refuses directories or special files at pending/recovery filenames, preserving those paths rather than moving or deleting them as interrupted state files.
- **DS: sharp text follows changing crops and transparency.** The sharp 2D and text layer kept old pixels when only its cut or see-through rules changed, and a failed texture upload could leave a stale picture on screen; both are redrawn now, and a failed upload is tried again on the next frame.
- **DS: no stale picture when sharp scaling fails.** If the sharp enlargement cannot be prepared, that frame shows the fresh picture unenhanced and tries again on the next one.
- **DS: less work putting the widescreen picture together.** The soft side bars reuse their colour sums, the uploaded world is kept while the game has not changed it, and the coverage coordinates are worked out once per row and column. The picture is the same pixel for pixel; on the Switch, putting it together in HeartGold's Goldenrod went from 7.6 to 5.8 ms a frame.
- **DS performance diagnostics:** detailed logs no longer reset the wait counters that the per-frame timing file and LOWER RES WHEN BUSY read (a frame could show a wait of trillions of milliseconds). A repeatable six-setting comparison plan and report tool are in tools/.

### Saves and folders

- Changing the saves folder now stops on unreadable folders, failed copies or linked paths inside either folder, keeping the current folder active. Existing destination saves are preserved, and sibling folders such as `saves-backup` are accepted.
- Choosing a folder for save states, cheats or settings now keeps the current folder active if copying fails. Nested destinations and linked entries are rejected instead of switching to an incomplete copy.
- Recovery after an interrupted folder move keeps files on both sides while the move was still copying. It no longer deletes matching destination files that may have existed before the move; a retry can reuse complete copies.
- A folder move now checks that its recovery journal closed successfully before using it. A buffered write failure keeps the previous journal instead of replacing it with a truncated one.
- Folder-layout migration and undo stop if a directory cannot be fully listed or contains linked paths. FullDex keeps the current layout instead of moving only the readable files and hiding the rest.
- Folder moves refuse source and destination paths that identify the same file. Recovery also preserves such files in older move journals instead of deleting the only copy through a folder alias.
- Folder-based cloud sync stops when an existing remote save cannot be read, instead of treating it as missing and uploading over it. Resolve the read problem before retrying.
- Switching games while a cloud save is still busy clears the previous game's sync context. If the new game cannot start syncing yet, a message explains that cloud sync is off for that session; later save events cannot reuse the previous game's path.
- **Settings keep long values when they are rewritten.** Long folder paths and comments were cut into pieces when controls or launcher options were saved, and a piece could be read as a control. Settings are now read whole line by line, and a file that cannot be read completely is left as it is instead of being rewritten without its other lines (the log says so).

### Shortcuts

- Desktop shortcut lookup and removal now use the same supported-game rules as creation. Selecting a ROM hack on Windows or macOS no longer finds or removes the original game's shortcut instead.
- Desktop shortcut removal now reports permission and deletion failures instead of saying the shortcut was removed. If the launcher entry cannot be removed, its icon is kept and later removal steps stop; already missing entries remain harmless.
- Linux desktop shortcuts honor a custom XDG config folder and a disabled desktop. Applications-menu shortcuts still work, while home-directory desktop entries are left alone when the desktop is disabled. Invalid relative XDG base paths use the standard defaults.
- Linux shortcuts decode quoted desktop-directory paths correctly, including escaped quotes, backslashes and dollar signs. Malformed or unsupported assignments are ignored without executing shell text.
- Linux shortcut names preserve leading spaces in custom display names. Desktop-entry spaces are escaped explicitly; exact ROM arguments and working directories remain covered by launch tests.
- Steam shortcuts reject excessively nested, damaged VDF data instead of exhausting the launcher stack. Unsupported files are left untouched.

### 3DS setup

- **3DS preparation on Linux:** signals no longer interrupt the output reader or make an unfinished preparation process appear successful. Failed reads and unavailable process results are reported as errors.
- **Quitting during 3DS preparation:** the background worker keeps its state alive through shutdown, avoiding access to freed preparation text or a destroyed mutex. Quitting still does not wait for the build.
- 3DS setup reports a blocked tool path when a directory or special file occupies the place of a required file. It preserves the obstruction and allows retry after it is resolved, instead of reporting an incomplete copy as successful.
- 3DS runtime-kit copying refuses overlapping source and destination folders before creating files. This prevents copying a kit back into itself or modifying its source through an enclosing destination; separate sibling folders remain supported.
- 3DS setup on Windows enumerates long runtime-kit folders through the wide Windows API, preventing the MinGW directory iterator from reading the wrong folder and failing to copy required files. Existing destination files are preserved.

## FullDex 1.7 (20 November 2026)

- **Pokémon X, Y, Ultra Sun and Ultra Moon (3DS beta).** FullDex lists a .3ds dump of any of them with your ROMs and plays it the same way as Omega Ruby and Alpha Sapphire: on a PC the game's code is built once from your dump (about 5 minutes), on a phone too. Each keeps its own save (pokemonx.sav, pokemony.sav, ultrasun.sav, ultramoon.sav) with your other saves.
- **The 3DS games on your Switch, set up from FullDex on a Windows PC.** In a 3DS game's Game Options, Put On My Switch finds the Switch's SD card in the PC, builds the game from your own dump (5 to 10 minutes) and copies it to the card, with the shaders the Switch saved as missing. The Switch tools download once (about 90 MB). On the Switch, a dump that is not set up yet says how. Save To A Folder Instead works without a card.
- **The 3DS games at full speed on phones, with the help of a PC.** Put On My Phone builds the game's code on a Windows PC in a few minutes. Put that file beside the dump on the phone and FullDex uses it on the first Play. A phone can still build it itself (about 25 minutes, plugged in), or play right away through the emulator.
- **3DS games: Vulkan on Windows, Linux and Android, beside OpenGL.** The game's Settings > Graphics: Auto, Vulkan or OpenGL, from the next start. Auto uses Vulkan on Windows with AMD or Intel graphics and OpenGL everywhere else (Linux, phones, NVIDIA). On Linux the Vulkan program ships beside the OpenGL one (pokemon-oras-vulkan); on Android it is a second library in the app, started for a game set to Vulkan. If Vulkan cannot start, the game goes back to OpenGL by itself: on Windows and Linux in the same start, on Android with one restart, and it stays on OpenGL until Graphics is changed again.
- **The 3DS games' own menus in FullDex's language:** English, Spanish, Italian, French, German, Japanese and Korean.
- **Nintendo WFC: online play and Mystery Gifts through a community server** (SETTINGS > OPTIONAL FEATURES > NINTENDO WFC, off to start). Nintendo's WFC servers closed in 2014; with this on, the names under `nintendowifi.net` resolve to AltWFC/WFZwei instead (`wfc_server` in `settings.cfg` for another server), and the games' own online menus work again: Mystery Gift's GET VIA NINTENDO WFC (one gift at a time, received in the game), the GTS and the Wi-Fi Club. Set up a Nintendo WFC connection in the game once (any access point; automatic DNS is fine). The community servers are not run by this project and may change.

- **A Spanish (or other full-size) DS game is its own game again, not a ROM hack.** 1.6 treated a full-size dump that matched no listed release as a hack: the Hub showed it read-only and it played from a save of its own. Only a trimmed ROM is a hack now. A save played that way since 1.6 is put back as the game's own, and the save it replaces is kept as `.before-1.6.1`.
- **Auto Save State and Resume on Start (DS and GBA games, both off by default)** (#214). Settings > Playback in DS games, Controls in GBA games. FullDex keeps a separate state every minute, when the app goes to the background and when you quit, and can start the game from it next time. Your in-game save and your manual slots are left as they are, and a changed ROM or hack gets its own automatic state.
- **A save state cut short no longer stops its slot working.** If FullDex closed while writing a state (a crash, the power going), that slot refused to save again until a file was deleted by hand. The half-written file is now kept aside as `.pending.failed` and the slot saves as normal.
- **Reset Game shortcut** (#168): Controls > Keys and Buttons > Reset Game. It has no key or button until you choose one.
- **RetroAchievements: a card when you unlock an achievement**, with its badge, title, points and how rare it is, and a Game Mastered card when you finish the set (thanks OzWookiee). It uses FullDex's own glass style; RetroAchievements > Unlock Banner > Classic gives the pixel-font card instead.
- **Settings answer to the controls you can see** (thanks to the input work in #210). On Off/On pills, arrows and picture cards, a tap or click changes the setting directly; the mouse wheel scrolls settings pages and lists; tapping outside a pop-up cancels it; rows that open a page say so and show their current setting underneath. A and Enter still change a setting, as before.
- **UI Size** (thanks a1ex4): larger menus and overlays for small screens such as 640x480 handhelds. Auto picks 1.5x below 720 lines; 1x to 2x can be chosen.
- **GBA pause menu: swiping scrolls it** (#203) instead of switching a cheat on or off under your finger.
- **Right stick zoom works when Swap Screens is on another button** (#206).
- **Linux:** the ROMs folder is chosen with your desktop's own folder picker (KDE or GNOME), and Cancel really cancels (#200). On screens of 120 Hz and up, a graphics driver that ignores vsync (as with NVIDIA PRIME offload, `DRI_PRIME=1`) no longer makes the game run about 3.5 times too fast (#211).
- **HeartGold and SoulSilver battles (and the hacks built on them, as Heartfelt Gold):** the Mega Evolution move list now also works in the white-background battles (in buildings and Gyms, as Jasmine's) and while the button flashes from a press.
- **HeartGold and SoulSilver (and the hacks built on them, as Heartfelt Gold): a battle's Yes / No buttons on their own.** "Make it forget another move?", "Will you switch your Pokémon?" (the Switch battle style, before the other trainer's next Pokémon comes out) and the battle's other two-button questions show only their two buttons, made smaller, one above the other at the right end of the band below the battle, with the message box beside them, as the battle's commands are laid out (and as Black and White lay out these questions): nothing of the battle is covered (they had covered the player's HP box). They are cut along their own rounded outlines, without the band of the touch screen's background round each (white in a building, light green in grass) or a frame, and the message box reaches them on a wide view and is drawn a little smaller on a narrow one when its question is long. "Will you switch your Pokémon?" had not been recognised (its "Switch Pokémon" label crossed the spot where the buttons were looked for), so the whole touch screen was pasted over the battle instead. The game's cursor and a pressed button's flash show as on the DS, and the buttons go as soon as one is pressed.
- **3DS games:** a decrypted dump without the NoCrypto marker is recognised instead of being called encrypted (#209, thanks OzWookiee). An install cut short is repaired on the next launch, including deep Windows folders with long paths (#208). The game's own renderer details now go into game.log, to help with slow-speed reports (#218).
- **Android:** two crashes at start-up fixed: one while the screen was still being set up, one when the graphics chip refused to start (the processor now draws the game instead). The README explains where Android saves go and how to choose your own Saves Folder (#205).
- **Fast forward on the Switch really is faster** (#227). At the Switch's standard processor speed a DS game could not run ahead, so fast forward only reached normal speed and looked choppy. FullDex now raises the processor to 1785 MHz while fast forward is on and puts it back after: about 1.6 times as fast in Black, and smoother.
- **3DS games start faster the first time, most of all on phones.** The first start made the game's shaders by reading the whole dump (2 to 4 GB, minutes of black screen on a phone); it now reads only the few megabytes that hold them. X, Y, Ultra Sun and Ultra Moon also get their shaders ready during setup now, so they no longer stutter as each one is first needed.
- **Display > Picture: Sharp Pixels (recommended) or Blurred.** It was called Smooth Scaling, which sounded like an improvement; Blurred is what it does to text and menus. Your choice is kept.
- **3DS games fill a phone's wide screen by default.** Aspect Ratio starts at Fill screen: on a 20:9 phone the game fills the screen with more of the world at the sides (Ultra Sun and Ultra Moon's field too, which stayed 16:9). On 16:9 screens it looks as before; a saved choice is kept.
- **Ultra Sun and Ultra Moon: the opening movie and title screen show again.** They stayed black until a button was pressed, on every platform.
- **Omega Ruby and Alpha Sapphire: the speech box is whole in widescreen.** Its ends were stretched apart from its middle (a step at the left, the white past the frame at the right); it now keeps the 3DS's own width, centred.
- **3DS games on phones: the Menu button stays when the touch controls are off,** so the menu (and the setting to bring them back) can always be reached without a controller.
- **3DS games in fullscreen hide the mouse pointer** while you play with a controller; it comes back for a moment when the mouse moves.
- **A 3DS dump named .cci is renamed to .3ds** when FullDex finds it with the ROMs, so it shows up without renaming it by hand. A .cia renamed to .3ds now says it is a .cia, not just "not a 3DS cartridge dump".
- **The launcher's notes on 3DS files it can't list** (a .cia, an encrypted dump, the 3DS folder missing...) are now in all seven languages.
- **Emerald Imperium (1.3.1) in widescreen**, with its name and picture.
- **Monomyth's map edges in widescreen**: past the strip of the next map the game keeps, the wide picture showed a column of border trees. It now draws the next map there, as Emerald and FireRed already did.
- **Monomyth 1.2 in widescreen**, with Zoom and its name and picture. 1.2 moved its code, so it has a widescreen patch of its own; 1.0 and 1.1 keep theirs.
- **A GBA hack's xdelta patch made without file names is no longer listed as a DS hack that can't be played** (Inclement Emerald, beside its ROM). Its size says it is a GBA patch.
- **Updating works when FullDex is on another drive than its folders** (moved to an external drive): the new files are copied across instead of failing.
- **Every 3DS game shows in the library.** One whose dump isn't found says Add ROM over its cover, and choosing it says where the dump goes (all seven languages). Mac, iPhone/iPad and ARM Linux keep Coming Soon.
- **A card while a 3DS game is prepared for the first time** (#225, thanks OzWookiee): the game's name, the step it's on (unpacking, translating, building, shaders, finishing), a progress bar and the time so far.
- **A much bigger Guide for Black, HeartGold, SoulSilver and Platinum** (#220, #221, thanks OzWookiee): NEXT STEPS through the whole story, GYMS (the type to bring, the badge and TM), WHERE IS (HMs and key items), EVOLUTIONS, LEGENDARIES, POST-GAME and TIPS, plus HERE (the wild Pokémon of the place you're in), NEXT BOSS and STUCK? (the blockers people hit and what clears them). Long answers scroll with the wheel or a finger.
- **The pause menu, companion pages, Pokédex and Guide in all seven languages:** page titles, setting descriptions, the party summary, bag, battle info, stats, effectiveness, Pokédex facts, cheats, backups, achievements and type names. Japanese text wraps between characters.
- **Pokédex: a Pokémon's whole evolution family, and what's ahead for each Pokémon in the party** (#224, thanks OzWookiee). An entry's facts (egg groups, growth rate, gender share, hatch steps, EV yield, how and when it's found) are in every language.
- **Cheats: a code that needs a button held or pressed shows those buttons in a bright preview card** (#223, thanks OzWookiee).
- **Fast forward in even steps where the 3D runs at half speed** (#178): at 3x the gen 4 overworld no longer shows 1 and 2 frames on by turns.
- **Text stays sharp at an uneven scale** (#183): text boxes and menus keep whole pixels while the moving world keeps its even ones.
- **A GBA hack's own name and picture (Radical Red, Unbound, Monomyth...) only for that hack:** another FireRed-engine hack that fits Radical Red's widescreen patch keeps its own name and its widescreen.
- **Switch: HOME MENU ICONS shows INSTALLING... and its result** (#170); the row had kept saying INSTALL after the icons were made.
- **Game tiles: a long name keeps its size;** a built 3DS game's tag shortens first.
- **iPad: the game list stays still under your finger,** and the system keyboard no longer covers the list's own (thanks moomof, #219).
- **Game Options in the launcher** keeps its focus and opens the selected game's menu under the button (#191).
- **About > Credits:** OzWookiee, Saiborg23 and elripalda.

## FullDex 1.6 (16 November 2026)

- **Linux and Steam Deck at 120 Hz (docked) stay at 60 fps** (#173): the graphics driver now holds each picture for two refreshes; FullDex timed it itself from when the last picture was handed back, which on the Deck docked at 120 Hz came back late and cost a refresh, so the games ran at 40. The GBA games too, and the same at 180 and 240 Hz (three and four refreshes a picture).
- **ROM hacks that are trimmed (Renegade Platinum) are known as hacks again.** A smaller ROM was read whole, matched none of its game's releases and was then left "unknown", so it was listed, played and synced as its game, with its game's save (Platinum's for Renegade Platinum). It is now a hack with its own name and save, and Manage Saves checks a ROM first. A hack's save is also looked for in the saves folder (since the tidy folders), not beside the ROM.
- **The version on the About page:** FullDex 1.6, also in the log (the releases are numbered from now on).
- **FullDex Nav in the GBA games** (Ruby, Sapphire, Emerald, FireRed, LeafGreen and the hacks the Companion knows): the DS games' watch, opened with a click of the left stick (N on a keyboard) while you play, the game running behind it. Fly opens the Fly page (the towns, and Free Flight), Party, Open PC (your boxes), Map, Pokédex and Bag open the Companion's pages, Repel uses the strongest Repel in your Bag at once, Encounters counts wild battles (shown on the picture if you like, SELECT sets it to 0) and Reset resets the game (A twice). Before, the left stick opened the pause menu in the GBA games.
- **FullDex Nav on phones and with the touch controls** (DS and GBA games): the watch is smaller, its text bigger, and it sits on the right clear of A and R instead of in the middle (the Wheel style stays in the middle). The "A: Use B: Close" hint is left out there, as the apps are tapped. The GBA games get the same four Nav styles as the DS games (Display, Nav Style: Modern, Classic, Simple, Wheel).
- **Back from a page FullDex Nav opened goes back to the watch** (DS and GBA games): Party, Map, Pokédex and Bag (and Open PC and Fly in the GBA games). Before, Back went to the Companion's menu and then the pause menu. A page opened from it (a Pokémon in Party) still goes back to its page first.
- **Pokémon moved or swapped with the Hub are in the Pokédex** (#185): the game they arrive in now has them as seen and caught, as a trade in the game does (an evolution on the way too). Before, they were in the box or party but not in the Pokédex.
- **Cloud saves and the Hub with the tidy FOLDERS** (#186, #187, #188, #189, #190; PR #192 by OzWookiee): the Hub reads and syncs the save the game plays (it read the settings folder's, so Black and White's boxes, party and Pokédex looked out of date); the sync when a game starts and after a save finds the Hub's cloud settings again; a save that cannot be read is never replaced from the cloud; a failed sync says why, and an expired Google sign-in offers Sign In again; a crash when quitting during a sync.
- **Steam shortcuts** (PR #197 by OzWookiee): ADD TO STEAM in a game's menu (A on a game) and STEAM LAUNCHER in Settings, Shortcuts, with the box art; Steam must be closed; your other Steam shortcuts are kept (the file is backed up first). Without Steam the same item adds a desktop shortcut.
- **Widescreen for Generation 3 Evolved v1.0.22** (PR #184 by Saiborg23), as Radical Red and Unbound have it.
- **RecompLauncher** (PR #182 by elripalda): FullDex can be installed and updated from RecompLauncher.
- **NAV STYLE: OFF** (#181; DS and GBA games, Display): the left stick works as it did before FullDex Nav, the next screen layout or companion tab in the DS games and the pause menu in the GBA games. The watch still opens with its key (Tab in the DS games, N in the GBA games) or the NAV button on a phone.
- **A game started from a Steam or desktop shortcut ends with it** (#196; Windows, Linux, Steam Deck, Mac): QUIT goes back to Steam or the desktop, not to the game list. Starting FullDex itself still goes back to the list.
- **Repel from FullDex Nav in Black 2 and White 2**: the strongest Repel in your Bag is used (one taken from the Bag) and the Companion shows its steps, as in the other DS games. Before, Nav's Repel said "not in this game yet" there. The game counts the steps down as you walk and asks to use another when it runs out.
- **A 3DS dump opened with FullDex** (Open With, a double-click, a Steam shortcut with the file, Linux / Steam Deck and Windows) now opens the 3DS game: the list, with its code being made the first time, then Play. Before, the file was handed to the DS player, which showed green bars in a window called "Pokemon SoulSilver". That window is now called FullDex when no game is known. Fixed too: quitting FullDex after a 3DS game's code had been made (or while it was being made) ended with a crash on Linux.
- **A 3DS file with your ROMs that is not listed says why** (#155): an encrypted Omega Ruby or Alpha Sapphire dump (decrypt it first, with GodMode9 on your 3DS), a .cia (FullDex plays .3ds dumps of the cartridge), a .cci (rename it to .3ds), another 3DS game, or the download's 3ds folder missing beside FullDex. Before, an encrypted dump was listed and then could not be prepared, and the others were left out without a word.
- **Omega Ruby and Alpha Sapphire saves in Manage Saves and cloud saves** (Windows, Linux, Android, Switch): their `omegaruby.sav` and `alphasapphire.sav` (the copy of the game's save their program already keeps with the other games' saves) now have Manage Saves (Healthy, Restore A Backup, Export, Import) and sync with cloud saves, and follow a saves folder of your own. The launcher keeps the copy and the game's own save the same too, before a game starts and when it ends: whichever was written last wins, the one it replaces backed up first, and a backup is made each time the game starts. On the Switch the copy is in the game's folder's `saves` folder, where its program keeps it.
- **Zoom and look around in the DS games** (beta): on the overworld a click of the right stick (C on a keyboard) zooms out to 1.5x and 2x and back, the right stick (I, J, K, L) looks around, and walking brings the view back to you. Text, menus and battles come back close by themselves (AUTO ZOOM IN, under Display). In Black, White, Black 2 and White 2 more of the map is kept loaded above and below while it is on, so a zoomed-out view finds land. Everything else stays: high-resolution 3D, 60 fps, the one-screen layouts.
- **Zoom and look around in the GBA games** (Ruby, Sapphire, Emerald, FireRed, LeafGreen, Ultra Violet and Monomyth): the same controls, out to 1.5x and 2.2x, the world past the screen rebuilt from the game's own map (adapted from PokéDaisy). The HD filter, LCD effect and colour correction stay on while zoomed.
- **Fly from FullDex's menu in the DS games**: Fly on the Location page, Quick Actions and Extras lists the towns you can fly to and takes you there (HeartGold, SoulSilver, Platinum, Black, White, Black 2, White 2; adapted from PokéDaisy). It needs a Pokémon that knows Fly, as in the game.
- **A fuller Pokédex, read from your own game.** In the DS games (Companion, Pokédex, then A on a Pokémon) each entry now has its battle picture and shiny picture, where to find it (place, how and levels), catch rate, gender ratio, egg groups, hatch steps, height, weight, EV yield, what it takes 4x, 2x, half, a quarter or no damage from, its TMs and HMs, move tutor moves and egg moves, and the list can be shown by type. The GBA games get a Pokédex tile in the pause menu with the same pages (Ruby, Sapphire, Emerald, FireRed and LeafGreen in every language; stats and abilities in Radical Red and Unbound). ROM hacks show their own changes (Renegade Platinum's moves and tutors, Radical Red's abilities). Nothing from the games is bundled.
- **The pause menu is a grid of ten tiles** in the DS and GBA games: Resume, Save, Load, Fast Forward, Cheats, Pokédex, Companion, Achievements, Settings and Quit, in two rows of five. The Pokédex has a tile of its own (it was inside Companion), and Fast Forward is a tile again, with whether it is on in its corner.
- **Companion for the GBA games** (Ruby, Sapphire, Emerald, FireRed and LeafGreen, every language), as the DS games have it: Party (each Pokémon's stats, IVs, EVs, nature, ability and moves), Bag (every pocket), Location (where you are, the wild Pokémon there with how you find them and their levels, and in Ruby, Sapphire and Emerald the region's map with you on it), Battle Info (in a battle, the foe's types, ability, HP and stats, how hard each of your Pokémon's moves hits it, and what it takes extra or less damage from) and Guide (answers to common questions, each hidden until you choose it). Read from the game as it runs; nothing from the games is bundled.
- **Gameplay options for the GBA games** (Settings, Gameplay; adapted from PokéDaisy): Instant Text, Reusable TMs, Run Indoors, Wild Encounters (Normal, 75%, 50%, 25% or Off), Shiny Odds (up to 1 in 128; Pokémon already caught never change), and separate Battle, Text, Bike and Surf speeds without fast forward. Each is found in your own ROM by the code it changes, so every language works, and hacks that kept that code; a game only shows the ones it has. The game file is never changed.
- **Day and Night for the GBA games** (Display): outdoors follows your clock, a warm dawn, plain day, an orange dusk and a blue night. Only the colours as they are drawn change; text boxes, menus and battles keep their own.
- **Following Pokémon for the GBA games** (Display): your first Pokémon walks behind you, in the games Zoom and Look Around supports. Its walking sprites come from your own HeartGold or SoulSilver in the ROMs folder, read from the ROM each time and never saved; the very biggest Pokémon (Steelix, Wailord, the box legendaries and a few more) have no sprite there, so they don't follow. It appears after your first step and stays off while surfing or in a battle.
- **Use, give and take items from the GBA Companion** (Companion, BAG and PARTY): a Repel keeps wild Pokémon away; medicine, vitamins and PP items go to the Pokémon you choose, each greyed where the game would say "It won't have any effect"; any holdable item can be given (what it held goes back in the bag); in PARTY, a Pokémon's held item can be taken. Done by the game's own item code, so nothing is ever lost. Ruby, Sapphire, Emerald, FireRed and LeafGreen.
- **Teach TMs and HMs from the GBA Companion's BAG**: TEACH opens the game's own "Teach which POKéMON?" screen, with ABLE / NOT ABLE / LEARNED, forgetting a move and the game's rules for the TM, and goes back to the field when it closes. Emerald, FireRed and LeafGreen (Ruby and Sapphire's screen can only go back to their own Bag).
- **The foe's team in the GBA Companion's BATTLE INFO**: in a trainer battle, the trainer's whole team in order and how many are left. The Pokémon out and any already seen or hurt show by name with their level and HP (each with its own card beside it); the rest stay hidden as "? ? ?" until they come out. Ruby, Sapphire, Emerald, FireRed and LeafGreen.
- **Boxes in the GBA Companion** (Companion, BOXES): every PC box as it is now, each Pokémon with its full card (level and stats worked out as the game does when it leaves the box). Choose one to take it into your party or swap it with a party Pokémon; in PARTY, choose one to put it in the current box. Done the way the game's own PC does it, with its rules (not your last Pokémon that can fight, Mail removed first), on the field. Ruby, Sapphire, Emerald, FireRed and LeafGreen.
- **Fly from the Companion in the GBA games** (Companion, FLY): pick a town you've been to and the game plays its own Fly, cut-in and landing included. It asks what the move asks: a Pokémon in your party that knows Fly, the badge for it, and a place you could fly from. Ruby, Sapphire, Emerald, FireRed and LeafGreen (the English releases; each game's code is checked first, so a version it doesn't know just has no FLY).
- **Free Flight in the GBA games** (Companion, FLY, FREE FLIGHT): ride the game's own Fly bird over the map yourself, through trees, water and mountains and across into the next route or town. The D-pad steers, A held goes faster and B lands on the nearest place you can stand. Ported from PokéDaisy's Free Flight (its shadow, clouds and wind lines too). It asks what Fly asks: a Pokémon that knows Fly, its badge and a place you can fly from.
- **Fly On** (Settings, Gameplay): what Free Flight carries you on. The game's bird, your own Pokémon that knows Fly (its sprite from your HeartGold or SoulSilver, the player riding on its back), any Pokémon you like (picked from a list in Companion, FLY, FLY ON, with a preview of its sprite: every one up to Arceus that HeartGold has a sprite for, and without HeartGold every one up to Deoxys as the game's own party icon), Emerald's own Latias, Latios, Rayquaza, Lugia, Ho-Oh and Deoxys, or in FireRed and LeafGreen their own Articuno, Zapdos, Moltres, Lugia, Ho-Oh and Deoxys (from your HeartGold or SoulSilver where it has them; without those games, Emerald's own story sprites, or the game's own party icon, so they still face the way they fly), or PokéDaisy's air balloon, helicopter, zeppelin and plane.
- **Clouds over unexplored places** (Settings, Gameplay, on by default): while you fly, a bank of clouds covers every map you haven't stood on yet and clears as you reach it. FullDex notes the maps you walk through from now on, kept beside your save; for a save from before, the towns you have visited and the routes next to them count as seen.
- **GBA fast forward music plays each song in full** at its own speed and pitch (adapted from PokéDaisy): a hidden copy of the game records each song the first time you hear it, cut where the song loops, and fast forward plays that recording from where the song has got to. Recordings are kept between sessions (up to about 400 MB). Songs that end by themselves keep the old fast forward sound.
- **Battle buttons in other languages** (contributed by a1ex): a label wider than the English one (ATTAQUE, FUITE) is no longer split across the button.
- **Companion no longer costs frame rate.** Its frosted glass, which read the screen back and blurred it while the Companion's window or HUD was up, is off by default: the panels are dark glass instead. FROSTED GLASS on the Companion page turns it back on.
- **BATTLE BUTTONS: SUN AND MOON** for the DS games: FIGHT across the top in red, POKÉMON, BAG and RUN below it, in the later games' colours, with the D-pad and A working as well as touch.
- **Credits**: PokéDaisy is credited on the About page and at the bottom of the README; the in-game "Based on PokéDaisy" lines are gone.
- **Touch-only screens with a controller: Diamond, Pearl, Platinum, Black and White.** The right-stick touch cursor now comes on by itself for Poffin cooking, Underground digging, contest dressing up, Ball Capsule seals, the Musical's dressing up and the Trainer Card signature, as it already did in HeartGold and SoulSilver. It never did before: those screens were looked for but not watched.
- **Platinum, Diamond and Pearl: Poffin cooking with the pot large.** In the one-screen view the pot fills the height of the picture, the top screen beside it smaller (it was half size, side by side), and HYBRID shows the pot as the large screen (it was the small one).
- **Black and White: the Musical's dressing up with the touch screen large** in the one-screen view (it was half size beside the curtain), so the props are easier to drag.
- **Diamond, Pearl and Platinum: the contests' dressing up on one screen.** The touch screen large, with the theme along its top and the countdown heart large beside it, cut from the top screen (whose message box is empty while the clock runs).
- **Platinum, Diamond and Pearl: the Underground in the one-screen view.** The games put the world on the touch screen there and the radar's map on the top one; the one-screen view showed the map with the world drawn around it, so you could not see yourself. Now the world is shown widened across the view, as the overworld is, with the radar's map over its top left corner.
- **Credits**: CharizardMT (GreninjaMaster89) for the Black and White battle buttons, the HG-Engine Mega Evolution button and the HeartGold / SoulSilver layout fixes, meltingmagnetz for help with the Pokédex, and Jeezer for the tidy folders idea, on the About page.
- **FOLDERS OF YOUR OWN**: SAVE STATES FOLDER, CHEATS FOLDER and SETTINGS FOLDER (Settings, Game List), and SAVES FOLDER on Android too: point each at a folder of your own (a Syncthing or RetroArch one, say); what you have is copied there, nothing replaced. The folder picker on Windows, Android, Linux (zenity or kdialog) and macOS.
- **FOLDERS**: saves, save states, cheats and FullDex's own settings files each have a folder of their own (saves, states, cheats, settings), so the ROM folder keeps only the ROMs (on a phone, the rest in one FullDex folder inside it). New installs start that way; an update moves your files once, carefully (each copied and checked before the original is removed), and says so. A saves folder of your own is left as it is.
- **FULLDEX NAV: REPEL** (DS games: HeartGold, SoulSilver, Platinum, Black, White): uses one from your Bag, the strongest you have, as using it from the Bag would. Lit only when you have one.
- **iPhone and iPad: the game list turns with the device.** It stayed upright whichever way you held it; now it follows the device, landscape too (upside down as well on an iPad). Games are still sideways.
- **Linux and Steam Deck: Omega Ruby and Alpha Sapphire (3DS, beta)**, as on Windows: put your own dump (.3ds) with your ROMs, choose it once to prepare it (5 to 15 minutes), then play. In the x86_64 download (AppImage and tar.gz); on ARM Linux they stay as Coming Soon.
- **FULLDEX NAV, a quick menu on a watch** (DS games): L3 (the left stick pressed), N on the keyboard or NAV on the touch controls (beside L) opens it while you play. Fly, Party, Open PC, Encounters (how many wild Pokémon you have met, on its icon; kept beside your save, it can also show on the picture), Reset (A twice), Map, Pokédex and Bag, each a tap or a press away. NAV STYLE (Display) chooses MODERN, a watch with a graphite case and a glass face, CLASSIC, a red watch, SIMPLE, a plain glass card, or WHEEL, its apps alone in a ring that the stick points at. The left stick's press no longer cycles the companion's tabs.
- **ASPECT RATIO in the launcher's Display settings,** as well as in the game's own Display menu (one choice for both).
- **The companion window keeps clear of your Pokémon's HP in a battle.** While a battle is on, it ends half way down the screen, above your HP box, in every game; the rest of the time it is as tall as before.
- **BATTLE INFO says when a game's battles can't be read yet** (HeartGold, SoulSilver and the carts whose battles are not mapped), instead of "No Battle" in the middle of one.
- **Android: a second display keeps up with the game.** On dual-screen handhelds and phones with a second display (SECOND SCREEN under Display), the DS screen there is drawn straight to that display at the game's own frame rate (it fell to about 50 a second, unevenly), with sharp pixels instead of a blurred picture, and COMPANION there no longer makes the game stutter: it is drawn again only when what it shows changes, on dark glass unless FROSTED GLASS is on.
- **Android: a game on your home screen.** A game's menu has Add To Phone Home Screen: a shortcut with the game's picture that starts that game straight away (Android 8 and later; the phone asks where to put it).
- **Online play: the DS games can connect again** (#149). The console's Wi-Fi now reaches the internet (through melonDS's user-mode network), so a custom DNS set in the game's Nintendo Wi-Fi Connection settings (Wiimmfi, Pokemon Classic Network) works on Windows, Linux, Steam Deck, Mac, Android, iPhone and iPad. Not on the Switch yet.
- **HeartGold and SoulSilver: the Trainer Card shows its badges** beside the card in widescreen, as Platinum's does. Only the card was shown, so the badges needed a two-screen layout.
- **Fast forward stays on while you walk** (#156) in Black, White, Black 2, White 2 and the games' other languages: every direction pressed dropped it to normal speed for a quarter second. In the GBA games, fast forward switched on (Toggle, or the menu) also stays on whatever is pressed.
- **The game list shows Pokemon games only** (#152): other GBA ROMs in the folder (Wario Land 4) are left out.
- **Linux AppImage and Steam Deck: ROMs beside the AppImage are found** (#150), loose or in a roms folder next to it, as well as in ~/.local/share/pokemon-ds-wide/roms.
- **ROM hacks with another region's game code play** (#134, HeartGold Origins): a changed Japanese, Korean, German or Italian ROM was refused as "not validated"; it now plays as a hack with its own save.
- **4:3 screens: the launcher's pages fit** (#144, Retroid Pocket Nova): Launcher, Hub, ROMs and About kept their list column so narrow that the names overlapped. The ROMs page's details and the About page's QR codes now leave the buttons room.
- **iPhone: the game list keeps clear of the Dynamic Island and the home bar** (#153).
- **Widescreen for Emerald, FireRed and LeafGreen in French, German, Spanish and Italian, and Japanese Emerald** (#161). Before, only the English releases had it. (Japanese FireRed and LeafGreen are laid out too differently for now.)
- **A combined Pokédex in the Hub** (#165): every Pokémon caught or seen in any of your games' saves, in one Pokédex. The National Pokédex and each region (Kanto to Alola) with how many are caught and seen, and each Pokémon's icon: in colour if caught, dimmed if seen.
- **GBA, widescreen: the START menu sits at the right edge of the wide picture** (#131), in Emerald, FireRed and LeafGreen, and in FireRed and LeafGreen its help bar along the bottom reaches both edges. Before, they stayed at the GBA's own width in the middle.
- **Widescreen for popular GBA ROM hacks: Radical Red 4.1, Unbound 2.1.1.1, Emerald Legacy 1.1.4, Inclement Emerald 1.13 and Monomyth 1.1.** Each has a widescreen patch of its own, made for that release (Radical Red and Unbound from FireRed's, as they keep its code where it was; Emerald Legacy and Inclement Emerald built from their own published source; Monomyth's matched to its own build of Emerald's code, with its map layers kept clear of the speaker portraits). Put the hack's ROM, or its patch beside your ROM, in the ROMs folder as usual. The DS hacks tested (Renegade Platinum, Following Renegade Platinum, Sacred Gold, Heartfelt Gold, Volt White 2 Redux, Following White 2) already play in widescreen and at 60 fps like their games.
- **GBA ROM hacks that can't take their game's widescreen patch now play as they are** (#163): ones rebuilt from the decompilation, whose code is arranged differently, and ones using the space the patch is written into. Before, the patch was put on anyway and wrote over the hack: Emerald Legacy froze after the professor's introduction. Hacks that only changed parts the patch replaces still get widescreen, as before.
- **iPhone and iPad: a controller's B no longer opens Fulldex's menu, and one press on the D-pad moves a menu's cursor once** (#166). iOS also passed the controller's buttons on as keyboard keys (B as Escape, the D-pad as the arrow keys), so each press counted twice. Those keys are now ignored unless a keyboard is connected.
- **No more shimmering pixels on screens the DS picture does not divide into evenly** (#69), such as a 720-line phone or the Steam Deck. With SMOOTH SCALING off, the DS pixels used to come out in two sizes (3 and 4 lines on a 720-line screen), which shifted about as the camera moved. Now every pixel is the same size and only the seams between them are blended. With SMOOTH SCALING on, the game picture is now softened with widescreen off too (before, it stayed sharp).
- **Diamond, Pearl, Platinum, HeartGold and SoulSilver: a trainer battle's party Poke Balls no longer stretch** in widescreen (#159). They are moved out with their bar, as the HP boxes are, instead of being stretched with the background between the two sides.

- **Pokémon Omega Ruby and Alpha Sapphire join the list, in beta** (the 3DS Beta tab; their tiles say 3DS Beta), played by their own native programs from the player's own dump. **Windows:** a dump (.3ds) in the roms folder is listed; the first time it is chosen, its code is built from the dump once (5 to 15 minutes, the list showing how it goes, other games still playable), then it plays and quitting it returns to the list. The program comes in the download's 3ds folder; each game keeps its own folder and saves there. **Switch:** the folders the FullDex Builder makes are listed (one tile a game) and started from the list. **Android** (64-bit phones, with the Omega Ruby project's kit built into the app): a dump in the ROM folders is copied into FullDex the first time it is chosen, then plays on a screen of its own and returns to the list. The first Play copies the dump in (after checking there is room) and then starts it. The game's menu has Build For Best Speed (on the phone, about 25 minutes; Game Code Built once done, and the tile says 3DS · Built) and Use Game Code From PC (the FullDex Builder's). In the 3DS games the FullDex menu works by touch, the game's touch screen takes quick taps, the on-screen Start and Select reach the game, the game uses the screen round a phone's camera, and Display has Battle Button Size (80 to 160%, 120% on phones). Their COMING SOON tiles are gone.
- **Catching a Pokémon: the nickname question no longer covers it** (#62). Only the Yes and No buttons are shown, at the right above the message, in every aspect ratio. In widescreen the Pokémon just caught is no longer cut in half.
- **HG-Engine hacks (Heartfelt Gold and others): the Mega Evolution button has its place in the battle panel.** When a Pokémon can Mega Evolve, the move list is no longer replaced by the whole touch screen pasted over the battle: the button sits at the right end of the panel beside the four moves, in every aspect ratio. Right from the moves picks it, A turns Mega Evolution on or off (its symbol lights up as in the game), and left goes back to the moves; clicking or tapping it works too.
- **HeartGold and SoulSilver: the radio's words stay in view in widescreen.**
- **HeartGold and SoulSilver (and the hacks built on them, as Heartfelt Gold): the text boxes, the Running Shoes button and FIGHT sit straight.** In widescreen the overworld's text box, in every frame style, and the sign with the area's name no longer have bars of their frame's colour sticking out of them to the edges of the view. In the single-screen view the Running Shoes button beside the X menu has its shoes in its middle (they sat to the right), and FIGHT's Pokémon icon and label are in the middle of the button, not left of it and against its top edge. The X menu's panel no longer has a strip of the touch screen's grey background under it or a thicker edge on its right, its edge is the same all round, it sits in the middle of the view's height, and its MENU heading is in the middle of the panel.
- **Black, White, Black 2 and White 2: the battle's buttons look like part of the battle, not a piece of the touch screen.** With BATTLE BUTTONS at STRIP (now the default in all four games, on any screen shape), FIGHT, BAG, RUN and POKÉMON sit on the message box as rounded buttons like the moves, in the same two rows the moves take: FIGHT across the top, BAG, RUN and POKÉMON under it, each with the game's own label and colours (and they light up when pressed, as the game's do). In double and triple battles FIGHT shows your Pokémon's icons beside its label. The moves and the targets in double and triple battles keep their own shapes, without the touch screen's Poké Ball behind them, and back, SHIFT and the rotation buttons beside them are rounded too. The game's cursor stays on the button it is on, clicks and taps land on the button they look like they land on, and the rows of Poké Balls for each side's party sit under the HP boxes. The question about switching Pokémon has its answers on the message box the same way, the HP boxes no longer jump back to their old places while it is asked, and the view no longer goes black for a moment as the party or the Bag opens. CORNER and PANEL are still there.
- **Fast forward on Android is smooth, and faster.** Frames nobody sees no longer draw their 3D picture, the 3D thread keeps to the fast cores, and pictures reach the screen at an even pace. On a Pixel 9 Pro XL at 4x it went from about 2.2x with uneven pictures to 2.4x with even ones. The speed chosen is the most it will go: a phone runs as fast as it can keep smooth.
- **DS fast forward: the music plays at its normal tempo and pitch** on Windows, Linux and Android, by playing the game's own music on a second, silent copy of the console (adapted from PokéDaisy). Switch, Mac, iPhone and iPad keep the earlier way for now.
- **GBA games: the pause menu is the DS games' glass menu**, and **Save and Load have ten slots** with a picture of where each was saved, as in the DS games. A state saved before this update is Slot 1.
- **Windows: steadier frame times** (#17). The wait before each picture woke up late on the system timer, about one picture in five on a 240 Hz screen; it now uses a precise timer.
- **Android: WORLD ON GPU.** The widescreen world is drawn by the phone's graphics chip (OpenGL ES 3.2), with the processor as a fallback. On a Pixel 9 Pro XL this cut the power used at 60 FPS by about two thirds. The frame clock also follows the screen's own 60 Hz.
- **Touch controls: hide single buttons and choose how much they show.** In Touch Controls, HIDE takes the picked control off the screen (it stays in the editor, dim, so SHOW brings it back) and VISIBILITY sets them all to 100, 75, 50 or 25%. DS and GBA games; MENU always stays. Each control could already be resized on its own.
- **Android: the in-game menus scroll by touch** (#117), also when the swipe starts on a heading.
- **Moving Pokémon between games: trade evolutions keep the right Ability.** A Gen 4 Pokémon also keeps its personality value. (One already evolved this way can't be repaired, but the hub's backup of the save can be restored.)
- **Launcher: Continue starts the last game** when tapped or clicked (it opened the game's menu), and **Android's Play starts a game found in the app's own folder** instead of asking for a ROMs folder first.
- **GBA ROM hacks try widescreen** as their base game does.
- **Black 2 and White 2: tidier edges** on the title screen and the banner corners in widescreen.
- **New text translated** into Spanish, Italian, French, German, Japanese and Korean.

- **The Tiles carousel slides.** The covers move and grow smoothly to the next game with the arrows, a click or a swipe, and follow the finger or the mouse while it drags.
- **A ROM hack is shown by its own name** (Renegade Platinum, not Platinum) on the home screen.
- **The game list finds the controller again after a GBA game** on a computer.

- Choose Hold or Toggle for the fast-forward button in launcher settings and in-game playback settings, shared by DS and GBA. Toggle works with a keyboard or controller, and with the DS on-screen button; the GBA on-screen button stays a tap on, a tap off.

- **Android restores fullscreen after resume/unlock.** Reapply system-bar and layout state when focus returns, with a bounded retry after the unlock transition. Windowed/multi-window mode, open keyboards and the chosen cutout preference are preserved. Retroid Pocket 6 hardware confirmation is pending.

- **Layout choices have mini previews.** Sidebar, Grid Only and Tiles appear together in the preview panel, with the active choice outlined. Tap a miniature to select it; phones show their two supported grid layouts.

- **Grid Only launcher layout** hides Continue Playing and uses its space for more same-sized game cards. Sidebar and Tiles remain available.
- **Launcher swipes coast gently and the mouse wheel scrolls the grid smoothly**, including fractional trackpad movement. A new press, controller navigation or an open menu stops coasting.
- **Click the left stick to cycle visible companion tabs.** Existing custom button bindings take priority. Battle automatically opens its tab once when combat begins, allowing manual tab changes during the battle.

- **The launcher grid shows partially visible rows.** Games fill the available grid area and scroll through its edges instead of disappearing until their whole card fits. Headers and bottom controls stay clear.

- **Fixed aspect ratios keep world geometry aligned on ultrawide screens** (#139). The 3D world, 2D overlays and coverage checks use the same selected view width instead of stretching the world beneath the side bars.

- **Fast-forward sound stays close to the picture** (#123), in the DS and the GBA games. The music keeps its own speed and pitch, and what is heard is never more than about two seconds behind the game (it could fall half a minute behind). Letting go of fast forward goes straight back to the live sound.

- **ROM imports preserve different games sharing a filename.** An incoming ROM cannot overwrite a different existing ROM. Failed GBA imports also cannot launch the old same-named file, and read failures no longer count as identical file contents.

- **Wi-Fi firmware settings survive failed replacements.** The previous settings file is retained when a write cannot be installed; Switch keeps a rollback copy, and puts it back or clears it at the next start or save if a save was cut short. Oversized or incomplete firmware files are rejected with bounded memory use before starting a DS game.

- **Android document-provider folders can import DS and GBA ROMs** (#124). Declining broad file access no longer cancels the folder picker. Unsupported filesystem providers use bounded background imports with clear success/failure messages; source saves are never imported or overwritten. Existing save locations are pinned before changing ROM folders.

- **Android frontends can open a DS ROM directly** (#98). Granted document links are imported safely when no ordinary file path is available; failed imports keep the previous file. An active game is never replaced by a new request.
- **Direct DS launches keep save checks and the existing save folder**, including files outside the selected ROM library.

- **Optional battle timing logs** record game-frame rate, active speed and generated interpolation frames to help distinguish speed changes from uneven animation.

- **Steam Deck game shortcuts target the selected ROM**, including hacks and multiple games sharing a code. Names and icons are kept separate, and filenames with spaces or special characters are escaped.
- **New Steam Deck setups use Start for pause**, for DS and GBA. Existing saved button choices are kept. Confirmation menus also recover safely from an invalid selection.

- **Phone confirmation dialogs are easier to read and tap.** Quit and other confirmation cards use larger text and buttons sized for touch in both orientations.

- **Very wide GBA screens keep full-screen backgrounds while hiding repeated windows** (#131).
  The level-up window no longer repeats at the opposite edge, and a background that reaches
  an edge can still fill that side of the wide view. The START-menu/help-bar width is unchanged.

- **FAST FORWARD stays as you left it** (#136). The DS and GBA pause-menu choice is remembered
  across launches and shared when changing between DS and GBA games. Held shortcuts and the
  GBA on-screen fast-forward button remain temporary.

- **Choose LCD effects before launching a game.** Launcher Display settings now include DS Screen Filter (Off, Scanlines, LCD Grid) and GBA LCD Effect, with choices shared with the in-game menus.

- **Custom-sized screenshots keep clean overlays.** Window-sized text and menus are omitted when their dimensions differ from the requested export, avoiding scrambled rows.

- **Launcher pages refresh when scrolled.** Cached page images now follow detail, list and release-note scroll positions.

- **Portrait About pages scroll inside their panel.** Support codes and long credits stay above the navigation bar, and hidden links cannot be tapped.

- **Closing the Windows launcher exits cleanly.** Its music-status worker is stopped before the application finishes, including when media controls are unavailable.

- **Launcher dialog arrows act once with overlapping inputs.** Controller remappings keep their first direction press, and navigating a dialog no longer moves the game list behind it.

- **Import game pictures on Linux and Steam Deck.** Change Picture now has a folder browser for PNG and JPEG files. Pictures for games with the same filename are kept separately.

- **Unreadable ROM and snapshot files stop cleanly when a file seek fails.** Invalid file lengths are rejected before allocating memory.

- **Modified regional DS games can use the ROM-hack launch path.** A recognised hack is no longer rejected for differing from its clean regional release; it uses normal emulation and keeps its separate save.

- **Portrait ROMs page keeps controller actions in view.** Lower buttons scroll into reach, and the entire last button can be reached by touch scrolling.

- **DS fullscreen shows the mouse or trackpad pointer while it is used.** The pointer stays visible during clicks and drags, then hides after a short idle period.

- **Launcher: overlapping keyboard and controller presses act once.** A Steam Input press arriving through both paths no longer selects twice or skips a menu level.

- **GBA menus accept mouse and trackpad clicks.** Click the pause menu and game list without enabling on-screen touch controls.

- **Choose a shared ROM folder from the launcher.** The ROMs page lets PC and Android players use an existing library without moving their saves.
- **iOS: SideStore can register the app name.** Both app names now use Pokemon Fulldex without an accented letter.
- **Pause menu on touch screens: swipe settings rows to scroll.** Swiping no longer changes the setting under your finger; tapping still selects it.
- **DS cheats can be named after a ROM.** A ROM-specific cheat file takes priority over the game-code files, and each ROM hack keeps its own enabled cheats.
- **A player's own clean game is not taken for a hack.** A copy whose program and files are a clean release's keeps the game's save and features, even where the dump differs from the listed one outside the game itself (the secure area, the padding at the end).

- **Expanded DS ROM hacks get their own saves.** A ROM larger than its clean release is recognised as modified even if its code fingerprint, or an older cached result, says clean.
- **GBA ultrawide screens: small text backgrounds no longer wrap across the picture.** The level-up window is kept from repeating at the opposite edge.
- **DS ROM hacks keep their own map memory and wild encounters.** Original-game memory modifications are no longer attached to recognised hacks.

- **Switch: always close the network before handing a game back to the loader.** The launcher
  no longer relies only on registering a shutdown callback, which the Switch runtime can refuse
  when its callback table fills up. This targets the black screen after selecting a game.

- **ROM checks use less memory before starting a DS game.** File tables and fingerprint regions
  are read in blocks. If the background check cannot start, the launcher logs the failure instead
  of closing. Switch logs now show the launch stages to help investigate black-screen reports.

- **RetroAchievements: a wrong clock is named when logging in fails.** A device whose date is
  wrong (a Switch set years ahead, often) cannot check the server's certificate, and the settings
  only said LOGIN FAILED. They now say CHECK THE CLOCK, and the message asks whether the date and
  time are right.
- **Launcher: a save named after the ROM is found.** A save brought from another emulator or a flashcart
  (`Pokemon - Edicion Negra 2.sav` beside `Pokemon - Edicion Negra 2.nds`) is used when the game's own save
  (`black2-es.sav`) is not there. Another game's save name is never borrowed.
- **SoulSilver: the wild Pokémon's slide to the right of a wide battle follows the game's frames.** It was
  timed by how many pictures were drawn, so the display rate, skipped frames or screenshots changed
  when (and whether) it happened.
- **SoulSilver and HeartGold battles: no more flash of the touch screen in the middle of a battle.** A wild
  Pokemon breaking out of a Poke Ball, an enemy's Vine Whip, or your own Pokemon being sent out after a
  switch briefly ran code of the Bag and party screens, and the view jumped to the 4:3 touch-screen
  picture (a Poke Ball background) for about ten frames. The Bag and party layout now waits for the
  Bag or party itself.
- **HeartGold and SoulSilver: Fly no longer flashes both screens at 4:3 when you land.** For about
  half a second after the flight the two screens were joined at 4:3 (the overworld above the start
  menu) before the wide view came back; the world now stays up instead.
- **SoulSilver and HeartGold: an evolution from a Rare Candy in the Bag fills the wide view.** Its
  sides carry on the scene's colours instead of black bars (only a battle had its edges continued),
  and its text box reaches across the view instead of stopping at 4:3.
- **SoulSilver/HeartGold: the Poke Mart's item panel no longer shows a sliver of the map above it.** The
  description strip taken from the top screen started a row too high.
- **GBA games: the pause menu works like the DS games'.** On the Switch, + is the GBA's START and
  + and - together open the pause menu (START BUTTON in CONTROLS swaps them); a lone + or - reaches
  the game a moment later, so the pair is never taken for one of them. The menu has the DS games'
  DISPLAY, SOUND and CONTROLS pages and CHEATS, and the settings the DS games share (ASPECT RATIO,
  smooth scaling, VOLUME in tens, FAST FORWARD SOUND, FPS COUNTER, BORDERLESS FULLSCREEN) are the
  same setting in both.
- **GBA games: fast forward like the DS games'.** The music carries on at its normal speed while
  the game runs ahead (FAST FORWARD SOUND off: silent), and a quick tap of a direction moves a menu
  cursor once (#73).
- **GBA games: new display options.** HD FILTER redraws the pixel art with smooth edges (xBRZ by
  Zenju, GPLv3), LCD EFFECT adds a faint grid like a GBA's screen, and COLOUR CORRECTION shows the
  colours as a GBA's screen did. SCALING keeps SHARP, SMOOTH and PIXEL PERFECT (whole-number zooms
  only), now explained, and ASPECT RATIO (AUTO, 16:9, 16:10, 3:2, 4:3) replaces WIDESCREEN.
- **Switch: the GBA games' sound is no longer crackly or sped up.** They asked the Switch for
  512-sample sound buffers, which ran dry between them: it played about 41,000 samples a second
  instead of 48,000, so sound piled up and was thrown away. Now 2048, as big as the DS games' and more.
- **LOAD STATE: a damaged state is refused, not half-loaded.** A state that fails partway
  (corrupt or from another version) used to report "STATE LOADED" over a half-restored
  console. It now says so, keeps your save as it was, and restarts the game on it.
  (Follow-up to #34.)
- **Settings file with Windows line endings** (edited in Notepad, or copied from Windows) is read
  properly: before, every on/off and view setting in it was ignored and the next save overwrote them.
- **Setup program: an incomplete or wrong ROM gets a clear message** instead of a Python error, and `--rom` with a missing file or value stops with a usage line.
- **Steadier frame times on screens that are not 60 Hz** (such as 144 Hz): each picture is now
  handed over at its even time, instead of after the next frame's drawing, which took a
  different time from one frame to the next. Measured on SoulSilver in the overworld at
  144 Hz: the spread of the time between pictures fell from 0.6 ms to 0.03 ms.
- **Keyboard: the key that closes the pause menu no longer reaches the game.** Choosing RESUME
  with the A key (or backing out with B, or START's Enter) passed that key on to the game for
  as long as it was held, as a controller's buttons already did not.
- **Game list: importing a save no longer destroys the one already there.** A dropped `.sav`
  with the name of an existing save now keeps the old one as `<name>.sav.before-import.bak`;
  `file://` paths with `%20` and the like import, and `--rom x.gba` is imported once, not twice.
- **Hybrid layout: a click on the small top-screen inset no longer touches the game.** With the
  touch screen large and the top screen drawn over its corner (4:3 windows), clicking the inset
  tapped the touch screen hidden under it.
- **A save that cannot be read is no longer started over.** If the save file is there but unreadable
  (wrong permissions, a failing drive), the game now stops with a message instead of starting a
  new game and writing over it at the first in-game save.
- **Pause menu: the mouse can click its rows** (PC), as a finger taps them on a touch screen;
  clicking beside the box closes it.
- **Forgetting a move (TM, level-up): the new move and the Cancel button show** on the
  widescreen summary. They were cut off below the moves list.

- **HeartGold and SoulSilver: the Apricorn Box, Pal Pad and Berry Pots screens are whole again.**
  Opened from the Bag, they were shown as a cropped start-menu panel (the Apricorn Box's message
  cut off and its CLOSE button missing, the Pal Pad's menu and the pots' row cut at the edge);
  they now show the touch screen like the other bottom-screen applications.
- **HeartGold and SoulSilver: the Vs. Recorder is whole.** Used from the Bag's Key Items, its
  "TOUCH HERE!" title and its menu (Battle Videos, Frontier Record) were shown as a cropped
  start-menu panel beside a green top screen; they now show the touch screen like the other
  bottom-screen applications.
- **Widescreen overworld: the door wipe covers the whole view.** Coming out of a building the world's 4:3 middle showed at once while only the sides were wiped open; now the black rows of the wipe cross the full width.
- **SoulSilver and HeartGold: the Running Shoes button beside the X menu has a right edge.** The game
  draws the button past the edge of its screen, so the copy was cut off flat; its outline is now
  closed on the right as on the left.
- **Cheats page: the details strip fits on small screens.** At 800x480 (Android handhelds) or
  smaller the cheat list was as tall as the screen, so a cheat's full name and the database's
  note under it were cut off the bottom. The list now leaves room for the strip.
- **HeartGold and SoulSilver: Fly's sky band fills the whole width.** The sky behind the player
  during the fly-away and landing stopped at the screen's right edge on a wide view, with the
  world showing beside it (its outermost column belongs to the world); it now goes on to both edges.
- **Graphics-chip 3D at DS resolution (`--wide-gpu`, the Switch default): shapes and textures
  sit on the same pixels as the software renderer's** (signs keep their top row, floors no
  longer shift by a pixel).

- **Pokémon summary view: the backing panel's corners are rounded in the window too.** The
  graphics-card drawing filled the panel square over its rounded outline, so the corners showed
  the panel's colour outside the curve; the headless pictures were right.
- **Smooth scaling: the Summary screen's lower half no longer loses its EXP bar** (and other
  trimmed rims): the filtered compose now honours the same rim and corner-sprite trimming as the
  sharp one and the GPU path.
- **Black 2 and White 2: battle questions keep their buttons** until you answer ("Will you
  switch your Pokémon?", "Use next Pokémon?"), in every language. The question stays full size
  with the battle, and both answers sit at the end of the message bar (Black and White too).
  (Thanks to ahrhamza, PR #35, and IamCarron, PR #70, for the other languages' addresses.)
- **Black, White, Black 2 and White 2: the Bag shows both screens side by side** once an
  item is chosen, as on the DS, so its messages are never covered and a TM's type, power,
  accuracy and PP are all visible. (Thanks to ahrhamza, PR #35.)
- **Fast forward: a quick tap moves a menu cursor once** (#73). The games repeat a held
  direction after a few frames, so at 4x a tap moved it two or three places. A direction's
  first quarter second now runs at normal speed; held longer, fast forward carries on.
- **Switch: saves in a saves folder** beside the program; existing saves (and their save
  states) move there the first time, none replaced. Only Fulldex's own folders: another app
  that keeps saves beside its ROMs is left alone. Older versions do not look there.
  (Thanks to nicolvus, PR #51.)
- **Spanish Black, Black 2 and White 2 fully supported**, like Spanish White: any copy of the
  game works, not only the exact dump the beta profiles were made from. (Thanks to IamCarron, PR #71.)

- Diamond and Pearl in more languages (experimental, like English Diamond/Pearl): Diamond in German
  and Italian, Pearl in French, Spanish, German and Korean. Each has its own save (pearl-fr.sav,
  diamond-de.sav, ...). Japanese Diamond and Pearl are not supported yet.
- Cheats for the GBA games: CHEATS in their pause menu, 15 built in for Emerald, FireRed, LeafGreen and Ultra Violet (walk through walls, max money, Rare Candies, Master Balls, shiny encounters, always catch, infinite HP and PP, double EXP and more), all off until turned on; achievements pause while any is on, as for the DS games (`frontend/gba_cheats.h`).

- Cheats built in for every DS game: 15 popular codes (walk through walls, max money, Rare Candies, Master Balls, shiny encounters, always catch, infinite HP and PP, double EXP and more) in a POPULAR CHEATS folder under CHEATS, for US, European, Spanish, German, French and Italian versions. All are off until turned on. From DeadSkullzJr's database via libretro-database (`tools/cheats/make_builtin_cheats.py`).

- Windows: allow repeated saves of a custom touch layout while preserving the previous layout if replacement fails.

- Add French, German, Japanese and Korean to the launcher and Fulldex menus, with automatic language detection, embedded fonts and translated controller/touch labels. Embedded GBA menus follow the selected language.

- Complete Italian translations for newer menu pages, translate Spanish/Italian option values inside their arrows, and fit pause menus to narrow displays. Update regional ROM guidance. Adapted from AlessioGiacobbe’s PR #9.

- Fix Platinum introduction controls so A can advance the dialogue shown before the Poke Ball touch prompt.

- Expand the regional beta to 42 supplied ROM versions across French, German, Italian, Spanish, Japanese and Korean. Japanese casino screens use the generic two-screen fallback. Korean Platinum has passed startup and menu checks; broader battle and single-screen testing continues.

- Add locally tested regional beta profiles with exact-version checks; unsupported dumps are rejected before loading a save.

- iPhone and iPad: wait for the active app scene before opening the game list, and keep rendering aligned when the available display changes.

- iPhone and iPad: adopt the modern app lifecycle to fix launch failures on iOS 27, and size the game window to the available display when folding, unfolding or resizing.

- Companion text keeps readable Latin letters when the game uses accents, rather than leaving gaps in names and descriptions.

- Battle reference pages account for selected ability/item immunities and show party move-coverage comparisons. Variable-type and special-damage moves are marked for separate checks. These are static matchups, not damage or safe-switch predictions.

- On-screen game buttons no longer cover native pause menus or intercept taps on their top rows. Game controls return when the menu closes.

- Browse regular encounter tables from Location or a searched place, including time/season and conditional tables where mapped. These are reference lists; scripted events and slot probabilities are not included.

- Location pages now open the reference map without enabling a permanent companion window. Supported games show mapped place names and a player-block or area/exit marker where verified data is available.
- Correct live Gen4 map IDs so the displayed coordinates and map refer to the same location.

- Search companion reference data for Pokémon, items, moves, places and trainer teams. Names, move values and trainer teams come from the loaded game; results can include spoilers. Search supports typing or selecting letters with a controller.
- Expand authored, reveal-on-request guide hints to 37 per HGSS version, 23 for Platinum and 12 for Black, including field-move locations and common story obstacles.

- Correct Platinum battle-scene detection and reject empty battlers. Correct Black's Pokédex ability fields, including hidden abilities; companion Pokédex pages also show base stats and abilities.

- The companion Position tab can show a full reference region map read from supported DS games. Showing it is explicit because it includes places not yet visited; unlock progress is not applied. Black also shows mapped place names.

- Bag entries now open descriptions read from the supported game's own text, with current bag quantities and party holders. Item use stays in the game.

- Companion Pokédex and guide navigation now opens each new entry at the top, so a previous entry's text page cannot hide its introduction.

- Evolution conditions are also shown in the optional companion Pokédex, using the same game data as the pause menu.

- The optional companion display now browses bag pockets, shows stack and item totals, and identifies empty pockets. Use the bottom arrows to change pockets and the text paging control for longer lists.

- Touching party rows, dated save slots and other rows with informational values opens them correctly, matching keyboard/controller selection.

- Optional Features in the launcher and pause menu lets you enable live companion updates, quick-action shortcuts, save-state thumbnails, recent-play history, second-screen artwork and GBA mirroring individually. These extras start off; existing display choices and save protections are retained.
- Save-state previews are hidden when they are older than the state, so turning thumbnails off cannot leave a misleading old picture.

- Add read-only companion party summaries, bag pockets and Pokédex progress/details for verified English DS profiles. Names and reference data are read from the player's own ROM; other revisions show an unsupported notice.

- Android DS games: optional second-display touchscreen, with merged gameplay or separate DS top/bottom screens. The normal layout is retained when no second display is available. Hardware validation is pending.

- TYPE MATCHUPS in the DS pause menu shows attack effectiveness against one or two manually selected types, adapted from PokeDaisy. It uses the original Gen 3-5 chart; abilities, items and move-specific exceptions are not included.

- Android launcher defaults to landscape with rotation locked, follows device orientation with auto-rotate enabled, and uses larger settings text in both orientations with wrapped values.

- Android DS/GBA FPS counters sit inward from screen edges to avoid rounded corners and camera cutouts.

- Combine French/Spanish regional profiles and Italian HeartGold, with separate save names for each language. The interface has one AUTO/English/Spanish/Italian language setting; translated pause menus expand to fit their labels. Integrated from PRs #41, #18 and #9.

- Android touch controls can be moved and resized in a paused layout editor, with save, cancel and reset. Layouts are stored separately for DS/GBA and each screen orientation.

- **LANGUAGE in the settings (DISPLAY): English or Spanish** for the game list, the settings page and the pause menu; Spanish's accented letters drawn in the menus' font.
- Android: build both native libraries for 16 KB page-size compatibility, restore launcher textures after graphics-surface resets, fall back to software drawing if the graphics driver fails, and record early native loading in startup.log.

- Mac: DESKTOP SHORTCUTS creates a game app on the desktop and in Applications, with its own picture. Adapted from HSolis95's PR #1; the existing Fulldex app and save folders are retained.

- Fix the iPhone and iPad launcher build so the hotfix can be packaged for iOS.

- Keep the established Windows renderer and frame clock by default. The recovered Direct3D 11 display-pacing path measured about 53 FPS on a 240 Hz display where the earlier path sustained about 60 FPS; it remains available with SSR_DISPLAY_PACING=1 for further testing.

- Cheat search covers names, folders and descriptions, with keyboard, touch and controller entry. Open a cheat for its full scrollable details and an explicit enabled switch; left/right still toggles it from the list. DATABASE INFO explains what was loaded.
- DS SAVE BACKUPS in the pause menu lists dated backups. Restoring requires confirmation, keeps the previous save, and restarts the game. Loading a quick state now explains how a later in-game save can replace newer progress.
- Updates compare the binary build ID in SHA256SUMS.txt, removing the 12-hour blind spot. Packages write matching build metadata, and the update popup identifies the current and available builds.

- Use the ARM64 Linux download when updating an ARM64 build, and remove obsolete Switch updater thread cleanup.

- Restore the later Windows/Linux display-pacing fix (#17), GBA RetroAchievements (#6) and ARM64 Linux packaging (#19) from their separate working copy.
- Check for updates when the launcher opens, offer INSTALL or LATER, verify downloads against SHA256SUMS.txt and retain the previous program. Mac and iOS offer the download page.

- Restore the familiar centred game grid, pixel font and picture selection frame while the new launcher design is unfinished.

- **A move with a gap in its name can be chosen with the D-pad** (SoulSilver and the other
  DS games): Rock Polish and the like were skipped because the space between the words sat on
  the one pixel the menu checked. Touch was already fine (#38).
- **Switch: HOME Menu titles spell Pokémon** with the accent, as the other Pokémon games on
  the Switch do. Choose HOME MENU ICONS again to update an icon that is already there (#8).
- **The in-game clock catches up after the phone sleeps** (Android, iOS): SoulSilver's
  Pokégear stayed hours behind overnight with the app still open; force-closing was the only
  fix. Waking the app now sets the DS clock from the phone again, as a launch already does (#36).
- **LOAD STATE no longer replaces your in-game save** with the older one inside the save state:
  loading a state from hours ago, then quitting, could put the game back there (#33). It still
  takes you back to where the state was made.
- **Backups of your saves:** the last 8 versions of each, in a `backups` folder beside your
  saves, made as a game starts and every half hour of play.
- **The sparkles on the water no longer strobe** (Black and White, with 60 FPS on): every other
  frame showed them as broken crescents; they now twinkle as the game draws them (#7).
- **No more white lines across the widescreen view in the snow** (HeartGold and SoulSilver, Mt.
  Silver): a snowflake at the edge of the DS screen was drawn out to the edge of the view (#10).
  The snow now falls in the sides of the wide view as well, as it does in Platinum and Black,
  and rain and sand do the same.
- **No dark dot on the Fight button** (Platinum, SoulSilver and HeartGold): one pixel that was not the button's flat colour was stretched across it, and showed just left of the icon.
- **Moves that cross the battle stay in one piece** (Platinum, SoulSilver and HeartGold): Flamethrower and the other moves that run from one Pokémon to the other are lengthened evenly, so the stream still reaches and is not cut across the middle.
- **GBA games on a Mac, iPhone and iPad.** Emerald, FireRed, LeafGreen and Ultra Violet show in the game list with the DS games. Put the ROMs in the same `roms` folder. On an iPhone or iPad, a ROM opened from the Files app is taken in as well, and the on-screen buttons are there while you play (#25).
- **Cheats are listed in their folders.** A cheat database no longer puts every code in one long list with the folder's name cut off the front, which made the rows unreadable. CHEATS opens the folders; a folder shows how many of its codes are on. ON NOW lists the ones that are on. The list is wider, so a code's own name fits (#32).
- **Save state and load state can be given their own key or button.** In KEYS AND BUTTONS, on the game list and in the pause menu, next to fast forward and swapping the screens. On the keyboard they start as F5 and F8. On a controller they start unset, until you choose a button.
- **Fast forward no longer rushes the music.** While it is held the game still runs ahead; the music keeps its normal speed, and lines up with the game again when you let go. A battle's music starts when the battle does, still at normal speed.
- Switch Android gameplay explicitly to landscape for DS and GBA, restoring portrait on return to the launcher.
- **iPhone and iPad: the game list is upright, and a game turns the screen sideways.** The same on a phone or a tablet. The list was sideways on both, so an iPad never used the taller layout.

- Report cartridge save failures on screen, log successful save writes, and flush Linux save data and directory changes to storage. Steam Deck rollback investigation remains open.
- Keep the SoulSilver overworld through a door or Dark Cave fade instead of sticking on the X menu / touch screen (#5).
- Show black at once when a Switch ROM starts, instead of the uninitialised white swapchain (#20).
- **Dark caves no longer go completely black** (HeartGold and SoulSilver, Dark Cave before you
  have Flash) with the world drawn by the graphics chip (PC, Switch): the circle of light around
  you shows again. The white flash of a cave's entrance fills the whole widescreen view instead of
  showing black bars at the sides for a second.
- **A move's power, accuracy and description show on the summary's moves page** (HeartGold and
  SoulSilver): choosing a move adds them beside the stats and the list. On a wide view the four
  panels shrink into one row; on a narrow view they sit in two rows (#11).
- **HeartGold and SoulSilver: the Pokédex's cover no longer shows twice** while it slides open or
  shut (#12). In the wide view the closed cover fills the screen, its buttons bar runs edge to
  edge, and it slides across the whole screen from the right edge to the left as it opens.
  On a touch screen, swipe the closed cover to the left to open it, and swipe the list to the
  right to close it.
- **Platinum: the Pokédex list sits beside SEARCH, SWITCH and CHECK**, without the Poké Ball that
  a click was turning. B QUIT sits in the header above those buttons. On a controller the face
  buttons that press them are named on each button, as that pad prints them (Xbox, PlayStation
  or Nintendo), and only while a controller is in use. On a phone they stay hidden until a pad
  is used, so the on-screen buttons are not covered.
- **Black, White, Black 2 and White 2: the Pokédex opens on its red Poké Ball cover.** In the
  wide view the ball is scaled so the red that met the DS's left and right edges meets the
  edges of the screen, instead of a small grey screen and the ball stacked or side by side.
- **Android: the on-screen SELECT and START are at the top, beside MENU**, so they no longer
  cover the game's buttons along the bottom of the screen.
- **Windows: a game started from the game list takes the keyboard and controller at once**; until
  its window was clicked, they did nothing.

- Android launcher opens in portrait, with bounded rendering resolution and remembered console tab.
- Check ROM banner and artwork bounds, skip repeated ROM paths and reduce background scanning.
- Back up existing saves before launching and report missing ROMs or unwritable save folders.
- Write launcher settings through a temporary file and fail Android builds on Java errors.
- Check official GitHub releases from Settings > Help and offer the Android APK download.


- **Pokémon Diamond and Pearl (experimental):** in the game list, with Platinum's one-screen
  layouts: their functions found from Platinum's (`tools/port_family.py`), in English and
  Diamond in Spanish. Not yet played through.
- **Spanish versions:** Pokémon White (Edición Blanca), Platinum (Platino), SoulSilver (Plata
  SoulSilver) and HeartGold (Oro HeartGold) in Spanish play with the one-screen view, as the
  English ones do. Another language's tables can be made the same way, from that language's
  ROM and the English one (`tools/port_version.py`).
- French revision 0 ROMs of Black, White, Black 2, White 2, SoulSilver, HeartGold
  and Platinum, with separate French saves and regional widescreen map profiles.
- Platinum: controller answers work with the French introduction's OUI/NON buttons.
- **A new address: github.com/mamesj/fulldex** (the old pokemon-ds-widescreen address
  still leads there). The bug report link, the PC download's `README.txt` and the Linux
  AppImage's updates use it.
- **The README:** a new trailer (the new name, the GBA games, RetroAchievements, cheats and the
  game list's look), and pictures of the GBA games: Emerald's Rayquaza, Pacifidlog and
  Sootopolis, FireRed's Mewtwo and Snorlax, LeafGreen's Articuno and Lavender Town.
- **The GBA games take the DS games' settings:** SMOOTH SCALING, FPS COUNTER, VOLUME and BUTTONS
  are copied to them each time one starts, so they look and sound the same. With SMOOTH SCALING
  off, the GBA's own SCALING stays SHARP (fills the screen) or WHOLE PIXELS (the crispest, with a
  border; its WIDESCREEN 18:9 fills the width of a 720p screen with it).
- **RetroAchievements: an ACHIEVEMENTS list** in the pause menu (RETROACHIEVEMENTS > ACHIEVEMENTS,
  once a game's set is loaded): every achievement with its points or DONE, unlocked ones first;
  the chosen one's description, points and progress so far under the box. A on one opens its
  details: the whole title and description, points, when you unlocked it (or progress so far) and
  the share of players who have it.
- **RetroAchievements from the game list too** (PC, Android, Mac, iPhone and iPad): SETTINGS >
  RETROACHIEVEMENTS turns it on and LOGS IN (or out) before you start a game; the games use the
  same account. The pause menu's RETROACHIEVEMENTS is still there.
- **The game list's own look: GAME LIST on its settings page.** COLOUR changes its lines, the frame
  round the chosen game and the tabs (red, blue, green, purple, gold, pink or teal), and the pause
  menu's colours in the games too (BLUE is the pause menu as it was). BACKGROUND:
  YOUR PICTURE shows a picture of yours behind the games, darkened so the names stay readable: name
  it `background.jpg` or `background.png` and put it beside your `saves` folder (on the Switch, in
  `/switch/pokemon-ds-wide/` with the saves). Best at 1920 x 1080; any size fills the screen.
- **The game list's title reads POKÉMON FULLDEX**, with its É.
- **A new name: Pokémon Fulldex**, now that it plays GBA games as well as DS ones. The app, the
  Switch's Homebrew Menu, the phone icons and the PC's window all show it; on Windows the program
  is `Pokemon Fulldex.exe` (DESKTOP SHORTCUTS: CREATE again for shortcuts to it). Nothing moves:
  the ROMs, saves, settings and the downloads' file names are where and what they were.
- **SOUND, with VOLUME**, a page of its own in the pause menu and on the game list's settings
  page: a slider from OFF, then 10% to 100% (left and right change it, or tap the bar on a
  phone).
- **RetroAchievements on every platform:** RETROACHIEVEMENTS in the pause menu (Windows, Linux,
  Mac, Android, iPhone and iPad, Switch). Turn it on, LOG IN with your RetroAchievements account,
  and unlocks pop up as you play. Casual mode: save states, fast forward and cheats still work
  (achievements are paused while a cheat or OTHER VERSION POKEMON is on).
- **The game list opens on ALL, with a heading for each console (DS, GBA, 3DS)**, and tabs along
  the top to show one console's games: L and R on the Switch, Q and E (or a controller's shoulder
  buttons) on a PC, or a tap on the tab on a phone. The 3DS tab has Pokémon Omega Ruby, COMING SOON.
  On a phone the list scrolls with a finger (on a PC, with the mouse held down too).
- **GBA games: Pokémon Emerald, FireRed, LeafGreen and Ultra Violet** in the same list, in
  widescreen at 60 fps (Pokémon GBA Widescreen, built in). Put the ROMs in the same `roms` folder
  (FireRed and LeafGreen version 1.0 or 1.1; Ultra Violet's `.gba`, or its `.ips` with a FireRed
  1.0 ROM beside it); their saves go with the others (`emerald.sav` ...). A `GBA` folder inside
  `roms` works too, with the saves in its own `saves` folder (as Pokémon GBA Widescreen keeps them
  on a phone, so a game carries on). Other GBA games play
  too, without widescreen. QUIT GAME in a GBA game's pause menu comes back to the list.
- **Android: a fast forward button on the touch controls.** Hold the >> button beside R at the top
  of the screen (up to 4x). R itself stays the DS's R button; with a controller, fast forward is
  still its right trigger.
- **Windows: the taskbar shows the program's own icon.** A desktop shortcut to one game that was
  pinned (Platinum's, say) took over every window of the program, the game list's included, with
  that game's picture; the program and each game's shortcut now have their own place on the
  taskbar (SETTINGS, SHORTCUTS, DESKTOP SHORTCUTS: CREATE again updates ones made before).
- **No version exclusives (OTHER VERSION POKEMON in the pause menu): SoulSilver, HeartGold,
  Black, White, Black 2 and White 2.** Where the two versions' wild Pokémon differ, each encounter
  can be either version's, as often as each other, at that place's own rates and levels (Gothita
  or Solosis, Cottonee or Petilil, Vullaby or Rufflet, Phanpy or Teddiursa...). Legendary Pokémon
  stay with their own version. Off to start; RetroAchievements are paused while it is on.
- **SoulSilver, HeartGold and Platinum: the European English copies** are listed as working: their
  code is the US versions' (only a picture and the version number differ), and they play the
  same, with the one-screen layouts and the widescreen world.
- **Black 2: the sky from Aspertia City's lookout** reaches both edges of the wide view: the haze
  over the sky and mountains no longer stops short on the right (a darker block in the top right
  corner, and the mountains beyond it in other colours), and the sky's left panel no longer leaves
  a paler wedge in the top left corner.
- **Black 2: no flicker at the edges as the camera rises at Aspertia City's lookout.** The sky,
  hills and mountains were continued to the wide view's edges in some frames and not others while
  the view tilted up. A wedge of grass that flashed over the cliff at the top right, for a frame,
  is gone too: the far hillside was stretched past where it really ends. Below the lookout, the
  fence round the planter by the street no longer runs on across the street as a long rail, and
  the paving beside it has no jagged step. Walking up the stairs, the cliff on the right no longer
  flickers as a stretched slab and the tree beside it no longer smears sideways: near things
  seen from above are no longer taken for the distance.
- **Black, White, Black 2 and White 2: no flicker at the sides of the wide view as you walk.** On
  the stairs up to Aspertia City's lookout the ground, a tree and the wall on the right flickered:
  near things were stretched out to the view's edge in some frames and not others. Only the
  distance (sky, clouds, haze, mountains) is now continued to the edges, and what continues it
  changes only once it has held for a few frames. From the lookout, the mountains on the left no
  longer stretch as you walk from side to side (their picture repeats on instead), and the white
  mountain on the right no longer stops in a slanted cut with the sky beyond it.
- **Switch: the game list's settings no longer seem to freeze.** Y opened the settings page, but
  the game list was drawn over it, so the buttons went to a page you could not see. The list also
  has a SETTINGS button at the top right, as on a PC or a phone: tap it in handheld mode, or press
  up from the tabs and then A; < BACK at the top left of the settings goes back.
- **Game list: the tabs with the D-pad or arrow keys.** Up from the top row of games chooses the
  tabs (ALL, DS, GBA, 3DS); left and right then change the tab, down goes back into its games, and
  up again chooses SETTINGS. L and R (Q and E on a keyboard) still change the tab from anywhere.
- **Widescreen: things no longer vanish while still on screen.** Black 2's rocks and lamp posts at
  the bottom of the stairs up to Aspertia City's lookout disappeared a few pixels before they had
  scrolled out of the picture, and appeared late; the game now draws what is near the picture's
  edges too (all the games, with the wide view on).
- **New: iPhone and iPad.** A sideloaded app (`pokemon-ds-wide-ios.ipa`, iOS 14 or newer): the
  same game list and games as on Android, with the ROMs, saves and settings in the Files app
  (On My iPhone > Pokemon DS Widescreen).
- **HeartGold in Italian** (Pokémon Versione Oro HeartGold) plays with all its one-screen layouts,
  as the US copy does; its save is `heartgold-it.sav`.
- **KEYS AND BUTTONS in the game list too:** its settings page (CONTROLS) changes the keys and
  buttons before you play, as the pause menu does; on the Switch as well (any controller it
  takes, sys-con and MissionControl ones included), and its list follows the buttons changed.
- **Cheats: CHEATS in the pause menu.** Action Replay codes, run by melonDS's own engine, from a
  `cheats` folder: the R4 / DeSmuME database (`usrcheat.dat`), a text file of your own codes named
  after the game's code (`IPKE.txt` for HeartGold, ...) or a melonDS `.mch` file. Each turns on and
  off as you play, and stays as you left it. Long lists scroll, and the chosen cheat's note from
  the database (and its whole name, when the menu has to shorten it) shows under the menu.
- **SoulSilver and HeartGold: the Running Shoes button beside the X menu.** The game greys it out
  while its menu is open, and the single-screen view only shows the touch screen then; now the
  button stands next to the menu, ON or OFF, and Y (or a touch on it) turns running on or off.
- **SoulSilver and HeartGold: the title screen on both screens**, the logo beside the legendary
  bird, as the other games show theirs; the opening movie shows its two screens one above the
  other (the moon and the sea were on the hidden one).
- **README: a trailer at the top**, every game on every platform.
- **The pause menu and the settings page in groups:** the pause menu is RESUME, SAVE STATE, LOAD
  STATE, FAST FORWARD, then DISPLAY, GRAPHICS and CONTROLS (each a page of its own), RESET GAME and
  QUIT; the game list's settings page opens on DISPLAY, GRAPHICS, CONTROLS, SHORTCUTS and HELP.
- **Game list: SETTINGS can be chosen with the D-pad** (up from the top row, then A), as well as
  with its button; on the settings page, up from the top reaches BACK.
- **Button prompts name your controller's buttons**: PlayStation's symbols (cross, circle, square,
  triangle), Nintendo's and Xbox's, and the buttons you gave in KEYS AND BUTTONS.
- **Remappable controls: CONTROLS > KEYS AND BUTTONS in the pause menu.** Every DS button, the pause menu, fast
  forward and swapping the screens can be given another key on the keyboard and another button
  on a controller (triggers too). Choose one and press the key or button for it; giving it one
  that something else had swaps the two, and RESET ALL puts everything back. On the PC, Mac and
  Android game list, A, B, Y and the directions follow the ones you change.
- **Mac: Pokemon DS Widescreen.app** for Apple silicon and Intel Macs (macOS 11 or newer), built on
  GitHub's Macs (`tools/mac/build_all.sh`, `.github/workflows/mac.yml`). Its ROMs, saves and
  settings go in `~/Library/Application Support/Pokemon DS Widescreen`; the world is drawn by the
  processor (a Mac's OpenGL stops at 4.1), at 720P to start; a MacBook Air M1 holds 60 FPS at
  1080P. Not notarised: the first time, Open Anyway in System Settings > Privacy & Security.
- **Linux: an AppImage** (`pokemon-ds-wide-pc-linux-x86_64.AppImage`), the program as one file, for
  Gear Lever and other AppImage managers, which also update it from the release. Its ROMs, saves
  and settings go in `~/.local/share/pokemon-ds-wide` (O in the game list opens its roms folder);
  its desktop shortcuts start the AppImage.
- **Switch: HOME MENU ICONS could fail with THIS BUILD HAS NO FORWARDER** when the game list had no
  game that needed the program's built-in tables (only SoulSilver and HeartGold, or games with their
  own funcs.txt). Fixed.
- **LOWER DETAIL WHEN BUSY (LOWER RES WHEN BUSY on a PC or phone) is off to start**, on every
  platform, also for players who had it on from before; turn it on in the settings if you want it.
- **Android: the first public release** (`pokemon-ds-wide-android.apk`), all seven games in one
  app, with on-screen controls and controller support. README: an Android section.
- **START opens the pause menu** (+ on the Switch, a controller's START on a PC or phone). The
  games hardly use the DS's START; START BUTTON in the settings puts it back (then + and − together,
  or START and SELECT, open the menu as before).
- **Android: a proper app icon** that fills the launcher's circle, instead of a square picture
  inside a white circle.
- **README: Use your own save**, near the top: where each platform keeps the saves, each game's
  save name, and which save files work.
- **One download per platform:** the all-in-one for the Switch and the PC download, each with all
  seven games. The one-game Switch downloads are no longer published; their folders keep working
  from the all-in-one's list.
- **Switch: the touch screen works** in handheld mode. Taps did not reach the game, so
  questions answered only by touch (Platinum's first YES / NO with Professor Rowan) could not be
  answered. Docked (or handheld), the right stick moves a cursor and ZL touches; pressing the
  right stick in shows the other screen.
- **Platinum: the introduction on one screen.** Professor Rowan's screen fills the view; for his
  two questions that take a touch, the YES / NO buttons or the Poke Ball stand at the right edge
  (touchable). A and B answer them too (A for YES, B for NO, A presses the Poke Ball's button),
  which the game itself only takes as a touch.
- **Switch: HOME MENU ICONS** in the all-in-one's settings (Y in the list): an icon on the HOME
  Menu for each game, with its box art, that starts the game straight away. Made on the console
  (no PC or keys file); like any forwarder they need sigpatches. The list shows box art for every
  game too.
- **PC: desktop shortcuts for each game**: DESKTOP SHORTCUTS on the game list's settings page
  makes them, with the box art as their icons; each starts its game without the list
  (`--game IREO` on a command line does the same).
- **PC: FAST FORWARD LOW RES**, a new setting, off to start: your 3D resolution now stays while
  you fast forward; turn it on for more FPS in fast forward (the world at 360P while it is held).
- **PC: box art in the game list**, built into the program, as on the Switch (your own pictures in
  `icons/` still take its place).
- **Android: one app for all seven games** with the game list,
  built by `tools/android/build_all.sh`. The first time, tap the screen, allow access to files
  and pick the folder with your ROMs (saves go in a `saves` folder inside it). On touch screens
  the game list, its settings page and the pause menu take taps (drag to scroll the settings), and
  the on-screen D-pad has a dark edge so that it shows on light scenery.
- **Settings in the game list**: press Y (on a PC also H or F1) to set the pause menu's options
  before you play, each with what it does written under it.
- **Switch: a shorter pause menu.** WORLD ON GPU and STICK TOUCH CURSOR are gone from it: the
  world is always drawn by the graphics chip (if it ever fails to keep going, the processor
  draws it for that start only), and the Switch has its touch screen.
- **PC: the Linux download brings its own SDL2**, so nothing needs installing first, and it
  runs on the Steam Deck (SteamOS): see the Steam Deck steps in the README.
- **PC: a first start in borderless fullscreen at 1080P with 60 FPS on** (F11 or the settings
  for a window; LOWER RES WHEN BUSY brings the 3D resolution down on a PC that cannot keep up).
- **PC: the Windows program is now `Pokemon DS Launcher.exe`**, with its own icon, and the
  menu's FULLSCREEN is called BORDERLESS FULLSCREEN (which is what it always was) and WORLD DETAIL
  is 3D RESOLUTION, shown as 720P, 1080P, 1440P (2K) or 2160P (4K). The game list
  can show your own pictures of the games: see `icons/` in the PC README.
- **Fast forward is on the right trigger in every game** (ZR on the Switch, RT on a PC
  controller): hold it for up to 4x speed. It was the left trigger. With STICK TOUCH CURSOR on (PC),
  the left trigger now presses the touch screen instead of the right.
- **Fast forward goes faster and looks smoother.** Of the frames it runs at once only the last
  is shown, so the others are no longer drawn (their 2D and widescreen world); the 60 FPS
  in-between frames pause and the widescreen world is drawn at 360 lines while it is held (back
  to your WORLD DETAIL as soon as you let go); and where the console cannot run 4 frames at once
  any faster than 3 (the Switch), it runs 3 and shows more of them.
- **Switch: fixed a crash when LOWER DETAIL WHEN BUSY brought the world down to 423 lines**
  (in heavy scenes, and nearly always while fast forwarding): at that size the world is now
  drawn the way it is at the other sizes the detail goes through.
- **Switch: smoother in heavy scenes.** The game now runs one frame ahead of what is on screen
  and shows each frame at an even time, so a frame that takes a little too long no longer
  makes its picture late when the frames around it are quick. At a 1581 MHz CPU clock, frames
  shown unevenly (over 17.5 ms after the last): White 2's Aspertia City from 39% to 17%, a
  Black 2 battle from 29% to 19%, Platinum's Snowpoint City from 30% to 10%, a HeartGold route from 19% to 2%. The cost is one
  more frame (17 ms) between pressing a button and seeing it, which in these turn-based games
  is hard to notice.
- **Switch: fewer late frames in towns and battles.** Preparing the 3D pictures for the
  graphics chip, sending them and collecting them now happens on the Switch's spare cores
  instead of between the game's own work, about 1 ms less a frame. Measured from save states,
  frames running late: White 2's Aspertia City from 4.5% to 0.9%, Black 2's Castelia City from
  1.6% to 0.1%, a Black 2 battle from 6% to 2.5%, Platinum's Snowpoint City from 4.8% to 1.7%.
  The picture is the same as before.
- **Switch: a game picked from the game list runs as smoothly as one started on its own.** The
  list left the Switch's graphics slower for the game played after it (HeartGold took 12 ms a
  frame to put its picture together instead of 4, and one frame in ten ran late). The program
  now starts itself again for the game you pick (a second of black screen, as QUIT already
  has), and the game runs at full speed.
- **Switch: smoother in towns, 60 FPS where it dropped to the mid-50s** (White 2's Aspertia City,
  Black 2's Castelia City). Where a game draws its 3D every other frame, each new 3D frame
  meant building the wide view's polygon lists and the 60 FPS in-between frames, about 8 ms of
  emulation every second frame. That work now runs on a spare core of the Switch, and the
  in-between frame's matching of polygons is worked out once instead of twice. Measured from
  save states: Aspertia from 56 to 60 FPS (frames running late from half to 4%), Castelia
  walking from 35% to under 2% late. The picture is the same as before.
- **Switch: fixed a rare freeze a few seconds into a game** (black screen, only holding POWER
  got out of it). The game asked the console for its clock speeds and temperatures for its log,
  and with sys-clk installed that could crash the console's power service. A player's log now
  goes without them.
- **Switch: smoother battles while you choose a command** (SoulSilver, HeartGold, Platinum):
  the buttons beside the battle are only sent to the graphics chip when they change, instead of
  every frame; and the chosen button has its white outline on the Switch too.
- **SoulSilver, HeartGold and Platinum battles:** the message box beside the buttons ends
  cleanly again on the Switch (its closing edge was drawn the wrong way round, a dark line
  beside the text); the party's Poke Balls sit in two straight rows with room between them,
  without the grey ring around each.
- **A new look for the game list** (Switch and PC): black with white text and red details, and
  four games across when there are more than six, so all seven fit on one screen.
- **PC all-games download (new, Windows and Linux):** unpack it, put your ROMs in its roms
  folder and pick a game from the list (keyboard, controller or mouse); QUIT in the menu goes
  back to the list. Saves go in its saves folder, one per game.
- **PC: the world on the graphics card, up to 4K.** WORLD ON GPU (on by default in the PC
  download) draws the widescreen world with the graphics card instead of the processor, and
  WORLD DETAIL now goes up to 2160 lines (4K).
- **Platinum battles:** "Use next Pokemon?" after a faint shows its two buttons (Use next
  Pokemon and Flee) instead of a cut-off red bar.
- **Black, White, Black 2 and White 2 (playtest notes):** no more trees drawn as thin slivers at
  the edge of the wide view (Castelia City's plaza); calm side bars instead of streaks while
  a door's zoom, a key item's cut-in or Fly covers the world; Black and White's start menu
  with no saved game shows its list properly; the X menu no longer opens as a grid of black
  boxes; going back from the Bag to the X menu goes straight to the wide view.
- **SoulSilver and HeartGold menus:** the Bag shows the chosen item's description above the
  items; no black box where the X menu was while it closes into the save or a menu; the
  Pokemon summary no longer flashes empty frames while it fades; a fade to white (choosing
  your starter, whiting out) fills the whole view instead of a white square with black bars.
- **SoulSilver and HeartGold: smoother while a battle waits for your command.** The battle
  buttons were drawn from hundreds of small pieces, each sent to the Switch's graphics chip
  every frame; each button is now a few pieces.
- **No more stretched trees at the edges of the wide view:** a tree, house or flower bed that
  ended just short of the screen's edge was sometimes stretched out to it (SoulSilver and
  HeartGold by New Bark Town, Black 2). It now stays its own size, and SoulSilver, HeartGold and
  Platinum no longer have anything continued to the edges at all (only the Black games' skies
  and lookouts need it).
- **No more dotted black lines in the wide world (WORLD ON GPU):** pixels the graphics chip left
  out where two polygons meet (along the ground's seams in SoulSilver and HeartGold) are filled
  from beside them.
- **Switch: the log of the game you just played is kept.** QUIT back to the game list used to
  replace `game.log` with the list's few lines; the previous one is now kept as
  `game-previous.log`.
- **Battle buttons are easier to read:** the chosen command or move has a thick white
  outline and the others are shaded, so you can always see what A will press (the red outline
  was lost around the red FIGHT button).
- **One program for all six games (Switch):** the all-games download
  (`pokemon-ds-wide-all-switch.zip`) is now a single program that shows a grid of your games when it starts, each with the icon from its ROM (or
  your own picture in `icons/`, or the HOME Menu icon of a one-game program beside it), and
  **QUIT** in the pause menu goes back to it. It also lists the games in the other
  `/switch/` folders (the one-game downloads), each played with the save in its folder, so
  nothing needs moving. The download comes with an empty `roms` folder for your ROMs. The one-game downloads stay as they are.
- **Black and White battles: catching and levelling up.** A thrown Poke Ball is shown whole
  as it lands and shakes (it was cut in two, its other half at the view's right edge: it lands
  where the player's HP box is, whose place was still being moved while the box was put away),
  and the level-up window with the new stats moves with the player's box as one piece instead
  of being cut through (Black 2 already did this; Black's own box places overrode it).
- **Black and White: the wide view's edges in towns and on routes** (trees popping in and
  stretching at the sides, as in Nuvema Town) load the wider map as Black 2 and White 2 do:
  the map's pieces are loaded further out, with the extra memory of the DSi mode
  (`bw2map.h` now knows Black's and White's addresses). Save states made before this need
  `SSR_B2_MAP=0`.
- **Black and White's bag with an empty pocket** is shown as the bag screen alone, without an
  empty card beside it ("It's empty." with nothing to describe).
- **WIDE MAP LOADING (pause menu, Black, White, Black 2, White 2):** ON (the default) loads
  more of the map around the player so the wide view's sides are not empty; OFF leaves the
  game's own map loading alone, if it ever causes trouble. The game sets its memory up for it
  as it starts, so a change takes effect on the next start (the menu says "NEXT START" until
  then). Kept in the settings as `wide_map`.
- **Pause menu:** no game name at the top (it said "POKEMON SOULSILVER" in every game).
- **Trainer battles' start (Black 2, White 2, Black, White): the bars of Poke Balls** that slide
  in for each side's party are shown whole: the HP boxes' places stay put while they are up,
  instead of the bars being cut where the boxes' pieces are moved to the view's edges.
- **Start menus redone for the wide screen.** Black 2, White 2, Black and White: the list and
  the saved game's cards side by side across the whole view on the menu's dark grey, the
  buttons and cards without the Poke Ball picture behind them (it showed cut up and blended
  into them), the lower card closed off cleanly, and the whole list always shown with the
  highlight moving down it (Black's list scrolled the card away). SoulSilver and HeartGold:
  the touch screen's menu at full height with its blue carried to the edges instead of black
  bars. The screens are drawn again from the game's backgrounds for this
  (`belowscreen.h`, `Scene::redrawSkip`, `Scene::redrawUnscroll`).
- **The opening movie of Black and White (and Black 2 and White 2) has plain black bars** beside
  it instead of streaks of its edge colours.
- **Black and White's Pokédex list:** the SEEN / OBTAINED counts above the list, large,
  instead of both screens as a thin column.
- **SoulSilver and HeartGold: SAVE** shows its screen whole from the start (for a second or
  two it was cut to the start menu's panel at the right edge).
- **Switch: new names, without "ssrecomp".** The games' folders and programs are now
  `/switch/pokemon-<game>-wide/pokemon-<game>-wide.nro` (black2, white2, black, white,
  soulsilver, heartgold) and the downloads `pokemon-…-wide-switch.zip`. The settings file beside
  the game is `settings.cfg` (an old `ssrecomp.cfg` there is renamed to it), and the program's
  messages say "Pokemon DS widescreen" and mention starting it from a forwarder.
- **Pokémon White (English, US/Europe).** The same program and layouts as Black: White is the
  same game with its code a few bytes apart, so its function table is Black's at White's
  addresses (`tools/bw1/white_shifts.txt`, found by `tools/bw1/match_white.py`;
  `tools/bw1/funcmap.py --white` makes the table). On the Switch it gets `white.sav`, and the
  messages for a missing or unknown game list it.
- **Black: double, triple and rotation battles laid out for the wide view.** The foes' HP boxes
  stay down the left edge of the view and yours down the right edge, where Black draws them
  (they were cut by the single battle's places), and the battle buttons sit in the message
  box's band so they don't cover your boxes. Choosing a move's target shows the target buttons
  there too (it showed none). Black's table now also knows the target menu, the level-up
  window and the evolution scene by Black 2's names. Headless tests: `--state-at` counts from
  the loaded state under `--relative`, like the other frame options.
- **SoulSilver and HeartGold (English, US) as a download, on the fast JIT.** The program holds
  none of the games' code: its tables have addresses only, and the overlay code the game
  watch compares is read from your ROM when the game starts. HeartGold is told apart by its
  game code; its few moved functions come from `tools/soulsilver/heartgold-us.json`. All of
  SoulSilver's layouts work without the recompiled code, about 1.7 times as fast. The new
  game's first menu is skipped again (also in HeartGold). Battles' widened picture is made
  beside the next frame's emulation. A bot for long test runs: `tools/soulsilver/bot/`.
  On the Switch, HeartGold gets `heartgold.sav` and the JIT like SoulSilver, and the message
  for a game the program doesn't know lists both.
- **The bars beside an evolution or a battle take the screen's outermost colour that isn't
  black** (from its last four columns), so a scene that leaves a black column at the screen's
  edge (SoulSilver's evolution) no longer gets a black bar on that side.
- **3D drawing commands are no longer lost (Black 2, White 2 and the other games on the fast
  JIT).** When the console's 3D command queue was full, a burst of commands from the fast JIT
  could overflow the small overflow store melonDS keeps, and from then on every command read
  its neighbour's numbers. Fixed: White 2's overworld not drawn after a trainer battle (so
  White 2 now has the wider map too), triple and double battles' backgrounds going black for
  a few seconds after a Pokémon faints, and the summary screen's Pokémon sometimes missing.
  Save states made before keep working and fall back in step at once.
- **Black 2 and White 2: double, triple and rotation battles' HP boxes against the edges of the
  wide view,** the foes' in the upper left and yours in the lower right, as in single battles
  (they kept the DS's places in the middle). The boxes stay put while the screen goes black
  into an evolution, instead of the next scene showing through where they were.
- **Switch: a shorter pause menu.** The game always shows the one wide screen, so SCREEN LAYOUT
  and LARGE SCREEN are gone (an older saved layout is ignored). CPU BOOST is gone: the system
  kept taking its boost mode away and the game dropped frames; sys-clk sets the clocks
  instead (see README). EMULATION is gone: FAST JIT always, still falling back by itself for
  one start if a start with it fails, and the interpreter while L is held. BUTTONS, which
  had nothing to choose on the Switch, is gone too.
- **Pokemon White 2 (US/Europe, English):** plays like Black 2, with the same layouts, wide
  view and battle screens (its function table comes from the pokebw2 decompilation's White 2
  symbols), and the wider map.
- **Switch, Black, Black 2 and White 2 start at WORLD DETAIL 720 with 60 FPS on** (with WORLD
  ON GPU, about 16 ms a frame), instead of 288 lines and 60 FPS off, which suited the world
  drawn by the processor. Settings you have already changed are kept.
- **Switch, Black 2 and White 2 without building:** the program can carry the function tables
  for Black 2, White 2 and Black itself and read the few bytes it needs from your ROM when
  the game starts, so one ready-made `.nro` plays any English copy of those games
  (`tools/switch/build_game.sh bw`). A ROM it doesn't know (another language) gets a message
  saying which versions it plays.
- **Switch: one command per game.** `tools/switch/build_game.sh soulsilver|black2|black
  your-rom.nds` does every step once the tools are installed: the function tables, the
  build (with devkitPro's Docker image when devkitPro is not installed) and a folder laid out
  like the SD card (see README, "Nintendo Switch").
- **SoulSilver on the Switch's JIT:** built without the recompiled code
  (`tools/soulsilver/tables_only.py`), it runs on melonDS's JIT, about 1.7 times as fast on
  the Switch, and builds in minutes; its layouts learn which functions and overlays run from
  the emulator instead. In a wide battle the bottom band shows the message box on its left
  and the touch screen's buttons on its right.

- **Nintendo Switch (experimental):** a homebrew `.nro` for consoles with custom
  firmware, built on the PC from your ROM with `tools/switch/build.sh` (see README,
  "Nintendo Switch"). The pause menu's FULLSCREEN is CPU BOOST there, the
  widescreen world starts at 1.5 times the DS's sharpness (WORLD DETAIL 288) and
  60 FPS starts off. The buttons follow the Switch's own labels (A is the right
  button). Quitting saves and closes cleanly (each step is written to `game.log`).
  CPU BOOST now sets the speeds itself, as sys-clk does, instead of asking for the
  system's boost mode (which the system took away for 10-20 seconds every minute or
  so): processor 1785 MHz, memory 1600 MHz (its docked speed), checked five times a
  second, and put back to normal when it is turned off or the game ends.
  Games without recompiled code (the experimental Black 2 build) run on melonDS's
  JIT on the Switch (EMULATION in the pause menu; hold L while starting for the
  interpreter, which is also used by itself after a start where the JIT failed).

- **WORLD ON GPU (Switch, pause menu):** the widescreen world drawn by the Switch's
  graphics chip through deko3D, its own graphics API, instead of the processor, into the
  same picture. On the Skyarrow Bridge at WORLD DETAIL 720 a frame went from about 34 ms
  (30 fps) to about 16 ms (60 fps). On by default; if the game does not get 600 frames
  into it, it is off at the next start. With it, the DS's own 3D picture is drawn by the graphics chip
  too (`ds3d_gpu=0` keeps that on the processor), and the texture memory is only sent to
  the graphics chip when it has changed. On a PC the same
  drawing runs through OpenGL in headless tests (`--wide-gpu`), to compare with the
  processor's picture: they differ only along the edges of polygons.
  LOWER DETAIL WHEN BUSY works with it too: where the graphics chip spends more than 11 ms
  of each frame on the world (a battle at 720 lines), the world is drawn with fewer lines
  until it fits, and back up when there is room.
  Where the game draws its world every other frame (Black 2's cities) and the graphics
  chip has not finished a picture in time, the last one stays on show for a frame instead
  of the game waiting for it; and the graphics chip shades fewer hidden pixels.
  The graphics chip now keeps its pictures compressed and draws the world straight into
  the frame it shows, and each DS texture is decoded once (when the game changes it)
  rather than again for every pixel (that decoding was over half of its drawing time).
- SoulSilver: a new game's first menu, which is on the touch screen alone ("Please touch any
  topic you'd like to know more about"), is answered NO INFO NEEDED by itself as it comes up;
  pressing A had chosen the controls explanation again and again.
- Black 2 battles: the level-up window (the list of stats) moves with your HP box instead of
  being cut through by it; in double, triple and rotation battles the buttons sit in the
  message box's band (as BATTLE BUTTONS' PANEL), below all your HP boxes instead of over the
  lowest one, and choosing a move's target, which was not shown at all, is.
- Black 2: with the widescreen world on, the game loads more of its map beside you (3 of its
  32-tile chunks across instead of 2), so the wide view no longer comes to the end of the
  land where the DS's own screen could not see (beside the cliff at Aspertia's lookout). The
  DS has no room for that in its 4 MB, so Black 2 now gets 8 MB, as the DS's development units
  have, with the game's memory moved into the upper half (as it is given more on a DSi). Save
  states made before keep the game's own map until the game is next started.
- Black 2: where a sky or a distant layer of the view (Castelia zoomed out; the sky,
  mountains, haze and far trees from a lookout) ends a little short of the wide view's edge
  with nothing beside it, it is continued to the edge, its picture carried on, instead of
  leaving a strip of flat colour. The start menu's grey
  circle no longer runs on below the screen as a straight band.

- Switch: quitting no longer hangs when closing the sound never returns (seen at
  "[exit] audio"): after three seconds the program ends without it.
- Black 2: the world no longer flashes up for a frame between CONTINUE and the season's
  screen (the widescreen world is left out while the game shows no 3D). The start menu is
  drawn with sharp pixels and fills the height of a wide view: its list and the saved
  game's card go on below the screens, drawn from what the game has ready there, so the
  last entry is no longer cut in half.
- **Pokemon Black (experimental):** the same program runs Black (US/Europe) like Black 2, from
  a function table made from the aletheia decompilation (`tools/bw1/`), with Black's own
  layouts where its screens differ (`frontend/bw1.h`): the start menu (the saved game's card
  beside the whole list, drawn on below the screen), the X menu, single battles' HP boxes, the
  Badge Case, the Pokedex registration after a catch and the save screen (as Black 2's).
- Black 2: in a single battle on the wide view the HP boxes are back where the game has them,
  the opponent's in the upper left and yours in the lower right (just above the battle's
  buttons), each against the edge of the view, instead of both along the top.
- **BATTLE BUTTONS (pause menu, Black and Black 2):** how a battle's touch-screen buttons are
  shown beside the wide view: CORNER (the panel in the lower right corner, as before; Black 2's
  default), PANEL (the touch screen's panel as tall as the message box) or, in Black, STRIP
  (its default: the buttons large in the message box's band, the one the cursor is on framed).
- Black 2: saving from the X menu has a layout of its own. The question, YES / NO and the
  messages that follow are in a message box along the bottom of the overworld, and the
  saved game's card (with the progress of the save) is a panel in the upper right corner.
  Before, all of that was on the hidden touch screen, and while the save was being
  written both screens popped up side by side for a second or two.
- **Test runs on the Switch:** a `test.txt` in the game's folder lists runs (a snapshot to
  start from, how many frames, which frames to take pictures of, an input script, settings
  for the run only). Each start of the game does the next run, writes the pictures (BMP), a
  line of timings per frame (`timing.csv`) and its `game.log` to `test-results/<run>/`, and
  quits; it then starts again by itself for the next one. The save and the settings are left
  alone. When all are done, `test.txt` becomes `test-done.txt`. On the PC the same options
  exist: `--relative`, `--timing <file.csv>`, `--set key=value`, `--keep-settings`. See
  `frontend/testrun.h` for the format.

- **3D ON GPU** (pause menu, Linux; "3D ON GPU (TEST)" on the Switch): the 3D scene, the
  widescreen world included, is drawn by the graphics chip through OpenGL instead of the
  processor, on the thread that shows the frames. Off by default. If it was on and the game did
  not get 600 frames into it (it hung a Switch once), it is off at the next start.
- When the game runs slower than a DS (a slow device), the sound is stretched to fill the
  time, at its own pitch, instead of breaking up into crackles. At full speed it plays
  exactly as before.
- Fixed: a zoomed or rotated background could drift and smear into streaks when parts
  of it stayed the same from one frame to the next.
- The setup program for macOS can now check for updates and update itself from
  the setup window and with `--update`, matching Linux and Windows.
- A single-screen build of the decompilation (the one-screen game) is recognised when it
  starts and shown as the screen the game itself has chosen, with no merging or
  widescreen changes. The choice is not saved in the settings.

## v0.4.2 — Faster widescreen

**Downloads:** the same setup programs as before; update from the setup window
and run the setup again to rebuild the game (your save is kept). Android
players: press **Build for Android** again and install the new app over the old
one.

- **The widescreen 3D picture takes about half the processor time it did.** It is
  drawn several pixels at a time (SIMD: AVX2 or SSE on PCs, NEON on phones), and
  its working memory now stays in the processor's cache. On PCs it also uses fewer
  threads (about one per core), which leaves more room for the game itself. The
  picture is the same, apart from the odd pixel along the edge of a polygon.
- The widescreen battle view looks for the stats window in one pass instead of four.

## v0.4.1 — Android controllers and update notice

**Downloads:** the same setup programs as before; update from the setup window
and run the setup again to rebuild the game (your save is kept). Android
players: press **Build for Android** again and install the new app over the old
one.

- **Android: controllers such as the Backbone One work.** SDL's own USB drivers
  took over some pads (the Backbone One, PlayStation pads) from Android's
  input, and lost them when they could not open them themselves. All controllers
  now come through Android, which knows them.
- **Android: the app says when there is a new version.** At start it asks
  GitHub for the newest release; when that is newer, a message at the top of the
  screen says to build the app again on the PC (the app holds your own game, so
  it cannot download itself). It is the only thing the app uses the internet for.
- **Lower world detail for slower devices.** WORLD DETAIL in the pause menu now
  also offers 384, 288 and 192 (the DS's own sharpness) as well as 540 to 1440;
  fewer lines draw faster. Left and right go down and up through the choices.
- **FPS counter.** FPS COUNTER in the pause menu shows the frames shown per
  second in the top right corner.

## v0.4.0 — Faster again, cleaner menus

**Downloads:** the setup programs for Linux (x86_64 and arm64), Windows and now
macOS (Apple Silicon and Intel; the Mac app is unsigned, so open it with
right-click → Open the first time). Use the setup window's update button or
download the new one, then run the setup again to rebuild the game (your save
is kept).

- **The bag shows just the bag.** The item description box from the other
  screen is no longer drawn below it.
- **A tidier Pokémon summary.** The Pokémon's name, item and markings sit in
  their own column and the information from both screens is shown side by side, each
  in a rounded card with its contents centred, and no borders cut off.
- **Menus stay on one layout.** Opening the bag, party, Pokégear and the other
  menus from the start menu no longer shows the top screen and then both screens
  before the menu's own view, and closing them no longer falls back to the plain
  bottom screen while they fade out. The view now follows each menu from the
  moment the game starts loading it until it has closed (the game's start and
  end functions of each menu are watched as well as its main one).
- **Faster again: about 30% in the overworld and 20% in battles** (measured
  headless on a 6-core desktop; slower machines such as the Steam Deck and
  phones gain the most). The bottom screen and anything that does not move are
  no longer redrawn every frame, the CPUs switch less often, waits for the game
  card and the touch screen are skipped, and more instructions are recompiled.
  Nothing else changes: in testing, pictures, sound and memory came out the
  same, apart from a one-line difference in a few frames of battle transitions.
- `run.sh` writes `game.log` next to it, as the setup window's Play button does.
- The log lists every controller SDL sees (name, USB IDs, whether its layout is
  known), the SDL version, and the Steam and container settings that can hide a
  controller, for reports like #8.

## v0.3.0 — Faster, updates, logs

**Downloads:** the same three setup programs; use these instead of the earlier
ones and run the setup again to rebuild the game (your save is kept). From this
version on, the setup window can update itself.

### Faster

- **The recompiled game code is about 6–9% faster than melonDS's interpreter**
  (before it was about 16% slower). The common instructions are now plain C++
  instead of calls into the interpreter, and memory accesses and jumps take a
  shorter path. Every instruction was checked against the interpreter
  (`--lockstep`) over 16,000 frames of booting, walking and battling.

### Fixed

- **White strips beside the screen as a battle opens.** The widescreen view showed
  the half of the opening's background, and the 3D pieces, that the game keeps off
  the screen; a row the screen shows in one colour is now that colour beside it.
- **The trainer's legs over the black bar** as he slides out after throwing the
  Poké Ball: beside the screen he is now behind the message box, as on the screen.
- **Fades at the start and end of a battle** reached the sides of the view a frame
  before the screen, so the picture faded unevenly. The sides now use the palettes
  and brightness the screen was drawn with.
- **The stats after a level up** were cut in two, the top half moved to the right
  with the wild Pokémon's side. Windows like it now stay where the game puts them.

### Added

- **Logs for bug reports.** Started from the setup window, the game's messages now
  go to `game.log` (new each time) and a build's output to `build.log`; **Open logs
  folder** opens the folder with both. On Android `log.txt` moved to
  `Android/data/io.github.clickingmaster.ssrecomp/files`, where a file manager or a
  PC can reach it. The renderer in use is now always in the log.

- **Updates from the setup window.** At start it checks for a newer release (shown
  next to the version number); **Update** downloads the setup program for your
  system, checks it against the release's `SHA256SUMS.txt`, puts it in place of
  the old one and restarts. Then press **Build** once to update the game; the
  save and settings are kept. (This version still has to be downloaded by hand.)
- **Issue forms** on GitHub ask for the version, system and log.

- **Portable mode** (#10): with a file `portable.txt` next to the setup program,
  everything is kept in a folder `ssrecomp-data` beside it instead of
  `%LOCALAPPDATA%` (Windows) or `~/.local/share` (Linux). The ROM's location is
  remembered relative to that folder, so it still works on another PC or drive
  letter.

## v0.2.6 — Controller fixes (prerelease)

**Downloads:** the same three setup programs; use these instead of the earlier
ones and run the setup again to rebuild the game.

### Fixed

- **Controllers not working** (#8). Only the first controller found was used;
  on Windows that is often a virtual or idle device (from Steam, DS4Windows,
  vJoy, a racing wheel...), and then nothing pressed on any controller worked.
  Every connected controller now works at once.
- **Generic USB pads** that SDL does not know the layout of were ignored. They
  are now read with the usual layout: the first buttons as A, B, X, Y, then L,
  R, Select, Start, with the D-pad and the left stick. A device whose stick
  rests at one end (some keyboards and mice report themselves as joysticks) has
  its stick ignored, so the player does not walk on their own.
- The controller now also works while the game window is not focused, as when
  it was started from the setup window.

### Tested

- On Linux with a real Xbox Series controller and virtual ones (an Xbox 360
  pad, a generic USB pad, one with a stuck stick). Compiled for Windows, not yet
  tried with a controller there.

## v0.2.5 — Widescreen battles

**Downloads:** the same three setup programs; use these instead of the earlier
ones and run the setup again to rebuild the game (and the APK, on Android).

### New

- **Battles fill the wide screen** instead of having stretched sides. The
  battle scene is drawn wider than the DS screen: the background and the
  platforms continue past its edges, the HP boxes move out to the sides of the
  view, and the wild Pokémon slides over to the right as your own Pokémon is on
  the left. The trainer throwing the Poké Ball walks all the way off screen.
- Move effects stay with the Pokémon they belong to, and the message box is
  left where it is.

### Fixed

- **The battle strip vanished for a moment** between choosing FIGHT and the
  moves appearing, showing the message box under it.

### Known limitations

- Tried on 16:9 only; wider phone screens (20:9) are untested in battles.
- A move effect crossing the gap between the two Pokémon can look stretched
  there for a moment.

## v0.2.4 — Colour fixes

### Fixed

- **Washed-out colours on Windows** (#5): the game asked SDL for its OpenGL ES
  renderer, which on Windows (seen with AMD graphics) can convert every pixel
  as if it were linear light, so the whole picture looked pale. Windows now uses
  SDL's default, Direct3D.
- **The game was always at night.** The DS clock started at midnight on
  1 January 2000 on every launch, so the overworld always had night lighting.
  It now follows the computer's clock, as on a real DS, including after loading
  a quick save.

## v0.2.3 — Android (experimental)

**Downloads:** the same three setup programs; use these instead of the earlier
ones. There is no APK to download: the Android version contains the game's code,
so it is built from your own ROM on your PC, like the PC version.

### New

- **Build for Android** in the setup program (`--android` without a window).
  It downloads Google's Android NDK and SDL2 (once, checked against their
  published checksums), compiles the game for 64-bit ARM Android 7.0+, and makes
  a signed APK to copy to the phone or handheld and install. No Java or Android
  Studio is needed: the APK is packed and signed by `tools/android/apk.py`.
- **On Android:** full screen in landscape; on-screen buttons (D-pad, A/B/X/Y,
  L/R, Start, Select, Menu), hidden while a controller is being used and back at
  a touch; fingers on the picture touch the game's touch screen, several at
  once; Back opens the pause menu; the save is written when the app goes to the
  background; messages and frame timings go to `log.txt` in the app's storage.
- **Tested in Google's Android emulator** (Android 14): installs, updates over
  itself, loads a save, plays with the on-screen buttons and touch, pause menu.
  **Not yet tried on a real phone or handheld**: reports welcome, with
  `log.txt` if something is wrong.

## v0.2.2 — Windows fixes

**Downloads:** the same three setup programs as before; use these instead of the
earlier ones. Already built? Start the new setup program and press **Build**
once: only the changed files are recompiled and your save is kept.

### Fixed

- **Windows: progress was not saved** (#2). Only the first save ever reached
  `soulsilver.sav`; later ones were left in `soulsilver.sav.tmp`, because
  Windows does not let a file be renamed over an existing one. Saves now replace
  the file. If you lost progress this way, see the note below.
- **Windows: the build stopped with "junk at end of line"** in `rc_images.S`
  (#3). The generated assembly ended with a Linux-only line.
- **Windows: "Could not find a package configuration file provided by SDL2"**
  (#3). The setup program now uses MSYS2's CMake ahead of any other copy on the
  PATH, tells CMake where MSYS2's libraries are, and says when SDL2, libpng or
  zlib are missing.
- **Screen jumping around while saving** (#1). During "Saving a lot of
  data…" the layout fell back to the X menu's (the save card beside the
  overworld) and the picture flipped between widescreen and 4:3, because the
  game hardly runs anything else while it writes. The save screen now stays as
  it is until the save is written.
- **Clearer install instructions** in the setup program (#4): it says to open a
  terminal, has a button to copy the commands, and on SteamOS (Steam Deck)
  gives the container steps, as there programs cannot be installed directly.

### Getting back lost progress on Windows (#2)

Close the game, open `%LOCALAPPDATA%\ssrecomp`, rename `soulsilver.sav` to
`soulsilver.sav.old`, then rename `soulsilver.sav.tmp` to `soulsilver.sav`. The
`.tmp` file holds your latest save.

### Tested

- The whole game cross-compiled for Windows with MinGW and run under Wine:
  identical to the Linux build frame for frame, and saving in the game replaces
  the save file. Still not tried on a real Windows PC.

## v0.2.1 — 64-bit ARM Linux

**Downloads:** `ssrecomp-setup-linux-x86_64`,
`ssrecomp-setup-linux-aarch64.AppImage` (64-bit ARM Linux: Raspberry Pi 4/5
with a 64-bit OS, other arm64 boards and laptops) and
`ssrecomp-setup-windows-x86_64.exe` are setup programs, not the game: start
one, choose your own Pokémon SoulSilver (US) ROM, press Build, then Play. Use
these instead of the v0.2.0 ones.

### New

- **Setup program for 64-bit ARM Linux**, as an AppImage
  (`tools/make_appimage.sh`). The game compiles for arm64; cross-compiled and
  run under emulation it is identical to the x86 build frame for frame. Not yet
  tried on real ARM hardware.

### Fixed

- **The game would not compile on ARM, and would crash on older x86 CPUs**: the
  widescreen renderer was always built with AVX2 instructions. They are now
  used only on x86 CPUs that have them; nothing changes on those.
- The recompiler failed when its output folder was on another drive.

### Known limitations

- Windows and ARM builds not yet tried on real hardware (Windows under Wine,
  ARM under emulation).
- See v0.2.0 and v0.1.0 for the rest.

## v0.2.0 — build from your own ROM

**Downloads:** `ssrecomp-setup-linux-x86_64` and
`ssrecomp-setup-windows-x86_64.exe` are setup programs, not the game: start
one, choose your own Pokémon SoulSilver (US) ROM, press Build, then Play. A
compiler and a few libraries are needed; the program says which and how to get
them. A ready-built game cannot be offered, as it would contain the game's code.

### New

- **Setup programs for Linux and Windows**: one file each, made from this
  release's source (`tools/package_setup.py`). They carry the project's source
  and build the game in a folder of their own.
- **Setup window** (`ssrecomp_setup.py`): pick your ROM, press Build, press
  Play. It checks the ROM is the right game, says what is missing to compile
  and how to install it, picks the number of compile jobs from your memory, and
  shows the progress. `python3 ssrecomp_setup.py --rom <file>` does the same
  without a window.
- **No decompilation needed to play.** The code is recompiled straight from
  your ROM (`tools/ndsrom.py` reads and decompresses it); what the
  decompilation used to add comes from `layouts/soulsilver-us.json`, which holds
  addresses and checksums only. The result is identical to building from the
  decompilation. `setup.sh` remains for working on the game's source.
- **Windows (untested):** the code compiles with MinGW, and the setup window
  supports MSYS2 and copies the needed DLLs next to the game. Not yet tried on
  a Windows machine.

### Known limitations

- Tested on Linux only (Ubuntu 24.04 in a container on Bazzite).
- Only Pokémon SoulSilver (US).
- See v0.1.0 for the rest.

## v0.1.0 — first preview

The first public version. Playable from the start of a new game through the
early routes, towns and gyms; the rest of the game has not been played through
with it yet.

**No ready-made download.** A built program would contain the game's code, so
releases are source only: run `./setup.sh` with your own copy of Pokémon
SoulSilver (US) as described in the README.

### What's in it

- **Static recompilation** of the game's ARM9 code from pret/pokeheartgold's
  build output, running on the melonDS core. Checked against melonDS's
  interpreter instruction by instruction (`--lockstep`).
- **One screen, no switching.** Each situation has its own layout that takes the
  useful parts of both DS screens: the overworld with dialogue, the X menu beside
  the overworld, the bag, party, Pokédex, Pokégear, PC, shops, the intro and the
  starter choice.
- **Widescreen overworld:** the 3D world is drawn across the whole 16:9 view at
  a higher resolution (540–1440 lines, "WORLD DETAIL" in the pause menu); trees
  and buildings at the sides are drawn instead of popping in.
- **Battles across the whole screen**, with the touch-screen buttons as a strip
  along the bottom: FIGHT / BAG / POKéMON / RUN and the four moves, chosen with
  left and right, A to pick, B to go back.
- **60 fps:** in-between frames for the 3D scene, which the game updates 30
  times a second.
- **Controller first:** everything is reachable with buttons; a pause menu (Guide
  button or Esc) holds the settings, save states and fast forward.
- **Runs well:** about 9 ms of a 16.7 ms frame at 2560×1440 on a 6-core desktop
  CPU; the picture is composed on the graphics card.
- **`setup.sh`** installs what is missing, builds the game with the
  decompilation, checks it against the retail ROM's SHA-1 and compiles
  everything in one step.

### Known limitations

- Linux only so far (tested on Ubuntu 24.04 in a container on Bazzite).
  Windows, macOS and Android builds do not exist yet.
- Only Pokémon SoulSilver (US). HeartGold and other regions are not supported.
- Later parts of the game, and some screens (radio, contests, the Pokéathlon,
  wireless features), have not been checked and may show a generic two-screen
  layout.
- The widescreen picture has no edge-marking outlines; battles, menus and the
  intro stay 4:3 apart from the battle sides.
- The recompiled code is not yet faster than melonDS's own interpreter; making
  it so is future work.
