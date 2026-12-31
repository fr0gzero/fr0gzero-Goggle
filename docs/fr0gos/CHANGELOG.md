# fr0gOS changelog

Every fr0gOS change on top of upstream HDZero, newest first. Generated from the `fr0gos2` commit history.

## 13.2 (test build, not flown)

- A third line under 13.1's two: TELL YOUR AI AGENT TO ADD IT TO YOUR GOGGLE FIRMWARE. The three stay for under five seconds after a start, and with the race report

## 13.1 (test build, not flown)

- **ALL CODE FREE ON GITHUB, github.com/fr0gzero** in race mode, at the top of the picture, so that recordings carry it. The letters scramble into place and the address is typed out. It shows for under four seconds after each start, and again with the race report after landing

## 13.0 (test build, not flown)

Claude's 11.6 with the race screens done again, the best of ChatGPT's 12.x, and a lower crosshair.

- **A red line round the next gate.** It draws itself round the sheet, leans with it and carries its name. Before a race only the start gate gets one, with PASS THE START GATE TO START THE RACE
- **Split times at the left.** One line for every part of the race. At a gate its time stops, and the next one starts running under it. Every part is compared with the fastest you ever flew from that gate to this one, whatever order the rest was in: purple is faster, yellow is slower
- **The clock** at the bottom, T+, with a red light. It is there while a race is on and at no other time
- **Through a gate**: two green frames fly past, and its name comes up with a tick and the time. Purple for the best that part was ever flown in
- **The race report** after landing: the way you went, in the order you went, every part, the total and the record for that order. By ChatGPT, from 12.2
- No plates behind anything during a race. Whatever is written makes way for the sheet you are flying at
- **Why a gate did nothing** is in `race_log.txt` now: lost from sight too early, went by too far to the side, or never flown through
- Names can have 13 letters. `name <sheet> <words>` in the room file, or the list at the top of `fr0g_race_ui.c`
- **The crosshair in Doom sits lower**, 12% of the picture's height below the middle instead of 5%, and the shots go there. The tracker still went by a place from before 11.3 when it chose whose wall counts: there is one number for all of it now
- From ChatGPT's 12.1: a sheet search that does the same with less work, a recorder that tidies up when something fails to start, races timed only from pictures a sheet was really read in
- From 12.3: a standing monster's feet stay on the floor while he walks, one behind the bed's post is covered by it, less shake when you hover, stick boxes that redraw only what moved, and the log says whether the HUD was slow itself or was kept waiting

## 11.6 (test build)

- **Race mode: any order of gates is a track of its own**, with its own best times. 16 are kept
- **A gate counts when you fly through the plane its sheet hangs in**, not when you are nearest to it
- At the bottom, only while there is a race: ready, a running clock, the gate coming up and the one you passed, then a flag with your time and the top five
- Gates have names. Disarming cancels the race
- Two doorway sheets hung the wrong way round are noticed and put right

## 11.5 (test build)

- **Analog no longer eats the processor.** HDZero's code started a shell and a program for every reading of the signal strength, eight times a second. Now it is read straight from the chip
- **The camera's picture reaches the tracker through the chip's 2D engine**, with nearly no work for the processor. A few rows are checked against the slow way every time a recording starts
- The motion sensor is read once a second instead of a hundred times, unless head tracking is on
- **The sticks are always on screen**, in a fight too, 30 times a second there and 60 otherwise
- The lap clock runs 60 times a second, twice as often

## 11.4 (test build)

- **The menu asks what you want to do: just fly, Doom, or race.** Just fly is the default
- **The menu has pages**: Doom, race, flight, HUD, screen, recording, goggles, and a status page with card space, volts, heat and the radio. It closes 2.5 seconds after you let go of the stick, half of what it was
- New in there: a flight timer that beeps, an earlier low battery call, crosshair on or off, screen and picture brightness, contrast, colour, fan, recording quality and sound, the goggles' own battery warning
- **Race mode.** Sheet 80 is the start and sheet 81 the finish. Up to twelve more that aren't part of your Doom room are checkpoints, and become your course in the order you fly them. Leave the finish out and passing the start again ends the lap. Every checkpoint shows your time and how far you are ahead or behind, purple is a new best. The five best laps are kept on the card
- The race display is drawn in plain C, straight into the picture, and only where something changed
- **Drawn in step with the screen.** The goggles read which row the display is sending out, start each drawing just early enough, and hand it over right before the next picture begins. `beam 0` in the room file goes back to the camera's beat
- **The tracker takes about half the time**, measured on a model of the processor: whole-number corner work, and the full search in slices
- **Solid monsters in doorways, gaps and under the box**: the voxel models of Cheello's Voxel Doom, when the file for them is on the card. The file isn't part of any download
- **What is on a wall stays on it.** Monsters, weapons, ammo and medikits there are flat pictures with some thickness, in line with the wall from wherever you look
- The colours are no longer copied for black sheets
- The newest HDZero source is in: PAL analog, band switching over ELRS, formatting the card

## 11.3 (test build)

- **The trigger comes back by itself.** The sticks could stop reaching the goggles in the middle of a session, and then the trigger and the weapon wheel were dead until everything was turned off and on. The goggles now notice, restart their backpack chip and write down in `link.txt` what they saw. A damaged message that asks for more room than there is can no longer block or overwrite anything
- **No more bar.** Health, weapon and ammo have a small window each in the bottom corners, and the rest of the picture is free
- Every word of the game is along the bottom now
- **The crosshair sits dead in the middle**, with the game off too. It goes to where the shots go only while a monster or the gun is up, and that place is a tenth of the picture higher than before
- **Monsters stay put when you yaw.** Where they will be by the time you see them was worked out with numbers from an older tracker, and hung back in every turn
- The whole picture goes red round what you look at when you are hit
- As in Doom: bullets and rockets go past fireballs, they no longer knock them out of the air
- MELEE no longer hangs over monsters, they only flash
- Before take-off it reminds you to put the wheel all the way left for the chainsaw
- The picture is ready before its moment comes, and laying it under the HUD takes far less memory traffic

## 11.2 (test build)

- The game has a layer of the display chip to itself

## 11.1 (test build)

- Subtle hit markers, the boss stands on the floor, and the wall sheets are learned while you fly

## 11.0 (test build)

- **The goggles get half their processor back.** With the ELRS backpack on, the thread that listens to it never really waited: it asked again and again, as fast as it could, and took one of the two cores the whole time. That was so in the official firmware too, 9.6.0-rc1 included. Everything else had to share the other core: tracker, game, HUD, recording
- `show.txt` says how busy the processor is, every ten seconds

## 10.9 (test build)

- **Nothing hangs on at the side of the picture.** Once a sheet has gone out at the side, what belongs to it goes too. It used to be guessed at for up to a second and a half. With some lenses it even came to a stop just past the edge
- **Monsters come in straight.** A sheet that has just come into view can be read as tilted two ways, and one time in six the first answer was wrong. Nobody new comes in until it has held still for half a second. On two flights that took the crooked arrivals from 7 to 1
- **"PICKED UP ..." stays whole.** The sheet it was taken from used to cut through the words, over and over
- **The gun is always the one the wheel is on**, a new one too, so the quad's lights always fit it
- The boss and the one before him turn to face you at once
- **Nothing covers the picture any more**: no light round the edges, no blood on the glass, no drawn-on slash. The health on the bar lights up red when you are hit, and what you pick up lights up gold there
- Blood is Doom's own: it flies in an arc, hits the wall and runs down it

## 10.8 (test build)

- **Changing quads no longer freezes the goggles.** Choosing another model on the radio used to stop everything for up to three seconds: two to close the recording, almost one to start the HDZero receivers, one to let the analog picture settle. All of that now happens while the old picture and the HUD carry on, and the screen is only held for the change itself
- **The black flash is about a second shorter.** The display output was switched off and on for every change, even into the mode it was already in: 1.1 seconds without a picture. HDZero at 60 and NTSC use the same mode, so now it stays on
- Starts about two seconds faster: the same needless restart happened twice at power-on
- Closing a recording takes as long as it takes, not always two seconds, and it is written to the card straight away. Pulling the battery right after a flight should no longer cost the end of it

## 10.7 (test build)

- **HDZero after a bad breakup: monsters stand where they belong again.** The goggles' camera input could lose its place when the video broke up. From then on every picture the game got was slid sideways, by a different amount each time, and two out of three were old ones. On one flight that went on for two and a half minutes. The game now puts each picture back and throws the old ones out
- **And it cures itself**: once the video has been steady for two seconds the goggles start a new recording, which resets the input. The recording is right again too, in a second file. It waits if you are in the middle of a fight, and tries less often if it doesn't help
- `tap.txt` says how many pictures were slid and how many were old

## 10.6 (test build)

- **Away from the sheets the goggles stop looking so hard.** After a minute without one it looks about five times a second, before it was more than half of all pictures: the HUD gets that time. It carries on as before once it sees one
- A full 3S goggle pack no longer shows as an empty 4S one in red
- **Air mode and angle / acro show the moment you flip the switch**, on every quad. The goggles know the switches now and don't have to learn them. If the quad doesn't agree within 15 seconds they go back to what it says
- **Old numbers say so**: when an analog quad's own data is more than three seconds old, the telemetry line turns red with its age
- Parts list: 4-1 and 6-1 show the video power they are set to

## 10.5 (test build)

- **Every quad has its own lens and prop guards.** `for <quad> lens ...` and `for <quad> front ...` in `room.txt`; the goggles know which one is flying by its name, and change over by themselves. Everything else stays with the plain `lens` line
- **Analog**: sheets are read by brightness alone (the colours are too coarse to help), and noise costs the finder a lot less. About 30% less work a picture
- When no sheet is in view it looks for one more often. On a recorded analog flight the box was followed in 90% of the pictures it was in, before in 82%
- `corners <sheet> ...` in `room.txt`: a box made by hand is never quite square. Say where its sheets really are and the boss stops jumping when you go round to the next side
- **The boss and the big one under the box are Doom's own sprites again**, all eight sides of them. The voxels are gone
- **DOOM MODE** in the start menu: off is off. No monsters, no guns, no sounds, no crosshair, and nothing looks for sheets
- Music is off until you turn it on in the start menu, and a quarter louder when it is

## 10.4 (test build)

- **Classic Doom guns only**: shotgun, chaingun, rocket launcher, super shotgun, plasma rifle, BFG 9000 and the chainsaw. No wheel over the picture: the bar at the bottom lights up the one you turn to
- **A new way to draw the monsters**, after how Doom itself did it: every column of the picture is a walk down one column of the sprite, whatever the size. True Doom pixels, no in-between ones, straight into the screen. The bigger they are the more it saves
- Monsters are **flat to the wall and face you**, with a little depth at the edges. The boss, and whoever keeps his place under the box, is a **low-res voxel model** made from Doom's own eight views, so you can fly round him. He turns slowly and his shots don't lead you: keep circling
- The same monster at the same place every time. Whoever is on a wall stays there, in the boss fight too. All but the bosses take twice as much
- **They burn.** A white flash, ash, and embers that drift away: nobody lies about any more. They come the same way, out of a teleport fog
- **Chainsaw**: fly into one that staggers and he is cut in two, and the halves go past you on both sides
- **Pick-ups** are taken at one exact distance, with the thunk, the glow and the words in the same picture, always, full or not. Nothing is written under them and nothing appears on top of them
- Monsters and things are back after 10 seconds. **The boss is back a minute after he falls**; the bar counts down to it
- **The start menu**: throttle down, right stick right. THEME, MUSIC, SKILL, BOSS, IDDQD, IDKFA, ENDLESS AMMO, AUTO SHOOT and HUD IN A FIGHT. The start screen says so
- The HUD does less while the gun is up: no sticks, and the numbers fifteen times a second
- **Sheets are found sooner and from further away.** The finder weighs all of a sheet's cells together instead of one by one, copes with shadow and blur, and looks for the small ones in the full-size picture. On a recorded flight it read them in 44% more pictures, without one that wasn't there
- `room.txt`: `fit <sheet> <tall> [<feet> [<right>]]` makes a monster the size of your doorway, `front x y x y ...` keeps your prop guards in front of him
- Out: the railgun, the lightning gun, the weapon wheel, the blue key and the exit door

## 10.3 (test build)

- **A new way to follow the sheets.** Every black-and-white edge printed on a sheet is used, about eighty of them, not only its four corners. Half a sheet at the edge of the picture will do, and a faint or a blurred one. In simulated flights who stands there is off his place by a third of a pixel, not four and a half
- **Monsters can't be bent any more.** They are held up to the camera whole and straight, whatever it does, and nothing makes them move from their place
- **Two walls at once.** Both monsters are drawn, and the one nearest the crosshair is the one you fight
- The game knows how far apart your sheets really hang, and fits the monster to that. The holes for the sheets are in the right place as well
- **Melee**: he flashes yellow, you fly up to him, out comes the chainsaw, and your gun is back a moment later
- You start with the shotgun. Every single sheet on a wall is a place with things: a gun you haven't got, ammo, health when you are low. Kills drop guns too, or ammo for the gun that needs it
- **One of the big ones waits under the box** and always leaves you a gun. He turns slowly, so fly round him: from the side or behind he can't hit you, and he takes up to twice as much
- **Ten kills, and the Cyberdemon comes** (a Baron with the shareware), with three rockets at a time, and his health along the top. Half way down he has to have the saw, and once more at the end
- Rockets fly faster and faster, trail smoke, and are aimed at where you are going. Change your mind and they miss. You can shoot them down
- Whoever stands in a doorway is a size smaller, and nobody who is wider than the door

## 10.2 (test build)

- **Doom's level-complete screen** when you disarm after two kills or more: it melts down over the picture with the counters running up, then a kill report, the map, and your high scores. The picture stays in view below and beside it. Arm, and it is gone
- **Doom's music**: the title tune until you arm for the first time, another level's song every flight, and the level-complete tune in between
- Monsters stay exactly on their spot. They stand on the floor under a single sheet, as big as life, and fit between two sheets without covering them
- Only what stands goes in a doorway, only what flies in a gap in the air
- Sheets 20 and 21, full size on a wall: always a Cacodemon, as big as fits between them (`ring caco 1.5 0 20 21`)
- Monsters are drawn with all of the screen's pixels, twice as fine as before
- Being hit is a red pulse round the edge of the picture. No more cracks
- Glory kills leave the picture clear, and you have to get closer for those and for pick-ups
- Sheet 08 gives you ammo, health and berserk in turn once you have every gun
- The tracker remembers how far apart your sheets really hang
- Out: voxels, nine old HUD themes, lap times and everything nothing used any more

## 10.1 (test build)

- **The boss fight.** While he is there nobody else is. Every other place has a backpack instead: fly within 85 cm of it for a fifth of a second and all your ammo is full, and it's back three seconds later. The cube gives no ammo any more, and nothing appears under it but the boss, and the key at the end.
- **You finish him by flying through him.** Shooting wears him down to his last tenth. Then he staggers and stays that way until you go through him. Shooting a blue orb back at him still staggers him for eight seconds before that, and flying through him then takes most of his health.
- **Monsters no longer lie down when you first see them.** One small square marker can be read as tilted two ways, and the wrong one, once chosen, was never looked at again. The tracker now tries the other tilt in every picture and changes over when it fits better. Averaging over pictures also takes out the half line that analog video jumps up and down.
- Doom's monsters always face you, as in Doom, instead of lying flat along the wall.
- A monster drops nothing for a gun that is full, and nothing says FULL any more. Ammo lying there goes away once that gun has been filled up by something else.
- The sound card stays open while the game is on, instead of being shut and opened again every time a marker went out of sight. That took half a second of a processor core in flight, and swallowed the first sound.
- Without a marker in sight for eight seconds, as when flying outside, the search for one takes less of the processor.
- **A Lost Soul keeps the hole in the door** (marker 04): Doom's own, 22 cm tall, floating in the opening, with 300 hit points instead of 100. Shoot him dead, or shoot him until he staggers and fly through him. He stays where he is and only bites if you come close. With the shareware file it is one of the others.
- **The game's sound is in the DVR recording**, straight from the game, without a microphone. `dvr_sound` in `room.txt` is how loud, 0 = off. If the goggles' own DVR audio is on, they record that instead.

## 10.0

- **It's Doom now.** Monsters, guns, shots, blood, pick-ups, letters and sounds come straight out of the Doom file on the card. The release brings `DOOM1.WAD`, the shareware, which id Software lets anyone pass on: zombieman, shotgun guy, imp, demon and Baron of Hell, who is also the boss. Every monster walks, attacks, dies and is blown to bits like in Doom, and has its own voice.
- **All of Doom II with your own copy**: put `DOOM2.WAD` from the game you own into `AR`, and the whole cast, the super shotgun, the plasma rifle and the BFG are Doom's too. `DOOM.WAD`, `TNT.WAD` and `PLUTONIA.WAD` work as well. The files are only read. Nothing of them is in this program.
- What isn't in your Doom file stays as it was: free art from Freedoom and Xonotic. `voxels 1` in `room.txt` brings Voxel Doom back.
- A new run starts by itself 3 seconds after you get out.
- **The gun matches the wheel from the start.** It used to begin with the shotgun until the wheel was turned, while MK5-1's lights already went by where the wheel was.
- The pinky no longer charges out of the wall. It keeps its place and bites if you come close.
- The spectre is gone.
- **Markers can be any size**: `marker_mm` in `room.txt` says how wide the black square is. The sheets in the release are 190 mm.

## 9.9.1 (test build)

- No more words along the top of the picture. The bar at the bottom shows which guns have had their kill.

## 9.9 (test build)

- **The marker is never covered any more.** The tracker reads the camera's picture with the game already on it, so a monster in front of its own marker used to hide it: lost, gone, seen again, back somewhere else. Monsters, blood, the gun wheel and the red flash now leave a small window open exactly where the marker is.
- **No blinking when the marker corrects the position.** The game used to hide everything for a moment each time.
- **The face in the bar is gone.**
- **The chainsaw can be Doom's own**: put a Doom file you have on the card, in `AR` or at the top. `DOOM1.WAD`, the free shareware, will do. It is only read from the card and is not part of this program. Without one there is a free chainsaw by loafbrr (CC0) instead of the round saw.

- No importer any more. Copy the Voxel Doom download by Cheello (the .pk3, or the .zip it comes in) into `AR` on the SD card. The first start makes the monster pack from it, by itself.
- The monsters are Voxel Doom's and nobody else's: without the download the game stays off and says what to copy. The download is only read, and nothing of it is in this build.

## 9.8.3 (test build)

- Hit markers around the crosshair: white with red ends when a shot lands, all red and bigger when it kills.

## 9.8.1 (test build)

Not flown yet, and not a release.

- The picture moves by a pixel every 16 seconds to look after the screens. The HUD used to draw the whole screen again in one go each time, and froze for about 100 ms. It now does it in thin strips over about half a second.

## 9.8
Not flown yet: tested on a PC.
- Live AR: all nine guns from the start. `start_guns 2` in room.txt goes back to earning them at marker 08.
- Live AR: works with or without a monster pack (`AR/voxels.bin`). Without one, the game's own monsters stand in for the whole cast.
- Live AR: the boss's health bar stays up for 15 seconds after you look away, then the screen tells you where the boss is.
- First version for the original HDZero Goggle. Never run on real ones. The BoxPro version is as new as the Goggle 2's again, and also untested.
- One build makes all three.

## 9.3 to 9.7
Not flown on their own as far as this log knows, all of it is in 9.8.
- Live AR: the Sky Cube game. Kill something with every gun, and the boss comes out under the roof cube. Shoot its blue orbs back at it, ram it, finish it, take the blue key, open the locked door, fly home.
- Live AR: a chainsaw. Fly in close and it cuts by itself. Berserk drops now and then: 12 seconds of one-hit saw.
- Live AR: 16 kinds of enemy, each with its own health, speed and attack.
- Live AR: a dial on the radio picks the gun, with a wheel on the screen. A marker doesn't have to be in view.
- Live AR: reads a trigger and a dial from a stock Betaflight OSD. The ordinary OSD stays on the screen.

## 9.2
Not flown yet: tested on a PC.
- Live AR: lap times. Every opening you can fly through is a gate. Go through two different ones and the clock starts, counted from the first; back through the first is a lap. Top right on the screen, and every lap is added to AR/laps.txt on the card. 45 seconds without a gate ends it. `race 0` in the room file turns it off.
- Live AR: a boss, Freedoom's cyberdemon, for the box on the floor (`box boss ...`). A bar over its head shows what is left. Shots only make it stagger; flying into it finishes it.
- Live AR: new lightning gun. Xonotic's Arc, held at your side, with one thick steady stream of light (Xonotic's lightning picture) into whatever it has got. New sound.
- The crosshair is a small plus of fat pixels with a dot, as in Doom. Its colour is still the battery.
- Live AR: the railgun sits lower, the shotgun's smoke stays lower, and a gun's name is only on the bar: nothing covers the crosshair or what is above it.
- Live AR: sounds for the boss, a gate, a lap and a best lap.

## 9.1
Not flown on its own, all of it is in 9.2.
- Live AR: monsters as big as life. `door` and `stand` in the room file: two sheets above its head, 2 m up, and it stands on the floor under them. `door` ones you can fly through.
- Live AR: two new monsters from Freedoom (BSD), a zombie that shoots back and an imp, with bones under the skin and arms and legs that come off. The big floaters hang at head height.
- Live AR: something big keeps its wounds and its depth right up to the smash; it used to turn into a flat picture under a metre away.
- Live AR: while no marker is in view, camera pictures the search is not going to look at are not copied any more, and after two seconds it looks at every third one. Meant to leave more time for the HUD. Not measured on the goggles yet.

## 9.0
Not flown on its own, all of it is in 9.1.
- Live AR: fly through a monster and you take it with you: big pieces to both sides and over the top, small ones bursting open round you, for three times as long as before.
- Live AR: pieces of a monster in an opening no longer bounce off a wall that is not there.
- Live AR: the guard has less health, 32 instead of 78. Three good shotgun hits and it staggers.

## 8.9
Not flown on its own, all of it is in 9.0.
- The crosshair sits 15% of the picture's height below the middle, and every gun shoots there (AR_AIM_DROP in ar_share.h).
- Live AR: a gun's name comes up above the crosshair instead of on it.
- Live AR: VEHICULAR MANSLAUGHTER, on two lines, instead of ROADKILL.

## 8.8
Flown 25 December 2026, big cubes: the game at 60 a second, the HUD at 33 to 49.
- Live AR: five more guns. Super shotgun (two shells), plasma rifle, lightning gun (holds a monster still while it burns), railgun and BFG, the last four on cells, 200 of them. All eight are there from the start.
- Live AR: picking a gun brings it and the bar up for five seconds, monster or not. The bar is in front of the gun and says its name.
- Live AR: the gun switch has eight places, for a wheel on the radio.
- Pictures from Freedoom (BSD), LibreQuake (BSD, lightning gun) and Xonotic (GPL v2 or later, railgun and its sound).

## 8.7
Not flown on its own, all of it is in 8.8.
- Live AR: monsters you can fly through have markers of their own, "gate" and "over" in room.txt, red sheets in docs/fr0gos/markers. Only those, and the ones on a box, stagger and can be rammed. The ones on a wall just die.
- Live AR: a ram kill happens 35 cm from the camera, it was 85.
- Live AR: the game no longer stops for a tenth of a second when it happens.
- Live AR: reading markers in green takes less time.
- Live AR: each place of the gun switch is a gun again ("weapon_cycle 1" for the other way). On the Pocket the trims and the wheel do the stepping, so the quad's muzzle flash knows the gun too.

## 8.6
Flown 25 December 2026.
- Live AR: monsters stagger at half health, and flash red.
- Live AR: a bit more health for every monster, and rockets do less: three in the middle for an eye or a maw.
- Live AR: 16 shells, 200 bullets and 10 rockets, twice as many as before. Ammo drops for any gun that is less than half full, and now and then for one that is not quite full.
- Live AR: every gun on the bar shows what it has left.
- Live AR: every move of the gun switch is one gun on: up, down, up... "weapon_cycle 0" in room.txt goes back to a place for each gun.
- Live AR: rockets leave a short wisp of smoke instead of a cloud.

## 8.5
Never flown, all of it is in 8.6.
- Live AR: every monster has twice the health.
- Live AR: with 30% left a monster staggers: it reels, flashes yellow and stops shooting for 8 seconds. Fly into it for a ram kill: health, ammo and a score that grows with every one in a row.
- Live AR: marker cubes hold. Two sides in one picture are enough to know where the cube is.
- Live AR: markers are read in green, so sheets in pink or blue ink work. "green 0" in room.txt goes back.
- Live AR: "wall 6 any": a different monster every time, or a pick-up.

## 8.4
Flown 25 December 2026: the bar works, the cube was seen but never locked on to.
- Live AR: one low, straight bar along the bottom instead of the two round panels: ammo, eight gun slots, health and three key slots. It comes up with the gun. The gun in hand is lit; guns that are not in the game yet are grey shadows. The keys are only places for now.
- Live AR: light boxes. A marker cube round a ceiling light, with solid black stuck on white paper, reads by day and by night. Templates in docs/fr0gos/markers. LED bulbs only.
- The lightning gun's picture is from LibreQuake (BSD), the railgun's from Xonotic (GPL v2 or later, github.com/xonotic/xonotic-data.pk3dir).

## 8.3
Flown 25 December 2026.
- Live AR: health, kills, score, ammo and guns on two round panels in the bottom corners, over the prop guards and the front lights. They stay up when the gun changes. "panels" in room.txt: 1 while you fight, 2 always, 0 the old small ones.
- The stick displays are always drawn, in a fight too. The motors and the log go dark there instead.
- Live AR: the muzzle flash is red.
- Live AR: the marker search tries two contrast levels in turn. More markers found in one dark recording, no change in two others.
- Live AR: a monster on a box you can fly round. "cube" in room.txt is a box hanging from the roof with a marker on each side and one underneath, its monster right below it; "box" is the same standing on the floor, with the monster above. The monster turns to look at you. Tested with a simulated camera only (MK5-1's lens, blur and noise). Print sheets: 300 mm, the size that did best there.
- MK5-1: with the quad's lights on police there is no monster game. Nothing else changes on the screen.
- MK5-1's own firmware is 4.7: a gun's light is red, and on police the trigger does nothing to the lights.

## 8.2
- Live AR: the trigger for stock ELRS and stock Betaflight, made over and on by default. Betaflight's own OSD item "RC channels" prints the switches' values, HDZero sends them as text beside the video, and the goggles read the trigger and the gun switch from there and hide the numbers. Three lines in the Betaflight CLI, no modified firmware anywhere. It takes the place of 7.8's way by the OSD profile, which made other OSD items blink out while you fire. The rest of 8.2 is flown (24 December); this trigger has only been tested in simulation.
- Live AR: "osd_trigger 2" in room.txt uses the OSD even when the radio itself is heard, to try it out.
- Live AR: no more game sounds from the goggles' own speaker. The headphone jack still has them.
- 8.1 flown on 24 December: the delay to the screen stays at 2 pictures, and 0 to 3 of 600 are missed.

## 8.1
- Live AR: two new monsters from Freedoom's art, made of cubes like the others, with wounds, limbs that come off, burning and gibs of their own. The skull flies and throws lightning. The guard stands: armour with a skeleton in it, it takes two rockets and throws acid. "skull" and "guard" in room.txt.
- Live AR: a monster can also be moved sideways and in or out of the wall, so that one can stand in a doorway.
- Live AR: health packs. Below 50 health the monsters leave them, and every other time one appears instead of the next monster. The same for ammo when a gun is empty. A pack gives 50.
- Live AR: LOW HEALTH stays on the screen below 30, gun or no gun.
- Live AR: an empty gun gives way to the next one with something in it. The trim's own gun comes back with its ammo.
- Live AR: what a monster leaves is gone a second after it goes off the screen, and a new monster never comes on top of it.
- Live AR: no shadows ("shade 1" brings them back).
- Live AR: steadier. 8.0 still lost one picture in nine, because the screen's refresh has a clock of its own, and its monsters trailed by a picture and a half. The drawing now goes to the screen at the same moment after every camera picture, and carries a number in the corner of the left bar that the recorder reads back: so the goggles know how long it takes to be seen, look exactly that far ahead, and move out of the way of the refresh.
- Fixed: some greys of the ammo crates were see-through.

## 8.0
- Live AR: steadier monsters. They are drawn exactly once for every picture of the camera, always in time for the same refresh of the screen. Before, about one picture in ten came too late: the monster stood still, then jumped.
- Live AR: a better guess of where the monster will be when its picture is seen. It was looking 3.2 pictures ahead for something that takes 2, which made a small quad's shaking bigger. The new one is fitted to two recorded flights. Flown: they shake 20% less, from closer by.
- Live AR: a size and a distance for each monster, "wall 4 eye 0.17 0.34" in room.txt: 17 cm tall, 34 cm under the marker. Its blood, embers and chunks shrink with it, and its fireballs start small.

## 7.9
- 7.8 and 7.9 flown: nothing happened at the markers. The cause was a damaged SD card in the goggles, which switched itself to read-only, so the recorder could not start. The builds were fine: with the card repaired, 7.9 works.
- The trigger for stock ELRS is off unless room.txt says "osd_trigger 1". Without it the OSD text and the radio take the same way through the program as in 7.7.
- A black box in the AR folder: alive.txt (what the goggles see, every few seconds) and crash.txt (where the program died).

## 7.8
- Live AR: a trigger for stock ELRS and stock Betaflight, no modified radio or backpack firmware. A switch picks the OSD profile, the OSD shows its name, and the goggles read that text: OSD_1 nothing, OSD_3 fire, OSD_2 held for a quarter of a second changes gun. Two quick taps change gun too. The name is hidden from the picture. HDZero only; not tried on a quad yet.
- The radio's own channels still come first when they are there. If both are, show.txt says how many milliseconds the OSD is behind.
- The trigger lets go when nothing has been heard from the radio or the OSD for a second. It used to keep its last position.

## 7.7
- Live AR: a dead monster burns away where it hangs. The fire eats it from the last wound outwards, black at the edge and glowing in the cracks, and it goes up in tiny embers that drift, cool and flash out. The skull that hung there and the cloud of cubes are gone. The wounds, the deformation and the limbs that come off are as they were.
- Live AR: a monster killed by a rocket is blown into three big chunks, with bone and ribs in them. They tumble, bleed and burn out.
- Live AR: far less flying about. Pieces that are shot off throw fewer cubes that stay near the wall, no cube gets big in front of the camera, and the rocket's explosion throws 34 small ones instead of 90.
- Live AR: a sound for the fire.
- Live AR: the dark side of a bright cube could come out in the see-through grey. Fixed.

## 7.6
- Live AR: the monsters come apart. Every shot takes cubes out of them where it hits: skin, then meat, then the skull. Hit one place often enough and that piece comes off, a horn, a claw or half a face; halfway to dead they have always lost at least one limb. They are thrown about by what hits them, and they drip.
- Live AR: a dead monster loses its skin from the wound outwards, its skull hangs there a moment with the eye still in it, and falls to bits. The maw ends in a last burst of fire.
- Live AR: the sprite's own fine picture on the faces of the cubes.
- Live AR: two sizes of cubes, "cubes 24" (big) or "cubes 48" (small) in room.txt.
- Live AR: the monsters throw a shadow on the wall behind them ("shade 0" switches it off).
- Live AR: tougher monsters, 18 hits instead of 8: two good shotgun blasts, two seconds of minigun, or one rocket.
- HUD, Retro: what changes in the bars goes straight to the screen, past LVGL. In a model of the goggles' processor and memory a HUD picture costs 1.9 ms, was 3.6. The bars no longer wait for the game.
- HUD: the comparison with the old way of drawing, 15 s after the start, is gone. It could cost a stutter.

## 7.5
- Fixed: in 7.4 the live picture and the HUD went black whenever a monster or the gun was on the screen. The game's own display layer sits on a channel that ignores see-through. The game is mixed into the HUD's picture again, as up to 7.3. Do not fly 7.4.
- Fixed with it: monsters that never got past beaming in. The tracker looks at the same picture as the pilot, so the black screen hid the markers from it.
- The frog's face lights up with the muzzle flash, on the same picture as the gun's own fire: a scowl for the shotgun, a grin for the minigun, a smirk for the rocket launcher (art by Tom). The drawn-on teeth and grins from 7.0 are gone; for a kill or ammo he uses his own frames.
- The frog stays in view while you fight.
- The Like & Sub card waits until the fight is over. It used to land on the health panel.

## 7.4
- Live AR has a layer of its own in the display chip. The game is drawn at 640 x 360 in 16 bits, and the chip stretches it over the live picture. That is an eighth of the screen memory for a picture, the game and the HUD no longer wait for each other, and pictures are swapped between two refreshes. `layer 0` in room.txt goes back to the old way.
- Live AR: the monsters are made of cubes, 24 tall, with real depth.
- Live AR: rocket launcher. The rocket flies to the monster, or to the wall it hangs on, always in 0.42 s, and explodes there. A monster that is hit flies apart into its own cubes. Blood and close shotgun kills throw cubes too.
- Live AR: shotgun, minigun and rocket launcher from the start. Ammo drops only for a gun that is empty. The right trim is always the gun in hand, so MK5-1's LEDs (fr0gOS 4.6 on the quad) match it; the game no longer changes guns by itself.
- Live AR: up to 64 markers. Eight more monsters with four markers each, and a printable pack.
- Live AR: when no marker is in view, the slow search runs on every second picture. 30% less tracker work on a recorded flight, with the same share of it tracked.
- HUD: the stick trails are gone, and only what the stick's dot leaves or moves onto is drawn again. The motors are bars (Retro) or rings (Apex), without numbers or spinning propellers. Everything but the sticks is worked out 30 times a second.
- HUD: while you fight monsters, the sticks, the motors, the frog and the log are out of sight.
- HUD: MK5-1's front lights show when they are on, HIGH BEAMS or POLICE.
- HUD: drawn in 64 KB pieces that stay in the processor's cache. In a model of the goggles' memory a HUD picture costs 3.3 ms, was 8.2.
- hud.txt and show.txt also say how much real processor time a picture takes.

## 7.3
- Live AR: monsters shake about 40% less against the wall and their size pulses about 65% less (measured on a flown recording). The game now follows the spot where the monster hangs, instead of guessing the camera's own place and turn ahead of time.
- Live AR: monsters no longer jump about when the tracker has a busy moment.
- With live AR running, the HUD no longer drags whole screen rows through memory for a thin frame. That made it draw at 13 to 25 pictures a second on the ground in 7.2.
- The whole program is loaded from the SD card at the start, so a busy card should not stall it later.

## 7.2
- Much lighter HUD: only what changed is drawn and copied to the screen, instead of the whole screen for every moving stick dot. In a simulated flight that is 15% of the pixels at 720p. The HUD is drawn as soon as it is worked out, up to 60 times a second.
- Apex: the round gauge and the propellers cost far less to draw. Same picture.
- While the HUD is up, the goggles' own hidden icons and status bar stop being reloaded on every pass, and the processor stays at full speed.
- The whole app is built for the goggles' own processor (Cortex-A7 with NEON).
- Logs are written by a background thread, so a busy SD card can't hold up the drawing. Timings go to AR/hud.txt.
- Slanted letters no longer rely on a full redraw to keep their right-hand edge (fixed in LVGL).
- Live AR: getting hit cracks the visor. The cracks shoot out from the edge, stay off the middle of the view, and heal in about three seconds.
- Live AR: a monster touching the top edge while the screen shift was active could make a picture be skipped.

## 7.1
- Theme menu: while a quad starts up, throttle down and hold the right stick right for a second. Right stick left = Apex, right = Retro. It keeps your pick, and arming shuts it. Retro is the look that was called Arcade.

## 7.0
- The Arcade cabinet is the standard HUD on every quad (HDZero and analog), with the FlatStrap pilot's full act, LAND NOW, radio link rows, the VTX line and the quad's name.
- Crosshair: the smoothed voltage no longer sticks about 95 mV high, so red comes on time. It also recovers faster after a punch.

## 6.9k - 6.9u
- 6.9k-6.9r: crosshair trials (ring drain, Orbit, dynamic plus) and the pixel skull at 3.30 V.
- 6.9s: arm length and colour show charge (3.70 / 3.50 / 3.40 V), the gap shows sag.
- 6.9t: the gap follows the throttle stick through a 60 fps spring; measured sag only scales it.
- 6.9u: 6-1 spec sheet and 3S boot line.

## 6.9j
- Right bar, layout A: BATTERY block (was QUAD); VIDEO graph with its detail row (VTX and FC temps) right under it; RADIO now a column graph like video, with its detail rows under it (rate + ratio | radio power, telemetry LQ + dBm | DYN); stick, then the log; the static parts list last, under a hairline. No label shows twice.
- Goggle PLUG status in small cyan text, clear of the pips (it ran into them in the big numerals).
- Centre dot steps down only after the cell has stayed under the line for 300 ms: a punch no longer flashes the big step.

## 6.9i
- Centre dot morphs are smoother: each step change is a 320 ms cubic ease-in-out with every frame drawn, the shape spins one full turn as it morphs (clockwise going down, back the other way going up, always landing upright), and its size springs in with a small overshoot.

## 6.9h
- Centre dot reworked into five clear steps on the live cell, each its own shape, colour and size: above 3.50 V a small white dot; 3.50-3.40 yellow diamond; 3.40-3.30 orange triangle; 3.30-3.20 big red triangle; under 3.20 V a glowing red skull. Snaps between steps in about 120 ms both ways (0.02 V hysteresis going back up) and drops straight back to the dot when the voltage recovers.

## 6.9g
- Centre dot morphs shape with the voltage as its colour changes, slowly (~350 ms): circle (healthy, white) -> diamond (yellow) -> four-point star (orange) -> warning triangle (red, deep red under 3.30 V with the heartbeat pulse), and back the same way as the cell recovers. A touch bigger through the diamond and star range so the shape reads.

## 6.9f
- No SD card access on the UI thread any more: the learned mode switches and the per-quad records are read and written by a short-lived background thread on a copy. A slow or stuck card could block a file call on the UI thread and freeze the whole HUD for good (4-2, 17 Dec).
- The centre dot never draws outside the buffer LVGL gives it.

## 6.9e
- Centre dot grows as the cell gets low: noticeably bigger at 3.40 V, bigger again at 3.35 V, big under 3.30 V with the deep-red heartbeat pulse. Sag pulses still ride on top and fall back inside half a second.

## 6.9d
- Centre dot is its own battery gauge, not tied to the CELL colour: colour straight from the live cell (white above 3.85 V, through yellow and orange to red at 3.30 V), following within about 60 ms. Small (2.4 px core, dark halo); a sag kicks it big by how deep the sag is and it falls straight back inside half a second. Under 3.30 V: warning - deep dark red with a slow heartbeat pulse. Opacity never flashes.

## 6.9c
- Centre dot: a little smaller (2.4 px core, was 3) and completely steady - no sag swell, no pulse. Its colour only changes once the CELL colour has held for 1.5 s, so a sagging pack flicking the readout between levels no longer makes it flicker.

## 6.9b
- Centre dot: a soft dark halo round it so it shows on any background. It pops in on arm, dims when disarmed, swells slightly with battery sag under load and settles as the cell recovers, and gives one soft pulse when the battery colour steps. Still the CELL colour, still never flashes, 10 px max with the halo.

## 6.9
- Live radio link in the right bar, between the log and the parts list, in the small spec font: LINK (packet rate and telemetry ratio), RADIO (current / max transmit power, DYN when dynamic), QUAD (video channel and telemetry link quality). Rate, current power and telemetry LQ come from ELRS link statistics; the ratio and the max power need the fr0g Pocket ELRS build 6.9.
- Log rows 17 px apart (was 19) to make room.

## 6.8c
- Centre dot back to simple: one small dot (3 px at 720p), the same colour as the CELL readout, steady - no flashing, no ring. Colour changes ease in. Still drawn with true alpha so its edge sits cleanly on the video.

## 6.8b
- Reticle reworked, nothing blinks: a dot in a hairline ring. The ring is the pack (full ring 4.20 V, empty 3.30 V); under load the arc drops to the live voltage and the lost piece hangs on as a faint red sag chunk that melts as it recovers. White, amber when low, red at LAND NOW. Under 3.4 V the dot swells to fill the ring and the ring opens (12 px max), settling as soon as the voltage comes back.
- Touches: arm draws the ring round, SAFE is a dim green ring, mode changes flick a tiny four-tick hit-marker (green on, white off, gold twice for tricks), angle adds level bars, high G blooms the ring, weak link breaks it into turning dashes, crash is a steady amber X.

## 6.8
- New centre reticle (fr0g_reticle.c), never wider than 12 px (18 at 1080). Drawn per pixel with true alpha, so its soft edge sits on the video cleanly: no dark rim, no jaggies.
- States: SAFE (green ring, breathing), armed (white dot, pops in with a lock-on ping), angle (level ticks), link weak (sweeping broken ring), high G (ring opens with the G), battery low (amber pulse), LAND NOW (red/white flash), LAND NOW under 3.4 V (full-size red, beating), crash mode (amber X); pings on arm, disarm, mode on/off, tricks and PBs.

## 6.7m
- LAND NOW centre dot: big (12 px) only while the cell is below 3.4 V; back above 3.4 V it is the small dot, still flashing red.

## 6.7l
- Mode pops (AIR, ANGLE, ACRO) work again: 6.7j's settle-after-switching-quads window checked the clock wrongly and silenced them.

## 6.7k
- LAND NOW fires again on a pack that sags critical on and off (4-1, 1S): it counts time spent critical over the last few seconds instead of needing 1.5 s straight. One punch still can't trip it.
- The centre dot grows from 4 px to 12 px while it flashes red for LAND NOW.

## 6.7j
- LAND NOW (label, pilot, log) only once the pack has read critical for 1.5 s straight, low for 1 s; stays until 3 s better. A punch-out sag no longer trips it.
- Picking another quad on the radio clears the last quad's timer, cell, temperature, modes and learned switch state; 3 s with no mode pops while it settles.

## fr0gOS 6.x

- **2026-12-16** 6.7: one look on every quad - the black Apex - with the FR0GZERO pilot (FlatStrap frames) where the G trace was: blown back on the throttle (over 45 %) or over 1.8 G, launch, crash, warnings, PB; the Cabinet retired
- **2026-12-16** 6.6e: 4-1 Spray removed (4-1 back on Apex); mode pops come from the radio's switches (learned per quad); 5-1 pilot filled in, status line as clean text
- **2026-12-16** 6.6: 5-1 Cabinet - Tom's FrogZero Arcade kit (cabinet panels, pilot over sunset/night/storm scenery, 24 status banners and 8 effects driven by the real state, three pixel fonts with rolling digits, kit meters and icons) with both sticks, the radio/goggle packs and the four little cells fitted in
- **2026-12-16** `447d162` 6.6: 4-1 Spray - Tom's spray kit: letters sprayed along their own strokes with a nozzle mist (only changed characters redone, old paint fades), drips, bars spraying out, icons spraying in, panels sprayed round at boot, four little cells, pips, stick paint dots with mist trails and gate splatters, pops sprayed over the picture
- **2026-12-15** `db73f5b` 6.5: striped hazard frames (crash amber, safe green); 4-2 runs Apex; bigger, livelier sticks; throttle LED flare and punch; 5-1 bigger sticks, comet trails, the four little cells back
- **2026-12-15** `53908eb` 6.4: power cluster (hero cell + radio and goggle pips) in every look; radio battery over CRSF from the fr0gbt EdgeTX script
- **2026-12-15** `41cd459` 6.3: the goggle follows the radio's model (HDZero / analog)
- **2026-12-14** `d209ca5` 6.2: fused race bars - 4-2 Telemetry livery (FRØGZERO brand + handles up top, compact THROTTLE, G trace, both sticks with trails, motor kRPM, cell trend + heartbeat, LQ/VID/FC rows, combat log, specs footer) and 5-1 Arcade Max (no tower; labelled throttle, G trace, both sticks, motor RPM, specs, cell trend + draw, LQ history, FC/VTX temps, combat log, FR0GZERO FPV footer)
- **2026-12-14** `6625338` 6.1: the parked 2.x HUD keeps one frog face - frees room in the app image for 5-1's Arcade frog
- **2026-12-14** `781b716` 6.1: 5-1 Arcade bars (Tom's Frog Zero Arcade kit: animated pixel frog, throttle stack, G bar, motor RPM rows, REC timer, pack cells, link tower, FC chip, mode chips); low cell beats in the pack panel's frame
- **2026-12-14** `c1fe1da` 6.0: parked themes (Gouache, Amber, Arcade, Swiss, Pit, analog, Pinball, Old Navy, Scope) no longer built into the HUD - frees the app image for the Livery fonts
- **2026-12-14** `f18f93d` 6.0: 4-2 Livery - Tom's white/blue/orange race-livery bars with a squared racing italic drawn from the mock-up; throttle arrow, chevrons, G slashes, motor fills, climbing cell readout with heartbeat, link rules, glyph-in mode

## fr0gOS 5.x

- **2026-12-14** `dc0f892` 5.9: low cell = heartbeat on the CELL row (red edge tab + light, lub-dub, quicker as it drops, number beats red); nothing on the picture
- **2026-12-14** `512c93b` 5.8: side bars fill with stripes again - green for disarmed (slow drift), amber hazard for crash mode (crawl)
- **2026-12-14** `cf1801d` 5.7: angle/horizon off pops ACRO MODE ON
- **2026-12-14** `9190851` 5.6: low cell readout rebuilt Overwatch-style (slanted segments + live cell volts under 3.70, bottom-right of the picture); BAT LOW, LAND NOW and Betaflight battery warnings gone
- **2026-12-14** `d153a04` 5.5: no edge light down the sides; glyph pops and BAT LOW back (no pill, no capsule, no countdown)
- **2026-12-14** `2e21af4` 5.4: messages glyph in again (refined decode: jittered lock-on, symbols then letters homing in, dim to bright), centre dot
- **2026-12-14** `28116e0` 5.4: Apex on every quad again (Slab reverted); island and battery capsule a size up
- **2026-12-14** `f779f7d` Revert "5.4: Slab theme for 4-1 (Tom's black-bar mock-up): huge condensed numerals, stripe throttle meter, G bar, ruled motor grid, battery bar, mode | AIR row"
- **2026-12-14** `598cb86` 5.4: Slab theme for 4-1 (Tom's black-bar mock-up): huge condensed numerals, stripe throttle meter, G bar, ruled motor grid, battery bar, mode | AIR row
- **2026-12-14** `364a72d` 5.3: slick layer - crash mode floods the bars and spills hazard light into the picture with corner brackets, calm disarmed edge, red arming flash, island pops, battery capsule (no countdown), glass boot console, glass session report with count-ups and a graph playhead
- **2026-12-14** `0fa5848` 5.2: high-fidelity gauges (SDF LED arcs with glow), tach ring per motor, LED history columns, chip wipe edge
- **2026-12-14** `30a3623` Back to 4.9: revert Fortu (5.0) and the surge edges / horizon bridge / barcode (5.1)
- **2026-12-13** `ddd3af9` 5.1: surge edges (cockpit closes in on acceleration along the camera axis, pulls back on braking), subtle horizon bridge (fisheye model), flight barcode rails + bbdecode.py
- **2026-12-13** `67fe28c` 5.0: Fortu sprites load from the SD card (fr0g/fortu/*.bin) - embedded they overflowed the 8 MB app partition
- **2026-12-13** `909164d` 5.0: Fortu theme for 4-2 (dragon breathes fire = battery, royal banner = signal, court-themed POST); Apex stays on every other quad

## fr0gOS 4.x

- **2026-12-04** `bba005c` 6-1: Lucid FC is an AT32F435 (288 MHz, 384K), not an H743
- **2026-12-04** `518dcdf` 4.9: session report flight graph grows to three lanes: power (throttle + cell), link (video signal + radio LQ, dropouts marked), G (around 1 G, peak marked)
- **2026-12-04** `99ca669` 4.8: analog gets one big stick per column; right bar meets the picture (5 px HDZero, 10 px analog) with its edge stripes, bands and arming light moving with it
- **2026-12-04** `4164515` 4.7: Bloom motor panel, G trace centred on 1 G and scaled to the flight, flight graph in the session report, bigger analog sticks with readouts
- **2026-12-04** `ccdb65b` 4.6: DVR review fixes: fresh pack clears BAT LOW at once, wider right-edge cover on analog, GOG label on the goggle battery, clean log per flight, TOP RPM in the report when there were no spins
- **2026-12-04** `19c13e0` 4.5: right bar reaches 3 px over the black sliver between the video and the column
- **2026-12-04** `76c17e6` 4.5: ANGLE MODE and HORIZON pop ON/OFF like AIR MODE (logged too)
- **2026-12-04** `887791d` 4.4: TOTAL AIRTIME in the session report; BAT LOW stays at least 5 s (and until 5 s healthy); time left on an orange pill that wipes open, digits roll in, a light glints across
- **2026-12-04** `258415d` 4.3: STILL I RISE after 4 s of real flight following a crash (letters rise out of the stripe, float away)
- **2026-12-03** `3cd4a04` 4.2: radio sticks straight from the handset, persistent BAT LOW countdown, LIKE & SUB with GitHub, crisp frog and heart
- **2026-12-03** `55a45e1` 4.1: boot console, like & subscribe card, quiet low battery, crash/disarmed skins, proven recovery, adaptive HUD rate
- **2026-12-03** `b9450f7` 4.0: refinement pass

## fr0gOS 3.x

- **2026-12-03** `0ae62c2` 3.60: crash mode: hazard bands, amber edges, CRASH chip, alert; RECOVERED splash after a turtle flip and takeoff
- **2026-12-03** `0ed7ee1` 3.52: fix HUD flicker: OSD thread could stamp seen_ms after the tick read the clock, wrapping (ms - seen_ms) and dropping 'live' for a frame
- **2026-12-02** `f93b391` 3.51: HUD at 30 Hz and only the on-screen resolution draws (full-refresh goggle was starving: flicker)
- **2026-12-02** `8d32649` 3.50: white text over video with colour stripes, persistent typewriter, G arc replaces RPM arc, FC temperature in the side bar, no FC HOT / MAX G / MAX RPM / BATT LOW / CPU HOT in log, gimbals without prediction, fewer redraws (flicker)
- **2026-12-02** `1f2354b` 3.40: Apex on every quad (analog: small stick pair + stick trace), glyph-decode / typewriter text instead of shadows, predictive stick smoothing
- **2026-12-02** `b89af58` 3.30: smooth anti-aliased stick gimbals: big one-per-side on HDZero (Apex, Old Navy), small pair on analog Scope
- **2026-12-02** `57f198e` 3.21: one low-battery/warning alert for Scope, Old Navy and Apex: over the video, crisp blink, no sidebar overlap
- **2026-12-02** `58fb473` 3.20: Apex theme for 5-1 (F1 telemetry: curved throttle/RPM arcs, motor bars, histories)
- **2026-12-02** `458cee6` 3.11: Old Navy shows Betaflight warnings (crash flip, rxloss, FC hot) under the fuel gauge
- **2026-12-02** `284f252` 3.10: Old Navy theme for 4-2, Scope rework for 4-1: text-only overlays, flashing low battery, spec sheets, no signal bars
- **2026-12-02** `7f64c2d` 3.03: parse compact fr0g v2 telemetry (fast frame 0xF1, name 0xF2)
- **2026-12-02** `c85e6d0` 3.02: local flight clock between slow ELRS frames, int8 RSSI fix
- **2026-12-02** `3dafd55` 3.01: analog with no ELRS telemetry shows a waiting panel with frame counters
- **2026-12-02** `cf8218c` 3.0: trick detector (named tricks with spin rate), flight recap, per-quad records, battery pace, stick ribbons/traces, attitude that wakes up; Pinball theme (4-2), Scope theme (4-1 analog)

## fr0gOS 2.x

- **2026-12-02** `69ac433` 2.18: no-motion Auto Off can't dim/blank the goggles or drop the receiver while a quad is armed
- **2026-12-02** `192c4ac` 2.17: analog quads get the HUD from ELRS telemetry (via the backpack passthrough): Glass Cockpit (7), Blueprint (6-1), Swiss Mono (4-1), Night Vision (others); goggle status in the bars
- **2026-12-02** `c1f45bc` 2.16: goggle status (signal, VLQ, DVR, goggle battery, clock, VTX temp, channel) drawn in the Pit Wall and amber side bars, stock overlay hidden; log cleanup (no FREEFALL, AIR MODE, MODE, LIFTOFF, BATTERY %, SEND IT; IMPACT at 6 G)
- **2026-12-02** `861ac85` 2.15: Pit Wall theme on 4-2 (Swiss Mono parked), flip/loop counter
- **2026-12-02** `f4ee7c7` 2.14: Swiss Mono theme for 4-2 (replaces 16-bit), battery colour ramp on every theme, ground grids no longer scroll
- **2026-12-01** `3f1d8ec` 2.13: analog ratio remembered separately for NTSC and PAL cameras
- **2026-12-01** `297162d` 2.12: analog NTSC/PAL auto-detect follows the signal (fixes PAL cams garbling after 0.5 s on Goggle 2)
- **2026-12-01** `6ad8b75` 2.11 goggle: fix upside-down pitch (Betaflight pitch is nose-down positive); new horizons - teal synthetic vision with a perspective grid, amber wireframe ground, arcade Mode-7 checkerboard floor; floors scroll with throttle while armed
- **2026-12-01** `312ca1e` 2.9: log why the quad disarmed (switch, failsafe, crash, runaway...) from the FC's own disarm reason
- **2026-11-29** `5313f23` 2.8: 16-bit arcade theme for 4-2 - bevelled Mega Drive pixel boxes, hearts for LIFE, COINS/POWER/LINK, QUEST LOG, ENGINES meters, BOOST, pixel LEVEL horizon, snapping stick cursors, arcade warning box, PRESS ARM TO START boot screen, pixel-heart like & subscribe; gouache parked
- **2026-11-29** `0a52c50` 2.7: amber terminal theme for 5-1 - Unifont pixel text, text-mode bars for battery/link/motors/throttle, dashed horizon, scanlines, blinking log cursor, terminal-style warning box (critical flashes inverse), typed boot screen and like & subscribe
- **2026-11-25** `0035e31` 2.6: hold the HUD through 3 s of dropouts (no more blinking side bars), new-pack detection from the packet gap; fr0gOS boot screen per theme (LCARS panel / gouache paper card) with link, battery, attitude and HUD checks until first arm
- **2026-11-23** `6a00559` 2.5: gouache almanac theme for 4-2 - cream paper bars, Latin Modern serif, painted swatches (status, vial, throttle, banner, card), pressed-flower signal, compass-rose sticks, motor pies with turning props, painted horizon orb, 2-line log; theme picked by craft name, teal for the rest
- **2026-11-18** `44d00ca` 2.4: per-motor segment bars (FL FR RL RR, lagging motor goes gold) beside the throttle arm, artificial horizon ball from the FC attitude (second hidden row)
- **2026-11-18** `060a48c` 2.3b: keep colour out of the last 8 px (the goggle's burn-in orbit wraps them onto the left edge), hide the visual beeper '* * * *', map BATT < FULL properly
- **2026-11-18** `09e8553` 2.3: core temp warning only from 78 C, shown as CPU OVERHEAT with the temperature; log adds liftoff, flight-time minutes, battery 50/25%, punch out, freefall, in-flight warnings (no turtle), and a max G / RPM / amps summary on disarm; narrower log font
- **2026-11-18** `d26a5b5` 2.2 Science Teal: craft name + model block, smaller frog, compact battery, 30 s link/amps graph, fading combat log (arm, air mode, mode, impact, send it, link dip, battery), RPM gauge in the LCARS elbow beside throttle, bigger stick gimbals with trails and axis values, plain-English warnings with hints, card once per pack and longer; condensed LCARS fonts (fontgen --sx/--track)
- **2026-11-18** `7f0170e` 2.1: LCARS rework - ARMED/DISARMED, AIR MODE/AIR OFF and flight mode status blocks, LCARS elbow around the throttle, warnings and like & subscribe as LCARS strips (no more blue bubbles), pill battery cells
- **2026-11-18** `73dee64` 2.0d: right-bar labels centred on the bar (bar width wasn't laid out yet at create time)
- **2026-11-18** `f855c74` 2.0c HUD fixes from the first DVR: undo the OSD screen padding (right bar was cut off), keep the frog's pivot when its frame changes, opaque black bars and opaque fills (the goggle keys the OSD over a grey, so semi-transparent fills went grey), dim-coloured unlit battery cells, 3.40-4.15 V gauge, card higher
- **2026-11-18** `1f7889c` 2.0: goggle-drawn warning banner (Betaflight warning text via hidden cells): info/warning/critical styles, critical pulses red with edge glows
- **2026-11-18** `cd7ae81` 2.0 goggle HUD: clean rebuild on upstream main - Mega Drive vertical gauges in the 4:3 side bars, hi-res frog with moods, stick gimbals, like & subscribe pill (goggle-side, 5 s after first arm)
