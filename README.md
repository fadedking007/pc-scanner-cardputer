# PC Scanner for Cardputer

![PC Scanner: navigation, car dashboard and PC monitor running side by side](Pictures/banner.webp)

### Turn your Cardputer into a working car dashboard and a live monitor for your PC.

**[⬇ Download PC-Scanner-Cardputer.zip](https://github.com/fadedking007/pc-scanner-cardputer/raw/main/PC-Scanner-Cardputer.zip)** · [Install it in 3 steps](#install) · [Everything it does](#beamng-dashboard) · [Project Zomboid](#project-zomboid) · [The keys](#the-keys) · [What's new](#whats-new)

Made for the **M5Stack Cardputer Adv**. Got a Flipper Zero? There's a [version for that](https://github.com/fadedking007/pc-scanner) too.

## Drive with it

Get in a car in **BeamNG.drive** and it wakes up by itself. It shakes when you launch, leans in the corners, and gets slammed around when you crash. Hit something hard enough and **the screen cracks**. Set the car on fire and **the screen burns too**.

| Launch it, crash it | Wreck it, and the screen cracks |
|---|---|
| ![A drive in BeamNG: launching, crashing and following the map](Pictures/demo.webp) | ![Three crashes crack the screen more and more, then a reset fixes it](Pictures/cracked-screen.webp) |
| Speed, revs, gears and a shift light, straight from the car | Harder hits make bigger cracks. Reset the car and the glass is new again |

| Set it on fire | Sink it |
|---|---|
| ![The engine blows, the car burns, and then it explodes](Pictures/on-fire.webp) | ![Water rises over the dashboard, with bubbles](Pictures/under-water.webp) |
| A pop when the engine breaks, flames when it burns, and a big bang when it explodes | The water rises as the car goes under, with waves and bubbles |

| Smoke and leaks | Real navigation |
|---|---|
| ![Coolant, oil and gas drip down the screen, then the engine smokes](Pictures/leaks.webp) | ![Driving a route with two stops](Pictures/navigation.webp) |
| Coolant, oil and gas run down the screen until they're gone | It copies the route from the game's own map and guides you there |

| Gauge cluster | Brakes that cook |
|---|---|
| ![Accelerating through the gears, then letting off the gas](Pictures/gauge-cluster.webp) | ![Brakes heating up until they're critical](Pictures/brakes.webp) |
| Boost, oil, water, fuel and horsepower, all moving live | Every corner's temperature, from normal to hot to critical |

| Feel the g-forces | Break it, get a code |
|---|---|
| ![G-force meter, with a crash](Pictures/g-force.webp) | ![Clearing car codes one at a time, then all at once](Pictures/car-codes.webp) |
| With a graph, and your hardest crash | Real-looking trouble codes for what's broken on the car |

**Eight screens** to flip through while you drive:

![The eight dashboard screens, in order](Pictures/dashboard-screens.png)

## Survive with it

Play **Project Zomboid** and your Cardputer turns into a survivor's gadget. It opens by itself when you load in, and leaves when you quit.

| Your body, wound by wound | What you're doing |
|---|---|
| ![Health, hunger and thirst, how you feel, and a body with its injuries](Pictures/zomboid-body.webp) | ![Reading a skill book, with the page and the time left](Pictures/zomboid-doing.webp) |
| Hunger, thirst, moods, and every injury with its bandage | The page you're on in a book, and about how long is left |

| A map that follows you | A weather app |
|---|---|
| ![A map that follows the player, with a car and a note on it](Pictures/zomboid-map.webp) | ![The weather now and for the next four days](Pictures/zomboid-weather.webp) |
| Your notes and your car, and only places you've already found | The weather now, the next four days, and when the storm hits |

| Smart Swap | GG! |
|---|---|
| ![You get hurt while reading, the light flashes red and it shows the wound, then it goes back](Pictures/zomboid-swap.webp) | ![Zombies killed, damage, bandages, distance and level ups](Pictures/zomboid-recap.webp) |
| Get hurt and it jumps to the wound and flashes its light, then goes back to what you were doing | Kills, damage, bandages, miles, pages and level ups when you quit |

[All of it, and how to turn it on](#project-zomboid)

## Watch your PC

No game? It's a live monitor for your PC, with trouble codes like a car's OBD2 reader. Start any game and it switches to game mode by itself.

| Your PC, live | Game mode |
|---|---|
| ![Starting up, then the gauges, temperatures, system page and graphs](Pictures/your-pc.webp) | ![A game running, and the recap after it](Pictures/game.webp) |
| Temperatures, usage, graphs, and codes with fixes | Temperatures while you play, and a recap when you quit |

## Make it yours

![The six color themes](Pictures/colors.png)

**6 color themes**, **8 sound packs**, and **10 map styles** with hills and water:

![The ten map styles](Pictures/map-styles.png)

## Install

1. Download **[PC-Scanner-Cardputer.zip](https://github.com/fadedking007/pc-scanner-cardputer/raw/main/PC-Scanner-Cardputer.zip)** and unzip it.
2. Plug the Cardputer into your PC with a USB cable, and switch it on.
3. Double-click **INSTALL**.

It puts PC Scanner on the Cardputer, and sets up the PC program and the mods for BeamNG and Project Zomboid. **It replaces what's on the Cardputer now**, and asks before it does. The SD card is left alone. Other ESP32 boards look the same to Windows, so unplug those first.

Windows may warn you about the file, because it isn't signed. If you're happy to run it, click **Run**, or **More info** and then **Run anyway**. The installer and the PC program are plain text, so you can read them first.

**If it won't start**, hold the **G0** button while you plug it in, then run INSTALL again.

**If it says "no temp" for the CPU**, turn on [real temperatures](#real-temperatures).

**For Bluetooth**, unplug the cable. In Windows, go to **Settings > Bluetooth > Add device**, pick **PC Scan Card**, and type the number that the Cardputer shows. You only do this once. It uses the cable whenever that's plugged in.

<details>
<summary>Without the installer</summary>

`Files/cardputer_full.bin` is the whole thing in one file. Write it to address `0x0` with esptool or another ESP32 flashing tool. You still need the PC program for it to show anything: that's `Only the PC program` in `Extras`.

</details>

## The keys

| Key | |
|---|---|
| Arrows ( `;` `.` `,` `/` ) | Move around |
| `Enter` | OK. Hold it to clear a code |
| `esc` or `Del` | Back |
| `1` to `8` | Jump to a screen |
| `B` / `Z` / `P` | BeamNG, Zomboid or PC screens |
| `L` | Laptop battery |
| `S` | Sound packs |
| `C` | Colors |
| `V` | Map style |
| `0` | The Cardputer's battery |
| `M` `-` `=` | Mute, volume |
| `[` `]` | Brightness |
| `H` | Shows the keys on the screen |

## How it works

![BeamNG sends readings to your PC, your PC sends everything to the Cardputer, and your key presses go back](Pictures/how-it-works.svg)

## BeamNG dashboard

It shows up by itself while BeamNG is open. Press up and down to switch screens, or `1` to `8` to jump to one.

- **Two tachometers** with speed, gear and warning lights. They shake when you accelerate hard, and get slammed around when you crash.
- **Lean and bumps.** The whole dash moves with the g-forces: to the outside in corners, up on the brakes, and it bounces when you land. Low, med, high or off, in the settings under **BeamNG**.
- **Shift light** set to each car's real redline. It flashes faster as you get closer to the limiter.
- **Speed limit** of the road you're on. The sign flashes when you're speeding.
- **G-force meter** with a graph and your hardest crash.
- **Car codes** for what's broken. Clear them one at a time or all at once. They come back after 2 minutes unless you fix the car.
- **Timers** for 0-60 and the quarter mile.

### Gauge cluster

- **The big dial** has the revs, with speed, gear and horsepower in the middle.
- **Around it** are water temperature, oil temperature, boost and fuel, with engine load, exhaust temperature and torque in the corners.
- **Boost** is exactly what the game says, and goes below zero when you let off the gas. It's N/A if the car has no turbo or supercharger.
- **The small dial** at the bottom left is oil pressure. BeamNG doesn't have that, so it's worked out from the revs, how hot the oil is, and oil leaks. The oil gauge blinks if it gets too low.

### The map

It turns with the car and zooms out as you go faster. Press `V` to go through the ten styles. The hills, water and ground come from the map you're driving on.

### Navigation

Set a destination on BeamNG's own map (press M in the game), like you always do. Your Cardputer copies that route and guides you there. There's nothing to set up.

- **The route** is a thick line on the mini map, with a flag at the end. The map zooms in for each turn.
- **The next turn** is at the top, with a sign, the distance, and a second sign if another turn comes right after it.
- **Your progress** is in the corner: a bar, the distance and the time left.
- **Wrong turn?** It says when you're off the route or going the wrong way. BeamNG finds a new route, and the Cardputer follows it.
- **Stops** on the way are shown too, if the route has them. BeamNG's map only sets one destination, so those come from missions or other mods.
- **On the other dashboard screens**, a small sign shows up when a turn is close. It can make a sound too.

In the settings, under **BeamNG**, **Turn alerts** is for the small sign and the sound, and **Route opens map** (off at first) switches to the map by itself when you set a new destination.

### Brake temperatures

One box for each corner of the car, in °C: front left (FL), front right (FR), rear left (RL) and rear right (RR).

- **NORMAL**, **HOT** gets an orange edge and a warning sign, and **CRITICAL** turns the whole box red. You pick where hot (200 to 450 °C, 300 at first) and critical (500 to 1000 °C, 600 at first) start, in the settings under **BeamNG**.
- **On the other dashboard screens**, a small warning shows up when a brake is critical. **Brake alerts** turns that off, or adds a sound.
- **They're the game's own numbers**, the surface of the disc or drum. That's what decides when brakes fade, and it jumps up quickly when you brake hard.
- **A few vehicles don't track brake heat.** Then it's worked out with the same formula the game uses, from the braking force, wheel speed and airflow, with a typical brake for that wheel size. Those numbers have a **~** in front, and the title says *estimated*.
- Trucks with more wheels show the hottest one of each corner. Boats and other things without brakes just say so.

### Speed limits and the shift light

![Passing the speed limit, then the redline](Pictures/speed-limit.webp)

The sign shows the limit of the road you're on. It starts flashing 5 mph over, faster the more you speed, and stays dark from 20 mph over. The shift light flashes from close to the redline, faster towards the limiter.

### Cracked screen

The Cardputer's screen breaks along with your car. A small bump does nothing, a hard crash leaves a big crack, and every new hit adds to it. Reset or repair the car, or get in another one, and the cracks are gone. The numbers stay readable, even in a total wreck.

It's only a picture, your real screen is fine. Turn it off with **Cracked screen** in the settings, under **BeamNG**.

### Fire, water, smoke and leaks

What happens to the car also happens to the Cardputer's screen:

- **Engine breaks:** a quick pop with flying pieces, and then it smokes for a while.
- **On fire:** flames come up from the bottom, higher when more of the car burns.
- **Explodes:** one big explosion over the whole screen, when the game shows its big fireball.
- **In the water:** it rises as more of the car goes under, with waves and bubbles.
- **Smoke:** when hot parts smoke, or the oil gets too hot. Steam is lighter, for an engine that's overheating.
- **Leaks:** coolant drips on the left, oil in the middle and gas on the right. They stop when there's nothing left.

Everything comes from the game itself, and a reset clears it all. Each kind has its own switch in the settings, under **BeamNG**: **Fire on screen** (also the explosions), **Water on screen**, and **Smoke and leaks**.

### After you play

You get your top speed, distance, cars used, resets, crashes and longest jump. Every drive is also saved in `%LOCALAPPDATA%\PC Scanner\BeamNG_drives.txt`.

## Project Zomboid

**To turn it on**, run INSTALL, then open **Mods** in the game's main menu and turn on **PC Scanner**. For a save you already have, turn it on in that save's own mod list too. After that it opens by itself. If it doesn't, press left or right until you see it.

Press up and down to switch screens, or `1` to `7` to jump to one:

- **Survivor:** health, hunger, thirst and tiredness, and what needs doing first. Press Enter for endurance, pain, stress, panic, boredom, sadness, sickness, temperature, wetness and load, and again for your moods.
- **Body:** every injury, such as bleeding, cuts, bites, burns, fractures, glass and infected wounds, and whether the bandage is dirty. Press Enter to go to the next injured part.
- **Doing:** the title and page of what you're reading, or what else you're busy with, with about how long is left. Also the time, your kills and how long you've been playing.
- **Weather:** now, the next four days with highs and lows, and when the next rain, snow or storm starts or ends, in game hours. A day gets a rain icon if it rains for 3 hours or more. It's the plan that the game already made, so it's a bit of a cheat. It's in °F, and you can pick °C with **Temps in** in the settings, under **Zomboid**.
- **Map:** the streets around you, your notes from the game's map, and your car. Enter zooms, and hold Enter to look around with the arrows.
- **Skills:** levels, and how far you are to the next one.
- **Checklist:** hold Enter to tick something off. To write your own, right-click the orange gauge near the clock and pick **Zomboid checklist...**.

### Smart Swap

It starts on **Doing**, and jumps to what matters most when something happens. The light on your Cardputer flashes too:

| What happened | It shows | Light |
|---|---|---|
| You're bleeding, until you bandage it | Body, on that wound | Red |
| A new wound | Body, on that wound | Red |
| Low health | Survivor | Red |
| Hungry, thirsty, tired or low on stamina | Survivor | Yellow |
| Panic, pain, sickness, stress, cold and other bad moods | Your moods | Purple |
| Heavy rain or a storm starts | Weather | Blue |

After 15 seconds it goes back. If a few things happen at once, the worst one goes first. Pick another screen yourself, and it goes back to that one from then on. It never jumps right while you're pressing buttons, or while you're on one of the PC screens.

Turn it off with **Smart Swap** in the settings, under **Zomboid**. **Flash light** is only for the light.

### After you play

When you close the game, the **GG!** screen has your kills (with your record), damage taken, lowest health, wounds, bandages, panics, deaths, how far you walked and drove, pages, meals, things crafted, sleep, and the skills that went up. Press down for the next page. It counts from when your Cardputer is connected. Every game is also saved in `%LOCALAPPDATA%\PC Scanner\Zomboid_games.txt`.

### Good to know about Zomboid

Warnings for low health, hunger, thirst and tiredness are in the settings, under **Zomboid**. You pick the limits, and whether you get a sound.

**Which version?** It's made for **Build 42.13 or newer**, and won't show up in Build 41.

| How you play | Does it work? |
|---|---|
| Single player | Yes |
| Hosting for friends | Add the mod to your server's mod list |
| On someone else's server | Only if that server has the mod. The server decides which mods are allowed |

**What it leaves out on purpose:** places you haven't found, zombies, where other players are, and whether you caught the zombie infection, because the game hides that too. If the game doesn't share something, it says N/A.

It's new, and has only been tried a little in the real game so far. Please [say how it goes](https://github.com/fadedking007/pc-scanner-cardputer/issues).

## The PC side

### Your PC

- CPU and GPU temperature and use, memory, disk, network, and graphs. The colors go from green to red as things get hot or busy.
- **Trouble codes** such as *P0217 CPU overheating*, with a fix you can start from the Cardputer. Hold Enter to clear a code. If the problem is still there, it comes back later, and serious ones come back within an hour.
- Optional warnings that flash, make a sound or show a message. You pick the limits.

| A warning | A sleeping graphics card |
|---|---|
| ![A warning: CPU too hot](Pictures/warning.webp) | ![The graphics card falls asleep, and its last temperature and use stay on the screen](Pictures/gpu-asleep.webp) |

Many laptops turn the graphics card off when nothing needs it. Then it has no temperature, so you see that it's asleep, with the last temperature and use from when it was on.

### Laptop battery

![The battery filling up, with the time until it's full, and its health](Pictures/laptop.webp)

On a laptop there's one more screen, right after **System**. Press right until you see it or press `L`. Press Enter for the second half.

- How full it is, about how long until it's full or empty, and how many watts go in or out.
- How healthy the battery is, how much it holds compared to when it was new, and its charge cycles or voltage.
- How long it's been plugged in or unplugged, and how much it gained or lost since.
- It also tells you when it's plugged in but not charging, or when the charger is too weak to keep up.

The time left is an estimate. It goes by the last few minutes, so it changes when you start a game. Not every laptop shares everything, and what's missing is left out. A desktop doesn't get this screen.

### Real temperatures

Windows doesn't let normal programs read the CPU's own sensor. On many desktops, the one it does share is made up and never changes. PC Scanner spots those, and says "no temp" instead of showing a wrong number.

**To get the real one:** right-click the orange gauge near the clock, pick **Real temperatures...** and click **Turn on**. That sets up **PC Scanner Temps**, which comes with it. Windows asks for permission once, because it downloads and installs the [PawnIO](https://pawnio.eu) driver. After that it runs in the background and starts with Windows. You can turn it off in the same window. It's new, so please [say so](https://github.com/fadedking007/pc-scanner-cardputer/issues) if it doesn't work on your PC.

**Already use another program?** PC Scanner finds these by itself while they're open:

| Program | What to turn on in it |
|---|---|
| [Core Temp](https://www.alcpu.com/CoreTemp/) | Nothing |
| GPU-Z | Nothing |
| LibreHardwareMonitor | **Options > Remote Web Server > Run** |
| HWiNFO | **Shared Memory Support** |
| MSI Afterburner | **CPU temperature**, in its Monitoring settings |
| AIDA64 | **Shared memory**, under External Applications |

It also reads the sensors of some HP and Dell office PCs. The **Temp** line on the start-up screen shows which one it's using.

### Game mode

It opens by itself once you're really playing, and gives you a recap when you quit. A game that's just open in the background doesn't count, and neither does the Roblox home screen. While you play, warnings never cover the screen: you only get a few letters in the title bar or a small blinking "!".

## Colors, sounds and the rest

### Colors

Press `C` to pick one of the six. They're in the picture at the top.

### Sounds

Press `S` for the sound packs: Classic, Munich, Wolfsburg, Stuttgart, Tokyo, Detroit, Arcade and Space. They're all made from scratch, so none of them are copies of a real car's sounds. In there, `E` plays them, `T` turns the blinker sound on or off, and `X` the extra sounds. `M` mutes everything.

### Screen savers

![Screen savers](Pictures/screen-savers.webp)

After 10 minutes without touching the PC's mouse or keyboard, a screen saver comes on, and 5 minutes later the screen goes dark. There are five to pick from, or turn it off.

### Battery

Press `0` to see how full the battery is, what it's using, and about how long is left. It only charges with the switch on the side set to **ON**. The time and the current are estimates.

### Settings

![Going through the settings](Pictures/changing-settings.webp)

Nearly everything can be changed or turned off on the Cardputer itself:

- **Screen:** brightness, dark screen, screen saver, startup screen
- **PC and games:** °F or °C, how long cleared codes stay away, game mode
- **BeamNG:** mph or km/h, speed limit, turn alerts, shift light, shakes, cracked screen, fire, water, smoke and leaks, lean and bumps, coordinates, brake limits
- **Warnings:** which ones, at what limit, and how they show up

> **Sensitive to flashing lights?** The shift light flashes 2 to 5 times a second. The speed limit sign flashes up to 5 times a second when you're speeding. An explosion flashes once. In Zomboid, the light flashes twice a second when something happens, unless you turn off **Flash light** under **Zomboid**. Turn off **Shift light**, **Speed limit** and **Fire on screen** in the settings, under **BeamNG**, and **Crash shake**, **Tach shake** and **Lean and bumps** if moving pictures bother you.

## Updates

![An update on the Cardputer](Pictures/update.webp)

PC Scanner checks this page for a new version every time your Cardputer connects with the cable, and once a day if it stays connected or uses Bluetooth. When there is one, your Cardputer asks if you want it. Say yes and it updates the PC program, the mods and the Cardputer. It shows every file as it goes by, with whether it changed, and how far along it is. Your settings stay. Restart the game afterwards if it was open.

To look for one right away, right-click the orange gauge near the clock and pick **Check for updates now**. Nothing is installed without asking. To turn that off, untick **Check by itself when plugged in** in the same menu.

## What's new

| Version | |
|---|---|
| **8.6** | Updates show every file and how far along it is, like on the Flipper |
| **8.5** | The warning light at the top has its own room now |
| **8.4** | A battery screen for laptops: time until it's full or empty, watts and health |
| **8.3** | The Zomboid forecast is right now: it showed rain on too many days. Temperatures in °F there, unless you pick °C |
| **8.2** | The time left while exercising in Zomboid is right now |
| **8.1** | Smart Swap for Zomboid: jumps to what matters and flashes the light. Zombies killed and more on the GG screen |
| **8.0** | Project Zomboid: health, injuries, books, map, skills, checklist and a weather forecast |
| **7.8** | Looks for updates every time you plug it in |
| **7.7** | Fire, explosions, water, smoke and leaks on the screen, when they happen to your car |
| **7.6** | Fixes updating: after 7.5, the app on the Cardputer or Flipper was never offered its update |
| **7.5** | The screen cracks when you wreck your car, until you reset it |
| **7.4** | The first version on this page |

## What you need

- An M5Stack **Cardputer Adv** and a USB-C cable that carries data.
- Windows 10 or 11.
- For the dashboard: BeamNG.drive 0.32 or newer.
- For the survivor screens: Project Zomboid Build 42.13 or newer.

**How well tested is it?** It's new. The USB side has been used on a real Cardputer Adv. Bluetooth, the gauge cluster's numbers, and the hills and water on the map have passed their tests on a computer, but haven't been tried much for real yet. Please [say how it goes](https://github.com/fadedking007/pc-scanner-cardputer/issues).

**A Cardputer and a Flipper Zero on one PC?** Use this download for both. Its PC program works with either, and `I have a Flipper Zero too` in `Extras` puts the matching app on the Flipper. Running the installer from the Flipper's page afterwards would take the Cardputer part out again.

## Something not working?

Open an [issue](https://github.com/fadedking007/pc-scanner-cardputer/issues) and say what happened and what you were doing. It helps to add `%LOCALAPPDATA%\PC Scanner\PC_Scanner_log.txt`. It has your PC's name in the first line, so take that out if you'd rather not share it.

## Good to know

- **Speed limits and the mini map** come from the roads that BeamNG's traffic uses. Some dirt paths are missing, and the limits may not match the signs in the game.
- **Navigation** uses the route that BeamNG picked. The turns are worked out from the shape of the roads, so an odd junction can get an odd sign. The time left goes by the speed limits.
- **Crashes** in the BeamNG recap are a guess, based on sudden jumps in damage.
- **Car code numbers** are matched to BeamNG's damage by hand. They're for fun, not for fixing a real car.

## Is it safe?

- The installer needs no admin rights, and your readings never leave your PC and Cardputer.
- **PC Scanner Temps** is the one exception, and it's off until you turn it on. It needs admin rights and the PawnIO driver, because Windows guards the CPU's sensor. The part with those rights runs from Program Files, where ordinary programs can't change it, only reads sensors, and never uses the internet after the setup. The setup gets the driver from its official page and checks that it's the right file. The code is in `Source/PC Scanner Temps`. Windows may say "unknown publisher", because the app isn't signed.
- It uses Espressif's own tool, `esptool`, to write to the Cardputer. It's the official file from [version 4.8.1](https://github.com/espressif/esptool/releases/tag/v4.8.1).
- Apart from that driver, the only thing it uses the internet for is updates. It gets them from this GitHub page, checks that the download matches, and always asks first.
- The Cardputer can only ask the PC for seven things: restart, open Storage, Power or Battery settings, open Task Manager, stop the program, or install an update. A restart needs a long press.
- To notice games, it asks Windows for the file name of the program in front. It never touches the game itself. For Roblox, it also looks in Roblox's own log on your PC for lines about joining and leaving a game.
- For the screen saver, it asks Windows how many seconds ago the mouse or keyboard was used. It never sees what you type.
- The BeamNG mod only reads values, including the route on the game's map. It never changes your route, your car or the game. It sends them to your own PC, not over the network.
- The Project Zomboid mod only reads too. It writes what it sees to one small file on your PC, in the folder that the game gives to mods. It doesn't change the game's files or your save.

## To remove it

Double-click **UNINSTALL**. That takes the PC program and the mods off your PC. To put something else on the Cardputer, use M5Burner. Anything you put on it replaces PC Scanner.

## What's in here

| | |
|---|---|
| `INSTALL.bat` | Sets everything up |
| `UNINSTALL.bat` | Takes it off your PC again |
| `Extras` | Install just one part, put it on the Cardputer again, or add a Flipper Zero |
| `Files` | What the installer uses |
| `Source` | The code for the Cardputer app, the two game mods and PC Scanner Temps |
| `Tests` | Checks that run before every new version |
| `LICENSES` | The licenses of what it's built with |

## Build it yourself

You need [ESP-IDF](https://github.com/espressif/esp-idf) 5.4. In `Source/Cardputer app`, run `idf.py build`. The `core` folder is the same code as the Flipper version. The BeamNG mod is the `lua` and `mod_info` folders in a zip.

## Credits

- Letters from [Roboto](https://github.com/googlefonts/roboto-classic) (SIL Open Font License), and icons from [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0).
- The settings for the screen and the sound chip come from M5Stack's [M5GFX](https://github.com/m5stack/M5GFX) and [M5Unified](https://github.com/m5stack/M5Unified) (MIT).
- Built with Espressif's [ESP-IDF](https://github.com/espressif/esp-idf) (Apache 2.0). The installer comes with [esptool](https://github.com/espressif/esptool) 4.8.1 (GPL 2.0 or later), unchanged. Its source is on that page.
- PC Scanner Temps reads the sensors with [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) (MPL 2.0).
- Idea, design and testing by fadedking007. The code was written by Claude, an AI made by Anthropic.

This is a fan project. It isn't made by or connected to M5Stack, Espressif, BeamNG or The Indie Stone.
