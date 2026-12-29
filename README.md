# PS5 Wii Lightgun

**Point a Wii Remote at the screen and shoot, on a jailbroken PS5.**

A high-accuracy Wii Remote light gun for jailbroken PS5, based on and inspired by
[Gunmote](https://github.com/gunmotelabs/Gunmote) on Windows.

A small payload reads the Wiimote through a Mayflash DolphinBar, works out where
you are pointing, and feeds that to the console as a controller. The PS5 code is
its own, not Gunmote's, and this project is not affiliated with it.

[![Demo: House of the Dead 2 on a CRT with a Wii Remote](https://img.youtube.com/vi/lsA1IT2Pcyk/hqdefault.jpg)](https://youtu.be/lsA1IT2Pcyk)

**[Watch the demo on YouTube](https://youtu.be/lsA1IT2Pcyk)**

## What works

| | Status |
|---|---|
| Wiimote through the DolphinBar (mode 4) | Tested |
| Four-corner calibration, wrist-roll correction, stray-light rejection | Tested |
| Aim, shoot, coin and start in The House of the Dead 2 (PSFlyCast) | Tested |
| Reload by shooting off screen (with the reload binding below) | Tested |
| Connect the controller on demand (**Home + A**) | Tested |
| On-screen calibration page; crosshair lands where you point | Tested |
| Media profile as a remote (tried with Jelly5) | Tested |
| Idle sleep and wake on a button press | Tested |

Tested on a **PS5 Pro, firmware 14.42**, with a CRT monitor over HDMI to VGA.
Other models and firmware are untried. One player for now.

## My full setup

- PS5 Pro, jailbroken, firmware 14.42
- Mayflash DolphinBar (the "Wii bar"), mode 4, on top of the monitor
- HDMI to VGA adapter from the PS5 to the CRT
- Samsung SyncMaster 753DF CRT monitor (4:3)

The PS5 sends a 16:9 picture, which the CRT shows squashed into 4:3. Calibration
copes, because the calibration page and the game are squashed alike. Flat panels
and other adapters are untried.

## You need

- A jailbroken PS5 with an ELF loader (`elfldr`, port 9021).
- A Wii Remote.
- A Mayflash DolphinBar in **mode 4**, plugged into the PS5 and placed centred
  above or below the screen.
- A computer to send the payload, on the same network.
- For the games: your own emulator, games and BIOS files.

## Quick start

1. Get `ps5-wii-lightgun.elf` from the
   [releases page](https://github.com/scar86/ps5-wii-lightgun/releases), or build it below.
2. Send it to the console with any payload sender you like, for example
   ps5upload (**Payloads → Send payload**) with `elfldr` running on the console,
   or from a terminal:

       socat -t 600 - TCP:<console ip>:9021 < ps5-wii-lightgun.elf

3. Pair the Wiimote with the DolphinBar (press **1 + 2**).
4. **Calibrate:** hold **+** and **−** for 2 seconds. A page opens in the PS5
   browser.
   - Shoot the four targets with **B** (**A** cancels).
   - Try the aim on the practice targets.
   - **+** saves, **−** redoes, **A** discards.
5. Open your game.
6. Press **Home + A** to plug in the virtual controller, and play.

Press **Home + A** again to hand the console back to your DualSense.

Sending a new build replaces the copy already running. If that copy does not
answer, the new one says so and exits: quit with **+ − Home**, then send again.

## Controls

| Action | Wiimote |
|---|---|
| Calibrate | hold **+ −** for 2 s |
| Plug in / remove the virtual controller | **Home + A** |
| Gun profile / media profile | **Home + 1** / **Home + 2** |
| Quit | hold **+ − Home** for 2 s |

To save batteries, the Wiimote's camera and player light go off after 5 minutes
without a button press, and when you quit. Press a button to wake it; in the gun
profile that press does not fire. Set `idle_minutes` in `config.ini` to change the
time, or to `0` to never sleep.

When you finish playing, hold the Wiimote's **Power** button until it turns off.
The DolphinBar's lights then go off too.

Default buttons on the virtual controller:

| Wiimote | Gun profile | Media profile |
|---|---|---|
| Pointer | left stick | not used |
| **B** | R2 | Circle |
| **A** | L2 | Cross |
| **1** | R1 | Square |
| **2** | Cross | Triangle |
| **+** | Options | Options |
| **−** | Mic mute | Mic mute |
| D-pad | D-pad | D-pad |

### Media profile

Use the Wiimote as a remote, for example with Jelly5:

1. **Home + A** to plug in the virtual controller.
2. **Home + 2** for the media profile. **Home + 1** returns to the gun.

**−** works like the mute button on a DualSense. In `config.ini` this button is
still named `create`, although it does not open the Create menu.

Buttons can be changed under `[media.pad]` in `config.ini`.

## Light gun games in PSFlyCast

Tried with PSFlyCast 1.4.7 and The House of the Dead 2 (Naomi arcade).

### Ready-made profile

[`profiles/psflycast-hotd2/`](profiles/psflycast-hotd2/) has both files. Copy them
over FTP with PSFlyCast closed:

| File | Copy to |
|---|---|
| `lightgun-config.ini` | `/data/ps5-wii-lightgun/config.ini` |
| `PS5_DualSense_hotd2_arcade.cfg` | `mappings/` in the PSFlyCast app folder |

Keep a copy of any file you replace. The layout puts the trigger on Cross, coin on
L3 and reload on L2. It is for `hotd2.zip`; other gun games are untried.

### 2. PSFlyCast settings

In the game, press the touch pad and open **Controls**:

- **Light gun aiming:** Left stick
- **Light gun crosshair:** On while you check the aim, then Off if you like
- **Port A** only matters for Dreamcast games (set it to Light gun there)

### 3. Reload

With stick aim the crosshair stops at the edge of the picture, so a shot off the
screen never reaches the game. The ready-made layout binds the emulator's
**Reload** to L2, which PSFlyCast's menus do not offer. To do the same in another
game's layout, change any button and change it back (this creates the file in
`mappings/`), close PSFlyCast, and add a line to `[digital]` with the next free
`bind` number:

    bind13 = 8:reload

| Wiimote | In the game |
|---|---|
| **B** | shoot |
| **A**, or **B** aimed off screen | reload |
| **−** | coin |
| **+** | start |

When you update PSFlyCast by hand, copy the new version **over** the old folder:
your games and BIOS files live inside it.

## Settings

`/data/ps5-wii-lightgun/config.ini`; every line is optional. See
[`config.example.ini`](config.example.ini) for all of them.

| Setting | Default | Meaning |
|---|---|---|
| `picture` | `4:3` | Game picture to calibrate on: `4:3` or `16:9` |
| `window` | `190,225,1540,700` | Where the browser page sits on a 1920x1080 screen (measured on 14.42) |
| `vpad_start` | `0` | `1` plugs the controller in at start |
| `offscreen_reload` | `1` | Trigger while aiming off the picture sends reload (L2) |
| `min_cutoff`, `beta` | `1.0`, `0.01` | Smoothing: steadier or quicker |
| `calibration_page` | `1` | Open the calibration page in the browser |

## Troubleshooting

| Problem | Try |
|---|---|
| "waiting for the DolphinBar" | Set the bar to mode 4 and replug it |
| DualSense stopped responding | **Home + A**, then press the PS button |
| Wiimote does nothing in the game | **Home + A**; if the PS5 asks who is using the controller, pick your profile |
| **B** does not shoot | Trigger must be on Cross, and `b = cross` in `config.ini` |
| Aim is off, or pulls to the centre | Calibrate again; check `picture` matches the game |
| No reload | Do the reload step above |

## How it works

    Wiimote IR camera → DolphinBar (USB) → PS5 payload → virtual DualSense
                                               ↓
                                  calibration page (on the console)

The camera sees the bar's two lights. A four-point fit turns their position into
a place on the game picture, a One Euro filter steadies it, and the left stick
reports that place.

It can also send the pointer over UDP (`udp_host`, `udp_port`) as
`GM1 x y buttons on_screen`, for tools and emulators.

The PS5 does not get a system mouse from it yet. The console supports one,
as [ps5upload](https://github.com/phantomptr/ps5upload) shows; it is on the list.

## Build

Tested on Ubuntu 26.04. Other systems need the same tools under their own
package names; lld 18 or 20 may work but has not been tried.

### 1. Install the tools

    sudo apt install git make wget socat python3 clang clang-21 lld-21 llvm-21

### 2. Get the code and the PS5 SDK

The console's firmware decides which SDK you need. For 14.42 that is commit
`dfcd88c` or newer; release v0.50 is too old. These steps use `ca939c8`, the one
this was developed with.

    git clone https://github.com/scar86/ps5-wii-lightgun.git
    git clone https://github.com/ps5-payload-dev/sdk.git ps5-payload-sdk
    git -C ps5-payload-sdk checkout ca939c8

### 3. Build the SDK, then the payload

    export LLVM_CONFIG=/usr/lib/llvm-21/bin/llvm-config
    export PS5_PAYLOAD_SDK=$PWD/ps5-payload-sdk/dist
    make -C ps5-payload-sdk DESTDIR=$PS5_PAYLOAD_SDK install
    make -C ps5-wii-lightgun ps5

The payload is `ps5-wii-lightgun/build/ps5-wii-lightgun.elf`.

### 4. Send it to the console

With `elfldr` running on the PS5:

    make -C ps5-wii-lightgun run PS5_HOST=<console ip>

### Development

Run these inside `ps5-wii-lightgun`. None of them needs a console:

    make test                     # core, web page and main loop against a fake bar
    make host                     # Linux builds in build/
    make check-ps5 SDK_SRC=../ps5-payload-sdk   # compile check of the PS5 code

`make probe-run PS5_HOST=<ip>` sends a 40-second diagnostic that prints the USB
devices and the first Wiimote reports, also saved to
`/data/ps5-wii-lightgun/probe.log`. Note: `klogsrv`, often used to read kernel
logs, crashed a PS5 Pro on 14.42.

## Roadmap

- Confirm calibration accuracy on more screens
- Start automatically from a payload manager
- Wiimote as a real mouse, for Jellyfin and the browser
- Two players

## Credits

- [Gunmote](https://github.com/gunmotelabs/Gunmote) and Touchmote, for the idea
- [PS5 Control Hub](https://github.com/coru182/PS5-Control-Hub), USB handling
- [mkb-global](https://github.com/rbalage/mkb-global) and FGG-XSense, the virtual
  controller interface
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)
- [PSFlyCast](https://github.com/Press5elect/PSFlycast)

## Related

Own a Sinden or RS3 Reaper gun? See
[extoverflow/ps5-lightgun](https://github.com/extoverflow/ps5-lightgun).

## License and disclaimer

[GPL-3.0](LICENSE). For homebrew on consoles you own, at your own risk. No games,
BIOS files or jailbreak tools are included. Not affiliated with Sony or Nintendo.

## Support

If this brought back those 90s arcade memories, you can
[buy me a coffee on Ko-fi](https://ko-fi.com/scar86). 🕹️
