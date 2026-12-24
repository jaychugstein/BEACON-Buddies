# Changelog

## 0.9.9 (December 24, 2026)

**A smooth, clear catch, from start to finish**
- The catch is now 3 numbered steps, and the screen says what to do at each one: STEP 1 OF 3, HOLD
  STEADY; STEP 2 OF 3, GET READY TO MASH A!; STEP 3 OF 3, MASH A!
- Step 1 is a dot in a circle. Tip the POOM and the dot rolls that way, like a marble. Keep it in the
  circle. It goes by the way you were holding the POOM when the step began and slowly follows you, and
  footsteps hardly move it, so you can catch Buddies on a walk or wandering round a friend's house.
  Swinging it about still scares them off
- Out of the circle, the SCARED bar fills and the progress bar slips back. A slip doesn't lose it: only
  staying out does. Rarer Buddies have a smaller circle and wriggle, pushing the dot about
- Step 1 takes 4 to 7 seconds instead of 13 to 26
- Presses of A in step 2 already count. Tapping about twice a second now catches a common one, and about
  three times a second a legend (it used to take 6 a second, and tapping twice a second caught nothing)
- Pressing A too soon says NOT YET! MASH A IN STEP 3, with a soft "not yet" sound, instead of nothing
- B asks before you run away: press it twice. YOU LET IT GO when you do
- The lights follow the steps: the 6 under the arrows fill up as you go, the 3 by the buttons glow while
  the dot is in the circle and flash with every press of A
- When one gets away, the screen says what would help next time: KEEP THE DOT IN, or TAP A FASTER
- TRY IT: HOLD STEADY in HOW TO PLAY is now the same dot and circle, to practise with

**Catch everything at home**
- A spot no longer goes ALL QUIET after 3 catches, so you can catch every gadget in your house. Each
  kind still turns up once per spot, so your own phone can't be caught over and over
- Your buddies and save are kept

## 0.9.8 (December 24, 2026)

**The radar comes alive while it listens**
- Every gadget it can hear right now is a speck on the radar, nearer the middle the louder it is. The specks
  drift slowly round (it still can't tell which way), and each one answers when the radar's pulse reaches it
- A gadget heard for the first time pops in with a sparkle and a tiny blip, higher for Bluetooth and Zigbee
  than for Wi-Fi. One blip per pulse at most, so a busy street doesn't chatter
- Bars under SEARCHING count what it hears on WI-FI, BT and ZIGBEE, with a dot on the radio it's
  listening to at that moment
- Just before a buddy could turn up, the radar gets eager: it pulses twice as fast with a soft low hum, the
  dots after LISTENING speed up, and a box hops from speck to speck, checking each one
- The lights take turns: the 6 under the arrows flare with each pulse, the 3 by the buttons flare for each
  new gadget and glow brighter and brighter while the radar is eager

**Fixed**
- A buddy no longer turns up the moment you start. The wait for the first one used to start when the game
  opened, so time spent on the title screen counted. Now it starts when you reach the radar, and the
  first one turns up 10, 15 or 18 seconds later, picked at random

## 0.9.7 (December 20, 2026)

- A brand new title screen. The name starts out as empty outlines. BEA lights up, then CON, then a magnifying
  glass slides along BUDDIES and fills in one letter at a time, until it finds somebody hiding in there
- A soft bell for every letter, with a light to match. The tune plays once, then it's quiet
- A moving border of long and short dashes, like a signal going round
- Photos of the game on a real POOM

## 0.9.6 (December 20, 2026)

Both of these came from a player. Thank you!

- LIGHTS in the menu: HIGH, MEDIUM, LOW or OFF. OFF also stops the screen flashing
- The game asks about flashing the first time you open it, before anything has flashed
- No more holding still while you mash A. Only the scan needs you still, so shake it all you like

## 0.9.5 (December 18, 2026)

- Sound works on the POOM. The game never switched the speaker on, so it was silent unless another app already had
- The title plays smoothly from its very start: the radios wait until you start the hunt

## 0.9.4 (December 18, 2026)

- A new title screen with new lettering. The O in BEACON is a big eye: it wakes up, sends a signal down
  the line between the words, and the signal knocks the letters about and wakes the eyes in BUDDIES.
  It keeps looking around and calling for as long as you leave it on, and the lights glow with each call
- The browser test page is simpler: no map, buddies come to you

## 0.9.3 (December 18, 2026)

- WHIRLY can now be found from drones that send their Remote ID over Wi-Fi, not only Bluetooth

## 0.9.2 (December 18, 2026)

**Building it**
- The build script uses the POOM's own memory settings. Without them the POOM's 8 MB of extra memory stays
  off and the game can't hear Wi-Fi
- If your added apps don't all fit, the script makes room and builds again by itself
- The game borrows its memory while it's open and gives it back when you leave: under 5 KB stays in use, not 29

**Fair scores**
- A catch made with the POOM lying on a table gets at most 5 of the 10 steady points
- A catch is saved the moment it's made, so switching off can't undo a bad one

**Tidied up**
- Old unused code and old art files are gone

## 0.9.1 (December 18, 2026)

**Better on a walk, and for new players**
- The radar picks buddies you can actually reach far more often, not ones deep inside a building
- A waiting buddy comes to meet you: the longer it waits, the less close you need to get
- If one wanders off before you meet it, the next comes in 30 to 75 seconds instead of 1 to 3 minutes
- A new player's first 3 catches can come from any gadget, and a miss is followed by another try within 40 seconds

## 0.9.0 (December 18, 2026)

**Holding still**
- The game learns how still you usually hold the POOM while you hunt, and measures each catch against
  that, so it's fair to steady and shaky hands. It remembers between plays
- Rarer buddies need you stiller. Before, the limit was the same for all of them
- The knock from each press of A while you mash no longer counts as moving. Waving it about still does
- TRY IT: HOLD STILL, a new page in HOW TO PLAY, shows live how still you are. New players see it fourth

**Tidier screens**
- GET CLOSER no longer bumps into the signal bar, and messages no longer cut a sentence in half
- The compare screen has more room between its lines
- The words on the radar line up with the signal bar
- Commas and the & sign are easier to read
- Mega sparkles keep off the page number

**The manual**
- A new README, and BUDDIES.md, a book of all 111 buddies with their pictures

## 0.8.0 (December 18, 2026)

**Walking is gone**
- No more walking buddy, step counting, levels or steps. DOWN in MY BUDDIES does nothing now
- Instead, every 8 to 12 catches one of your buddies grows by surprise, picked at random. The first time
  it gets big, the second time it goes mega
- Each buddy has one number, its value, fixed when you catch it
- Buddies that were already big or mega stay that way

**New looks and light shows**
- Big buddies have bold double outlines. Mega ones are lit up solid white, with sparkles
- Growing big: its rarity's colour pulses faster and faster, then one long bright flash. Going mega: the
  same build-up, then a rainbow with white sparks. Each has its own tune
- In MY BUDDIES, big ones glow slowly and mega ones keep their heartbeat

**Clearer screens**
- The radar says CATCH IT! in big letters with PRESS A under the bar, and HURRY! instead of RESTLESS!
- No more signal numbers on the radar or in ITS STORY
- NERVES is now SCARED, and DETECTING CREATURE is now DETECTING BUDDY
- MASH A! stays lit and has a round A button with a pulsing ring
- The compare screen shows SIZE when yours has grown

**How to play**
- New players see three pages: the goal, finding and catching. All 11 are in the menu
- The page about Wi-Fi, Bluetooth or Zigbee that every buddy repeated is now one page here, THE RADIOS
- Friendlier wording

**Test page**
- The map's colours are right again, and a button makes a buddy grow

## 0.7.1 (December 18, 2026)

- The radar says SEARCHING while it waits for the next buddy (it said NEXT BUDDY ON ITS WAY)

## 0.7.0 (December 18, 2026)

**One buddy of each kind**
- MY BUDDIES has one page per kind, from common to legend, instead of a page for every catch
- Kinds you have still turn up. Catch one and you compare the two side by side, then keep yours or
  swap. Swapping asks ARE YOU SURE? first
- Every catch has a value out of 50: signal, steadiness and speed scores, plus its rarity. The scores
  are kept now. More value starts at a higher level and needs fewer steps for each level (700 to 1,000)
- Walking makes a buddy grow: big at 5,000 steps, mega at 15,000. Each one keeps its own steps, so
  switching or stopping a walk loses nothing
- The radar and menu show how many you've found, like FOUND 12/111

**Lights**
- The lights show each buddy's rarity colour as you flip through MY BUDDIES, over twice as bright as before
- Mega has its own pattern: a heartbeat in its rarity's colour
- All the lights match while listening, analyzing and when you scare one. Amber only means it's about to leave

**Fixed**
- Holding still: the game learned the motion chip's resting reading in its first 2 seconds and could
  get it wrong if you were moving, so a still POOM read as moving until it was restarted. It now checks
  every second and puts itself right. It's also a little kinder to hands that shake a bit
- A missed reading from the motion chip no longer counts as being perfectly still
- A level up in the middle of a hunt no longer takes over the lights
- A gadget is named from its clearest message, not its first one. Wi-Fi Pineapples could hardly ever
  turn up before, and keyboards, mice and gamepads often came out as CLICKIT
- Network names only count when they're the name a gadget gives itself
- The radio stays put during a catch, and every press of A counts by when you pressed it
- Holding DOWN in MY BUDDIES no longer flips the walk on and off
- The save has a backup copy. If it can't be read, the backup is used, and the game tells you
- MY BUDDIES shows both arrows, since the pages go round

**Harder to cheat**
- Turning the POOM off and on no longer skips the wait
- Each kind turns up once per place until 10 more catches, so your own phone can't be caught over and over
- A spot that has given 3 buddies rests until 10 more catches (it was 5)

**Also**
- How to play is now 10 pages, with new ones on rarity, value, one of each and walks
- They're called buddies everywhere
- New sounds for the ending, for something found, for a new kind nearby, and for keeping and swapping
- TUMBLY (dryers) and ZIGGLET (smart homes) are redrawn, and 13 others move more
- Saves carry over. Going back to 0.6.1 afterwards starts a new save

## 0.6.1 (December 18, 2026)

- The D's in BUDDIES are now a pair of eyes that still read as D's: white eyeballs with big
  shiny pupils and lids. They land smiling, watch the line draw, look up at BEACON, look at each
  other and smile, look left and right, squint, look down at START HUNT and blink twice
- BUDDIES is taller and the D's are wider to fit the eyes
- A new title intro, paced like PolterPoom's: three tones, BEA short, CON short and BUDDIES long
- Then a line draws left to right under the name in three strokes, one for each note of a new
  little "do du doo", with a soft white blink of the lights on each note
- The lights during the intro are all one colour at a time: white for BEA and CON, a sweep of
  colours for BUDDIES, white again for the line, then the slow rainbow
- How to play is now 8 short pages, each with a title: THE GOAL, FINDING, CATCHING, THE LIGHTS,
  HOW OFTEN, LEVELS, MY BEASTS and GOOD TO KNOW. Clearer steps and no filler, and CATCHING says
  "if you move, it gets scared and runs"
- Checked again before release: every screen for stray pixels and for things touching, every
  piece of text for fit, the 1-pixel gap from the border on every frame, and every scenario

## 0.6.0 (December 18, 2026)

- New name: BEACON Buddies (it was Radio Rascals). THE GAMER menu says BEACON BUDDIES, and the
  build script renames an older RADIO RASCALS or SIGNAL BEASTS entry. Saves carry over, so every
  beast you've caught is still there
- New logo, drawn for this game: BEACON in square block letters on top, BUDDIES in leaning
  letters underneath, still 2 pixels above the middle and clear of the border
- New title intro with all new sounds:
  - BEACON blinks on one letter at a time, each letter popping up with its own short beep and
    a white blink of the lights
  - the word flashes off and on twice like a beacon, with a high double beep and a bright white
    flash of every light
  - BUDDIES hops down letter by letter, each with a two-note chirp and a new colour on the lights
  - a shine sweeps across BEACON with a little sparkle sound, then again every few seconds
  - A START HUNT blinks in once the intro is done, and A starts the hunt at any time, even mid-intro
- Checked again before release: every screen for stray pixels and for things touching, every
  piece of text for fit, the 1-pixel gap from the border on every frame, and every scenario

## 0.5.3 (December 17, 2026)

- 9 new beasts, 111 in all:
  - RASPBY for Raspberry Pi computers (rare), from Raspberry Pi's own Wi-Fi maker codes
  - From Bluetooth's own list of gadget kinds: TOCKY for clocks (rare), SQUINTY for smart glasses
    from other makers (epic), BARKODE for barcode scanners (rare), PLAYPUP for media players
    (rare), HOLLER for microphones, alarms and bells (rare), WAYPUP for GPS pods (epic), TORKY for
    smart workshop tools (epic) and SKYWHALE for aircraft (legend)
- Meta and Snap glasses stay SPECKS and GOGGLY even when they also say they're glasses
- The cheers now run 5, 10, 20 and every 10 kinds up to 110, and the big ending comes at all 111
- No skipping the wait: closing the game and opening it again (without turning the POOM off)
  keeps the wait for the next beast, and a beast that got away, or that you closed the game on in
  the middle of a catch, still rests for 2 minutes
- Holding still works on every POOM: the game learns the motion chip's resting reading while the
  POOM is steady and takes it off. Some motion chips read a few degrees a second of turning even
  when still, which could have made the stay-still part impossible
- Each press of A counts once while you mash, even if a button bounces
- About a third smaller: the beast art is packed and unpacked as it's drawn, so the game takes
  about 110 KB of the POOM's app space instead of about 160 KB. Every frame unpacks to exactly the
  same pixels as before
- The build script prints how much app space is left, and says plainly if the firmware is full
- Checked again before release: every screen for stray pixels, every piece of text for fit,
  memory and save size, and every scenario
- Your save carries over

## 0.5.2 (December 17, 2026)

- A CONGRATULATIONS screen cheers you on when you reach 5, 10, 20 and every 10 kinds up to 100,
  with its own short tune, one firework and rainbow lights. Press A to go back to the hunt. The
  big ending still comes when you've caught all 102
- Your save carries over. Kinds you'd already caught don't replay their cheers; the next one
  you reach plays as normal

## 0.5.1 (December 17, 2026)

- Fixed: the 0.5.0 download held drawings for only the first 56 beasts, so it wouldn't build.
  This one has all 102
- New beast BLINKPAD for Xbox controllers (epic). Newer Xbox controllers have Bluetooth and say
  XBOX in their name, but only while they pair or reconnect. Xbox consoles themselves have no
  Bluetooth, so the POOM can't spot them
- PADDLER is now gamepads and joysticks that aren't Xbox controllers
- SHAPESY (PlayStations) is redrawn. A PS3, PS4 and PS5 can't be told apart, because the maker
  code names Sony, not the model
- Rarity matches how often the gadget really turns up: Wi-Fi that hides its name is uncommon (it
  was rare), and gunshot sensors and Snap Spectacles are legends (they were epic)
- Phones, tablets, laptops, headphones, glasses, scooters, buses, bike and run sensors, heart
  straps and power banks now turn up at quiet spots like a bus stop, as they should
- If the POOM turns off between your last catch and the CONGRATULATIONS screen, the ending now
  plays when you press A on the title

## 0.5.0 (December 17, 2026)

- 101 beasts, up from 56: every kind of product a signal can prove gets its own beast, so a TV,
  a soundbar and a fridge from the same maker are three different beasts. 45 new beasts, from
  TOWERBY (desktop computers) and FRIDGET (fridges) to SWEEPLE (robot vacuums) and REMMY (remotes)
- What a gadget says it is (Bluetooth's own list of gadget kinds) now beats who made it. A maker
  code alone (Google, Samsung, Garmin, Fitbit, Amazon, Bose, JBL, Logitech) still names the maker's beast
- Windows PCs, Xboxes and phones are told apart by Microsoft's own device beacon. Other Microsoft
  messages no longer count as a Windows PC
- Snap Spectacles are their own beast, GOGGLY. SPECKS is now Meta's glasses only
- Chromecast and Fire TV streamers are STREEMO, Roomba setup networks are SWEEPLE, and Tapo cameras are PEEKABOO
- Health and mobility gear (blood pressure, glucose, hearing aids, wheelchairs and the like) is
  left out on purpose
- Catch every kind and the game ends with CONGRATULATIONS, YOU CAUGHT ALL 101 CREATURES!, with
  fireworks, a fanfare and a rainbow light show
- MY BEASTS keeps its count clear of the arrows when you have more than 99 beasts
- Saves from 0.2.0 to 0.4.9 carry over

## 0.4.9 (December 17, 2026)

- The Name it and Learn stats screens are centred between the top line and the keys at the bottom
- Caught shows SIGNAL, STEADY and SPEED one line at a time, so the screen is less crowded.
  A long name you gave a beast drops to the smaller letters so it fits
- MY BEASTS shows the kind's name big, with BIG or MEGA beside the rarity underneath, so long
  names no longer run to the edge. The sparkles round a grown beast stay beside it
- The grown-up screen says two lines the same size, like FITLINGS GREW BIG!, and A OK sits at the bottom left

## 0.4.8 (December 17, 2026)

- MY BEASTS no longer shows a pattern word (PLAIN, SPOTTY, SPECKLED, DOTTY) next to a beast.
  The lines under its name move up to close the gap

## 0.4.7 (December 16, 2026)

- The title says START HUNT next to a round A button that looks like the POOM's own A button
- RADIO RASCALS sits 2 pixels higher, and START HUNT 2 pixels lower

## 0.4.6 (December 16, 2026)

- RADIO RASCALS on the title is 25% bigger, redrawn at the new size so the letters stay sharp
  and none of them touch

## 0.4.5 (December 16, 2026)

- The title has a double border: a second white line just inside the first, with a clear gap
  between them
- The radar and antenna are gone from the title, and so is the CAUGHT count. RADIO RASCALS sits
  in the middle, the same size as before, with A START centred under it

## 0.4.4 (December 16, 2026)

- A new title: RADIO in big square letters like the POOM's own menu titles, and RASCALS in a
  leaning font underneath. RAD, I and O still pop up with their own notes, then RASCALS
- A small radar on the left spins round and sends a ring out from its middle, and a small
  antenna on the right sends waves out both ways, small to big

## 0.4.3 (December 16, 2026)

- The title pops up as RAD, I, O, then RASCALS, each with its own note, and the radio waves
  either side pulse out from small to big
- A legend now waits 50 seconds for you (it was 30), and the other rarities a little longer too,
  so there's time to walk up to a rare one. Every rarity is still harder than the one below it:
  longer to stay still, more nervous, and more presses a second needed to catch it
- Fixed a crash that could happen once the POOM had been on for more than about 24 days
  without turning off
- The README points to the right test page

## 0.4.2 (December 16, 2026)

- The game is now called Radio Rascals, and THE GAMER menu says RADIO RASCALS. Running the new
  build script renames an older SIGNAL BEASTS entry
- A new title screen inside the white border: RADIO RASCALS in clean, bold letters drawn for
  this game, with radio waves either side of RADIO and no beast
- Screens are centred between the top line and the bottom line: the radar circle and its text,
  the catch, reveal and got-away screens, the grown-up screen, and the how to play and learn
  pages, whose text now sits in the middle of the page
- The zip and the scripts have new names: RadioRascals-v0.4.2.zip, rascals-build.sh and
  rascals-flash.sh
- Saves from 0.2.0 to 0.4.1 carry over with every beast, count, name and level

## 0.4.1 (December 16, 2026)

- New signals, each confirmed by the official maker lists (Bluetooth SIG company numbers and the
  IEEE Wi-Fi maker codes): Snap Spectacles (Bluetooth number 03C2) and Luxottica, who make Ray-Ban
  glasses (Wi-Fi maker code 98:59:49), are SPECKS. Sonos speakers over Bluetooth (number 05A7) are
  BOOMBO. Genetec security systems (maker codes 0C:BF:15 and 00:BF:15) are GAZEBO
- Every light now does the same thing at the same moment, so the lights work whatever order
  they sit in: warmer colours and a faster beat mean closer, white flashing means press A, a red
  flicker means it's nervous, and its rarity is its colour
- LIGHT CHECK is gone from the menu, which now has 5 lines
- Nothing on screen touches anything else any more: the radar rings, the catch rings, the
  sparkles, the scan line, the reveal curtain, the naming screen and the menu bar all keep a
  pixel of space, checked on every frame of a full test game
- Learn pages for SPECKS, BOOMBO and GAZEBO say how the new signals are spotted
- The naming screen shows the whole beast beside the letters
- Each new catch remembers the radio it was really heard on, so a beast caught over Wi-Fi says
  Wi-Fi on its learn pages even if its kind is usually heard over Bluetooth. Older catches keep
  showing their kind's usual radio
- Saves from 0.2.0 to 0.4.0 carry over with every beast, count, name and level

## 0.4.0 (December 16, 2026)

- 6 new beasts, 56 kinds in all: EARSHOT (ShotSpotter gunshot sensors), GAZEBO (security
  cameras from Hikvision, Dahua, Axis, Reolink, Amcrest, Hanwha, Lorex, Verkada and others),
  HICCUP (HC-05 and other HC Bluetooth boards), ESPY (DIY ESP32, ESP8266, Tasmota and WLED
  boards), SOCKIT (smart plugs and switches being set up) and SNAPPER (GoPros and DJI cameras)
- PEEPER also spots Vigilant and other licence plate cameras by name, and Flock cameras over
  Bluetooth. TAGLING also spots Google Find Hub tags, Chipolo and Pebblebee. SPECKS checks more
  of Meta's numbers and the Ray-Ban name, but not next to another company's number. FLIPPO also
  spots the Flipper's service codes. SHIELDY also spots Motorola WatchGuard body cameras.
  PEEKABOO also spots Arlo by maker code
- Walks: in MY BEASTS press DOWN to take a beast for a walk. Every 1,000 steady steps it goes up
  a level, up to 50, with a light show and a sound. Shaking and random taps don't count, and
  steps only count while the game is open. A new how-to-play page explains it
- A quiet spot still lets things passing by turn up (phones, earbuds, watches, trackers, cars,
  hotspots), so a bus stop or a graveyard keeps working. Things that stay put still run dry
  after 3 catches
- Saves from 0.2.0 to 0.3.9 carry over with every beast, count and name

## 0.3.9 (December 16, 2026)

- The radar shows how close a beast is, not which way, since the POOM only hears signal
  strength. The sweep line is gone. A pulse ring spreads out with every ping, and the beast's
  blip sits on a ring that closes in as you get nearer, drifting slowly round
- The radar ping gets faster and higher as you get closer
- WARMER and COLDER come from the signal's trend over a few steps, and no longer flicker on a
  jumpy signal
- How to play page 3 says the radar shows how close, not which way

## 0.3.8 (December 15, 2026)

- A beast won't wait forever: a common one waits about 2 minutes, a legend only 30 seconds.
  Near the end it gets RESTLESS (the right lights flash amber and it shuffles), then HURRY!,
  then it wanders off
- Mashing A at the end of a catch can't skip past the catch screen before you see the level
- Messages on the radar cover the whole line instead of cutting words in half
- The radar shows signal strength in dBm, like the learn pages
- B also leaves the got-away and growing screens. The menu and help pages click when you move
- The test page shows how long the beast will still wait

## 0.3.7 (December 15, 2026)

- The lights now work as the POOM's two groups. The left group, under the arrows, shows the
  signal and how far along you are. The right group, by A and B, shows the beast: its nerves
  and its rarity colour
- New LIGHT CHECK in the menu: turns on one light at a time, or all 9 in numbered colours, to
  find where each light sits on the POOM

## 0.3.6 (December 15, 2026)

- New learn pages for every beast: its stats, what the gadget is, how the POOM knew, and how its
  radio works. Press DOWN after a catch, or A in MY BEASTS
- MY BEASTS: LEFT and RIGHT move between beasts, UP renames one
- A new how-to-play page about learning

## 0.3.5 (December 15, 2026)

- A slower, stiller catch: stay still 10 to 20 seconds while it detects the beast, then 3 to 6
  seconds while it analyzes it. Rarer beasts take longer
- Moving makes it nervous (a NERVES bar). Too much and you scare it away
- Catching is harder for rarer beasts: more time, but each press counts for less and moving
  drains the bar
- The radar no longer gives away how rare it is: you find out when you analyze it
- Colour lights for each rarity, a bigger catch party, and new sounds for detecting, analyzing,
  showing itself, catching and scaring it
- Nothing on any screen comes within a pixel of the white border (checked by the tests)

## 0.3.4 (December 15, 2026)

- WHIRLY redrawn as a drone seen from above, with four spinning rotors
- No more hats, caps, bows, flowers, horns or party hats: each catch keeps its own pattern and
  the way it faces

## 0.3.3 (December 15, 2026)

- Simpler, clearer beasts: RODGIE, LINKLE, ECHOWL, HOTPUP, ROOKOO, RINGLET, TICKLET, BEEKON,
  PEEKABOO, PEDALO, GALAXO and PEEPER lost their fussy detail

## 0.3.2 (December 15, 2026)

- Redrawn beasts: SHIELDY is now a police badge, WHIRLY a proper quadcopter, HACKLE a pineapple
  in sunglasses, SNIFFLE a phone, GARMOOSE a sports watch and SHAPESY a cleaner console
- Body patterns are softer: no more stripes, slants or zigzags, and patterns keep clear of
  outlines, eyes and mouths

## 0.3.1 (December 15, 2026)

- Redrawn beasts: NETTLE, SPECKS, WHIRLY, FITLING, BOOMBO, GOTCHU, PEEPER, SHAPESY, PEDALO,
  BLIPPET and CLICKIT

## 0.3.0 (December 15, 2026)

- Five rarities: common, uncommon, rare, epic and legend
- Epic beasts: PEEPER (licence plate cameras), FLIPPO (Flipper Zeros), WHIRLY (drones) and
  SPECKS (Meta smart glasses)
- Every catch gets a level from 1 to 50, from its rarity, the signal when you caught it, how
  still you held and how fast you filled the bar
- The catch screen counts up the level and shows what made it
- MY BEASTS shows each beast's level
- Saves from 0.2.0 carry over

## 0.2.0 (December 15, 2026)

- 50 beasts, up from 21, redrawn at 32 by 32 pixels with three frames each
- Every catch has its own look: a pattern, sometimes a hat, and which way it faces
- Printers and TVs are now different beasts (INKLET and TELLYVIS)
- A beast is only named when its signal says for sure what it is; anything else is BLIPPET
- New kinds by maker code and service: Ring, Sonos, Roku, eero, Peloton, PlayStation,
  Nintendo, Tesla, Wyze, Axon, Garmin, Fitbit, Samsung SmartTag, Tile, Google, Amazon, Meta,
  Bose and JBL, Logitech, Microsoft, drones (Remote ID), Flipper Zero and more
- One beast at a time, with a one to three minute wait between them
- Only some gadgets have a beast inside
- Places run dry: 3 catches near one router, then it's quiet until 5 are caught elsewhere
- MY BEASTS: flip through your newest 150 catches and rename any of them
- No set number to collect
- Fixed: Fitbit used the wrong maker code
- Fixed: stray letters could show up in wrapped text

## 0.1.0 (December 15, 2026)

First playable version.

- 21 beasts from Wi-Fi, Bluetooth and Zigbee signals, each with three animation frames
- Four levels of rarity: common, uncommon, rare and legend
- Radar with a heat bar, WARMER and COLDER, and fox-hunt lights
- Catching: hold still while it locks on, then mash A
- Beasts grow BIG at 5 caught and MEGA at 15
- Every beast gets its own name, and you can give it a nickname
- Index of 21 with a detail page for each beast
- Progress saves on the POOM
- Its own sounds and light patterns for every event
- Listens only, and stores no network names or device addresses
