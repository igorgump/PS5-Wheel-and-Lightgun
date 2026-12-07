# PS5 Wheel and Lightgun 🏎️🔫
### Thrustmaster T598 wheel and Wii Remote light gun on PS5, in games that only accept a controller

> ⚠️ **You are on the `wheels` test branch.** It adds experimental support for more racing wheels and is **not** the released version. For the stable download, use the **[Latest release](https://github.com/igorgump/PS5-Wheel-and-Lightgun/releases/latest)** or the [main branch](https://github.com/igorgump/PS5-Wheel-and-Lightgun/tree/main).

Built on **[OmniPad-PS5](https://github.com/diegobarbosaa/OmniPad-PS5)** by **[@diegobarbosaa](https://github.com/diegobarbosaa)**. This fork adds two things:

- **🔫 Sharpshooter:** a Wii Remote + Mayflash DolphinBar as a light gun in PS1, PS2, arcade and Dreamcast emulators.
- **🏎️ Thrustmaster T598:** play games without wheel support with your wheel, with force feedback.

**➡️ [Download Sharpshooter-PS5.elf](https://github.com/igorgump/PS5-Wheel-and-Lightgun/releases/latest)** (one payload with both the light gun and the wheel)

[![Support me on Ko-fi](https://img.shields.io/badge/Ko--fi-Buy%20me%20a%20coffee-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/igorgump)
*Enjoying it? A coffee helps me keep adding controllers ☕*

> 🧪 **Stable vs test builds:** the **Latest** release is always the tested one. Builds for new controllers are published as **Pre-release** (beta) for testers first, and older releases stay on the [Releases page](https://github.com/igorgump/PS5-Wheel-and-Lightgun/releases) if you ever need to go back.

---

## 🔫 Sharpshooter: Wii Remote light gun for PS5

Point the Wii Remote at the TV and shoot. OmniPad reads where you point from the Mayflash DolphinBar and turns it into a controller the emulator understands.

### Setup
1. Set the **Mayflash DolphinBar to mode 2** (press its mode button until LED 2 lights).
2. Pair the Wii Remote: press the bar's sync button, then the red sync button on the remote.
3. Put the bar above or below the TV and plug it into the PS5.
4. Load **Sharpshooter-PS5.elf** with your payload loader. A notification shows the DolphinBar connecting.

### Three aiming modes
Each emulator reads aiming in its own way, so Sharpshooter has three modes. It starts in **follow** mode.

**To switch: hold 1 and press +** (or −). A PS5 notification shows the new mode. The order is tilt → stick → follow → tilt.

| Mode | How the aim is sent | Use it for |
|---|---|---|
| **Follow** (start) | Left stick moves the game's cursor until it reaches where you point | PS2 games played with a DualShock in **PS5SX2**, **Dreamcast** (RetroArch Flycast) |
| **Stick** | Left stick position = where you point | **RetroArch MAME** (arcade light gun games), **PS5SX2 with GunCon 2** |
| **Tilt** | DualSense motion sensor = where you point | **PSXS5** (PS1 light gun games aimed by tilting the DualSense) |

**Follow mode tips**
- If the cursor stops short of where you point or overshoots, **hold − and press D-pad up** (faster) **or down** (slower). Each press changes the speed by 25% and shows it on screen.
- If the cursor drifts, point at an edge of the screen for a moment. That pushes the cursor into the edge and puts it back in sync.
- Set the emulator's analog deadzone to 0.

### Buttons

| Wii Remote | Follow / Stick mode | Tilt mode |
|---|---|---|
| **B** (trigger) | Cross | R2 |
| **A** | Circle | Cross |
| **1** | Square | Circle |
| **2** | Triangle | Square |
| **D-pad** | D-pad | D-pad |
| **+** | Options | Options |
| **−** | Touchpad (RetroArch: Select / coin) | Touchpad |
| **Hold + for 1 s** | PS button (PS5 home menu) | PS button |
| **1 + 2** | R3 (hold 1 s: PS button) | R3 (hold 1 s: PS button) |
| **1 + +** (or 1 + −) | Switch the aiming mode | Switch the aiming mode |

### Emulator settings
- **PSXS5 (PS1):** switch to **tilt** mode and use the game's light gun option aimed by the DualSense motion sensor. Tested: *Time Crisis*.
- **RetroArch MAME:** switch to **stick** mode. In MAME's input options set joystick **deadzone 0**, **saturation** to the maximum, and **light gun mode: none**, so the gun is aimed by the stick. Tested: *Alien 3: The Gun*, *Virtua Cop* (2 players).
- **PS5SX2 (PS2):**
  - Games played with a DualShock: **follow** mode. Tested.
  - Or set the USB port to **GunCon 2**, bind *Relative Left/Right/Up/Down* to the left stick, and use **stick** mode.
- **RetroArch Dreamcast (Flycast):** **follow** mode.

### Two players
1. Use **two DolphinBars**, each in mode 2 with its own Wii Remote, both plugged into the PS5. Each one becomes its own controller.
2. **Cover one bar's infrared lights with tape** and put the bars next to each other. Both remotes aim using the other bar's lights, so they don't get confused.
3. Log a second PS5 user (or a guest) in on player 2's controller, and set player 2's port in the emulator.

Each Wii Remote switches its own mode.

---

## 🏎️ Thrustmaster T598 wheel as a controller

Many PS5 games (and PS2 games in PS5SX2) only accept a controller. With this payload they accept your **Thrustmaster T598** too: the game thinks it's a controller, and you drive with the wheel and pedals.

| | |
|---|---|
| 🎯 **Steering, pedals and buttons** | Wheel → left stick, throttle → R2, brake → L2, paddles → L1/R1, all face buttons and D-pad |
| 🧲 **Force feedback** | Centering spring and damper on the wheel in every game |
| 💥 **Game rumble on the wheel** | The game's controller vibration is felt in the wheel |
| 🎵 **DualSense haptics on the wheel** | Games that only use haptics also vibrate the wheel |

**Tested:** Star Wars: Galactic Racer ✅ · PS2 games via PS5SX2 (e.g. NFS Underground 2) ✅ · Sonic CrossWorlds ✅ · Fast & Furious Arcade (steering + centering force, no rumble from the game)

Setup: base in **PC mode**. Rotation can be set on the wheel; most arcade games feel better at **270° or 360°**. Details: [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md#%EF%B8%8F-thrustmaster-t598-wheel-as-a-controller).

### 🧪 Other wheels (experimental)

Support for more wheels is being added, even without owning them, thanks to testers. These are **beta** features: they come first as a **Pre-release** on the [Releases page](https://github.com/igorgump/PS5-Wheel-and-Lightgun/releases).

| Wheel | Status |
|---|---|
| **Logitech G29** | 🧪 Beta, not yet tested on real hardware. Set the switch on the wheel to **PS3**. Steering, pedals, buttons and a centering spring. |
| **Logitech G25** | 🧪 Beta, not yet tested on real hardware. Plug it in as usual: OmniPad switches it to full mode (900°, separate pedals) by itself. Steering, pedals, buttons and a centering spring. |
| **Other wheels** (Logitech G923 / G920, Thrustmaster T300RS / T248 / TX / T150 / TMX / TS-XW, Fanatec, Moza) | Not supported yet. When you plug one in, a PS5 notification asks you to share your OmniPad log. |

**🙋 Help add your wheel:** plug it in with the payload loaded, move the wheel, press every button and pedal, then share the file `/data/anypad/anypad.log` (for example with an FTP app) in a [GitHub issue](https://github.com/igorgump/PS5-Wheel-and-Lightgun/issues). The log has what is needed to add the wheel.

---

*Built on OmniPad PS5, the universal controller engine for PlayStation 5 (FW 7.00 – 13.60). Everything below this note describes the original project.*

[![Platform](https://img.shields.io/badge/Platform-ProsperoOS%20%2F%20FreeBSD-003791?style=for-the-badge)](docs/FIRMWARE_1360_GUIDE.md)
[![Firmware](https://img.shields.io/badge/Firmware-7.00%20%E2%86%92%2013.60%20(Relapse)-00b4d8?style=for-the-badge)](docs/FIRMWARE_1360_GUIDE.md)
[![Language](https://img.shields.io/badge/Language-C99%20%2F%20POSIX-f59e0b?style=for-the-badge&logo=c&logoColor=white)](src/)
[![License](https://img.shields.io/badge/License-GPL%20v3.0-blue?style=for-the-badge)](LICENSE)

> ### 🏎️ About this fork
> This is a fork of **[OmniPad-PS5](https://github.com/diegobarbosaa/OmniPad-PS5)** by **[@diegobarbosaa](https://github.com/diegobarbosaa)**. About **99% of this project is his work**. All credit for the engine, the virtual DualSense and the FW 13.60 support goes to him.
>
> **My 1%:** support for the **Thrustmaster T598** wheel, so it works as a controller in games without wheel support (tested on PS5 with *Star Wars: Galactic Racer*). The base must be in **PC mode**. Details: [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md#%EF%B8%8F-thrustmaster-t598-wheel-as-a-controller).
>
> **Force feedback (release v1.0.4-t598-ffb):** a centering spring and damper on the wheel in every game, plus the game's controller rumble played on the wheel (verified in PS5SX2 and *Star Wars: Galactic Racer*) and DualSense haptics turned into wheel vibration (verified in *Sonic CrossWorlds*, experimental).
>
> The T598 controller support was also sent to the official project in [pull request #23](https://github.com/diegobarbosaa/OmniPad-PS5/pull/23). For everything else, use and support the [official project](https://github.com/diegobarbosaa/OmniPad-PS5).
>
> **Sharpshooter (light gun):** a Wii Remote + Mayflash DolphinBar as a light gun in PS1, PS2, arcade and Dreamcast emulators, with three aiming modes (tilt, stick, follow) and two-player support. See the Sharpshooter section at the top.
>
> **Download:** the ready-to-load `.elf` is on the [Releases page](https://github.com/igorgump/PS5-Wheel-and-Lightgun/releases).

> ### ⚖️ Legal Disclaimer & Fair Use Notice
> This is an independent open-source research project developed strictly for **educational, accessibility, and hardware interoperability purposes** (allowing third-party controllers and adaptive peripherals to function on the console).
> 
> - **No Proprietary Code:** This repository contains no proprietary Sony Interactive Entertainment code, no game DRM circumvention, and no cryptographic keys. It builds against the open-source community SDK (`ps5-payload-sdk`).
> - **Nominative Fair Use:** "PlayStation", "PS5", "DualSense", "DualShock", "Xbox", "Nintendo", and any other product names or trademarks mentioned belong exclusively to their respective holders. They are used purely for descriptive and compatibility identification purposes under nominative fair use.

---

## 📌 Motivation & The Origin Story

> 💬 *"Honestly? This whole project started because I was just a guy who wanted his **Machenike G5 Pro Max SE** controller working on his PS5."*

I wanted to play 3-player and 4-player local games on my jailbroken PS5 (running FW 13.60 with `kstuff` and `shadowmountplus`). However, existing community tools either lacked 2.4GHz USB dongle hotplug support or broke on FW 13.60's user profile assignment screen (`0x803B0006`).

**OmniPad PS5** is the result of solving that exact problem: building a low-level C subsystem for jailbroken PlayStation 5 consoles that provides **dynamic 250Hz USB Hotplug** (4ms polling) for 2.4G dongles and wired cables, while safely bypassing the profile assignment block.

---

## 🙏 Standing on the Shoulders of Giants (Credits & Origins)

This project is an open-source consolidation, enhancement, and evolution built directly upon pioneering research and code shared by talented developers across the PS5 homebrew community. Sincere gratitude and foundational credit belong to:

- 🎮 **sinfiltros**: Creator of [AnyPad-PS5](https://github.com/sinfiltros/AnyPad-PS5) — laid the groundwork for `libScePad` virtual DualSense emulation and native Bluetooth HCI/L2CAP research.
- 🔌 **StonedModder / a-ddr**: Authors of [PoorDS4](https://github.com/a-ddr/PoorDS4) and Ghostcontrol — provided vital reference implementations for USB HID parsing, controller wake-up handshakes (Switch Pro, DS3), and asynchronous FreeBSD `/dev/ugen` polling.
- 💉 **MegaCadeDev**: Author of [YetAnotherControllerEnabler](https://github.com/MegaCadeDev/YetAnotherControllerEnabler) — pioneering research into `SceShellUI` ptrace code cave injection to overcome the `0x803B0006` profile assignment screen.
- 🛠️ **ChendoChap, SpecterDev, flatz & ps5-payload-sdk contributors**: Authors of the `ps5-payload-sdk`, `kstuff`, and kernel debugging tools making native C payloads possible.
- 🚀 **LightningMods & etaHEN Team**: For their tireless dedication to the PS5 homebrew ecosystem.

---

## 🏛️ Architecture

```mermaid
graph TD
    subgraph S1["1. Supported Peripherals"]
        USB["2.4GHz Wireless Dongles & USB Cables<br/>(Machenike G5 Pro/SE, 8BitDo, Xbox, Switch Pro, DS4, DS3)"]
    end

    subgraph S2["2. OmniPad PS5 Core (Native C)"]
        HOTPLUG["Dynamic USB Hotplug Driver<br/>(250Hz Polling / 4ms Tick)"]
        NORM["Canonical Input Normalizer<br/>(pad_packet_t & Deadzones)"]
        SLOTS["3-Slot Multi-Device Multiplexer<br/>(Virtual DualSense Pool)"]
        WEB["Web Server & REST API<br/>(Port 8095 - Dark UI)"]
        TCP["Local LAN Testing Socket<br/>(Port 9045 - TCP Stream)"]

        USB --> HOTPLUG
        HOTPLUG --> NORM
        NORM --> SLOTS
        SLOTS <--> WEB
        SLOTS <--> TCP
    end

    subgraph S3["3. ProsperoOS Kernel & ShellUI"]
        KERNEL["libScePad Virtual Device<br/>(Type 3 DualSense)"]
        KLOG["Kernel Log Monitor /dev/klog<br/>(64-bit Device ID Matching)"]
        SHELLUI["SceShellUI Injector<br/>(Code Cave + W^X Safe Interception)"]
        
        SLOTS --> KERNEL
        KERNEL --> KLOG
        SLOTS -.->|On Connect| SHELLUI
    end

    subgraph S4["4. User Gameplay Experience"]
        GAMES["PS5 Games & Emulators<br/>(Native Controller Recognition)"]
        KERNEL --> GAMES
    end
```

---

## 🌟 Key Features

| Feature | Details |
|---|---|
| **Dynamic USB Hotplug (250Hz)** | Plug & play any 2.4G dongle or USB cable on the fly (4ms tick latency). |
| **Bypass Error `0x803B0006`** | Non-destructive `ptrace` code cave in `SceShellUI` respecting W^X protections. |
| **Multi-Player (Up to 4 Players)** | 3 virtual DualSense slots (Players 2–4) + 1 official DualSense (Player 1). |
| **Dynamic Bus Discovery** | Automatically scans `/dev/ugen*.*` nodes across PS5 Fat, Slim (CFI-2000), and Pro (CFI-7000). |
| **Embedded Web Dashboard** | Dark UI dashboard on port 8095 for real-time slot status, battery monitoring, and manual controls. |
| **LAN Test Port** | Inject test frames over TCP port 9045 without needing physical hardware connected. |

---

## 🕹️ Controller Compatibility & Hardware Testing Status (v1.0.4)

> 🔬 **Developer Hardware Testing Disclosure:**
> OmniPad PS5 is maintained by an independent solo developer. Currently, the developer physically owns and tests on a **Machenike G5 Pro Max SE** (2.4GHz USB Dongle & USB-C Cable).
> 
> Support for **Xbox Series X\|S, Xbox One, DualShock 4, DualShock 3, and Switch Pro** was written based on official USB HID/GIP specifications, reference open-source drivers, and automated test suites. Because physical hardware was not on the developer's test bench during initial release, **these decoders are currently considered EXPERIMENTAL**. If you own these controllers, your testing reports and feedback are warmly welcomed to help fine-tune and verify them!

> ⚠️ **Important Connection Notice (v1.0.4):**
> OmniPad PS5 v1.0.4 operates **exclusively via USB ports** (physical USB cables and supported 2.4GHz USB wireless dongles). **Direct wireless Bluetooth pairing through the console's internal antenna is currently in active development for v1.1.0 and is NOT active in v1.0.4.**

| Controller Brand | Supported Connection (v1.0.4) | Hardware Testing Status | Notes |
|---|---|:---:|---|
| **Machenike G5 Pro / G5 Pro Max SE** | Bundled 2.4GHz USB Dongle or USB-C Cable | 🟢 **Verified on PS5 Hardware** | Fully tested & verified in real 3-player gameplay on FW 13.60. Plug & play at 250Hz. |
| **Microsoft Xbox Series X\|S & Xbox One** | Physical USB-C / Micro-USB Cable **OR** 8BitDo USB Adapter | 🟡 **Experimental (Spec-Implemented)** | Decodes GIP `0x20` input & `0x07` Guide packets via wired USB. *(Needs community testing on console)*. |
| **Microsoft Xbox 360** | Wired USB Cable (`045e:028e`) | 🟡 **Experimental (Spec-Implemented)** | XInput wired report parser implemented. |
| **Sony DualShock 4** | Physical Micro-USB Cable | 🟡 **Experimental (Spec-Implemented)** | 64-byte USB HID parser implemented. *(Direct BT in v1.1.0)*. |
| **Sony DualShock 3 (PS3)** | Physical Mini-USB Cable | 🟡 **Experimental (Spec-Implemented)** | USB magic wake packet (`0x03f4`) implemented. *(No Bluetooth)*. |
| **Nintendo Switch Pro** | Physical USB-C Cable | 🟡 **Experimental (Spec-Implemented)** | 3-step USB activation handshake implemented. *(Direct BT in v1.1.0)*. |
| **8BitDo Wireless USB Adapter (v1 / v2)** | USB 2.4G Dongle | 🟡 **Experimental (Spec-Implemented)** | Bridges wireless controllers into USB HID/XInput. |
| **Generic PC USB Gamepads** | Standard USB Cable (HID / XInput) | 🟡 **Experimental (Spec-Implemented)** | Standard 10-byte HID normalization. |
| **Thrustmaster T598 Wheel** | USB Cable, base in **PC mode** (`044f:b696`) | 🟢 **Verified on PS5 Hardware** | Wheel → left stick, gas → R2, brake → L2, paddles → L1/R1. Built-in steering deadzone compensation. Lets wheel-less games be played with the wheel. |

---

### 🔍 Transparent Clarifications: Microsoft Xbox Controllers
To avoid any confusion or unmet expectations, please note the exact state of Xbox hardware support:
1. **Direct Bluetooth Pairing:** **NOT supported in v1.0.4.** Xbox One / Series X\|S controllers communicate via Bluetooth Low Energy (BLE) requiring SMP AES-128 cryptographic pairing over the console's internal radio. This stack is actively being finalized for **v1.1.0**.
2. **Official "Xbox Wireless Adapter for Windows" (Microsoft Dongle):** **NOT supported.** The official Microsoft PC dongle uses a proprietary Wi-Fi Direct / GIP protocol that is not recognized by the FreeBSD/ProsperoOS USB driver.
3. **How to use Xbox Controllers Today in v1.0.4:**
   - **Option A (Wired):** Connect via a **data-capable** USB-C (Series X\|S) or Micro-USB (Xbox One) cable directly to any PS5 USB port. *(Ensure your cable has data lines; charge-only cables will not transmit inputs).*
   - **Option B (Wireless via Third-Party USB Adapter):** Pair your Xbox controller to an **8BitDo Wireless USB Adapter 2** plugged into the PS5. The 8BitDo adapter bridges the wireless signal into standard USB inputs.

---

### ⚠️ What to Expect & What NOT to Expect in v1.0.4

- ❌ **No Direct Console Bluetooth Yet:** You cannot currently put a controller into Bluetooth sync mode and connect directly to the PS5 without a USB cable or USB adapter. (Coming in v1.1.0).
- ❌ **No Gyroscope / Motion Controls:** IMU sensors (accelerometer/gyro) report neutral values. Games strictly requiring motion controls must use the official DualSense on Player 1.
- ❌ **No DualSense Adaptive Triggers / Haptics:** Non-DualSense controllers do not have Sony's proprietary force-feedback trigger motors. Standard rumble is handled natively where supported.
- ❌ **No Multi-touch Touchpad Surface:** The touchpad is mapped as a single digital click (used by games to open maps or menus).
- ℹ️ **Player 1 vs Virtual Slots:** OmniPad emulates **Players 2, 3, and 4** (3 virtual DualSense slots). The primary console user (Player 1) uses the official physical DualSense.

*For full technical details and VID:PID tables, see [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).*

---

## 🚀 Quick Start & Usage Tutorial

> 💡 **Pre-compiled Binary:** You do **not** need to compile anything from source. Download the ready-to-run `OmniPad-PS5.elf` directly from the [**GitHub Releases**](../../releases) tab (**v1.0 Beta Test**).

---

### Step 1: Load the Payload
Send `OmniPad-PS5.elf` to your console using your preferred ELF loader or payload sender.

*(A system notification will appear on the top right of your screen: `OmniPad PS5 v1.0.4 Ativo! Painel: porta 8095`)*

---

### Step 2: Connect Your Controller
- **2.4GHz Dongles & USB Cables (Instant Plug & Play in v1.0.4):**
  Plug your USB dongle (e.g. **Machenike G5 Pro Max SE**, 8BitDo Wireless Adapter) or USB cable (DualShock 4, DualShock 3, Xbox, Switch Pro, etc.) into any front or rear USB port. The 250Hz hotplug driver recognizes it automatically within milliseconds.
- **Direct Internal Bluetooth Wireless (In Development — Planned for v1.1.0):**
  Direct wireless pairing via the console's internal Bluetooth antenna (`bt_hci_usb`) is actively being finalized and will be exposed in the Web UI in the **v1.1.0** update. In v1.0.4, please use a USB cable or a wireless USB adapter/dongle (such as 8BitDo or manufacturer 2.4G dongles).

---

### Step 3: Assign User Profile (Bypassing Error `0x803B0006`)
On firmwares like **13.60** (with `kstuff-1.13-fpkg-dr-test5` & `shadowmountplus v1.7 Beta 4`), profile assignment is automated via safe `SceShellUI` code caves:
1. Press the **PS / Home button** on your controller (or click **"Simulate PS Button"** in the Web Dashboard).
2. The official PS5 profile selection menu will appear on screen.
3. Choose the desired user profile for Player 1, 2, 3, or 4.

---

### Step 4: Live Web Dashboard (Port 8095)
Open the control center from any smartphone, PC, or console browser on your local network:

```
http://<PS5_IP>:8095/
```

- 🎮 **Slot Status:** Real-time visibility of all 4 player slots (connected gamepads and connection types).
- ⚡ **Power Telemetry:** Live power status (`⚡ USB Cable / 5V` for wired controllers and dongles).
- 🔘 **Simulate PS Button:** Remotely trigger the PS button to change accounts or open the system menu.
- 🔄 **Disconnect Slot:** Free any individual slot instantly without unplugging hardware.

---

## 📚 Technical Documentation

- [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) — Detailed controller compatibility and mappings.
- [docs/FIRMWARE_1360_GUIDE.md](docs/FIRMWARE_1360_GUIDE.md) — FW 13.60 architecture, Relapse exploit, and code cave injection details.
- [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) — In-depth breakdown of USB hotplug and virtual pad lifecycle.

---

## 📜 Credits & Acknowledgments

Licensed under the **GNU GPL v3.0**.

Fundamental credits to the community pioneers whose work inspired and paved the way:
- **sinfiltros**: Author of [AnyPad-PS5](https://github.com/sinfiltros/AnyPad-PS5) for the native Bluetooth HCI/L2CAP stack.
- **StonedModder / a-ddr**: Developers of [PoorDS4](https://github.com/a-ddr/PoorDS4) and Ghostcontrol for USB HID decoding and handshakes.
- **MegaCadeDev**: Author of [YetAnotherControllerEnabler](https://github.com/MegaCadeDev/YetAnotherControllerEnabler) for SceShellUI injection insights.
- The **ps5-payload-sdk**, **etaHEN**, and **kstuff** research teams.
