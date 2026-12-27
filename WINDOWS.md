# Playing Carrace on a Windows laptop

**Carrace does not run inside Windows yet.** Its graphics engine is written for
Linux. To play it on a Windows laptop, you start the laptop in Ubuntu (a free
Linux system), then build and run the game there. Windows can stay installed.

These do not work:

| Method | Why not |
|---|---|
| `flutter run -d windows` or `flutter build windows` | The `windows/` folder is an unused template. The game engine is not part of it. |
| WSL (Linux inside Windows) | Its graphics driver does not provide OpenGL ES 3.2, which the game needs. Without the graphics card, the game is far too slow to play. |
| A virtual machine | Not tested. Virtual graphics cards usually have the same problem. |

## System requirements

| | Minimum | Recommended |
|---|---|---|
| Processor | 64-bit Intel or AMD, 4 cores | 8 threads or more |
| Memory | 8 GB | 16 GB |
| Graphics | OpenGL **ES 3.2** with `GL_EXT_clip_control` | Intel Iris Xe or faster |
| Free disk space | 40 GB for Ubuntu, the tools and the game | 60 GB |
| System | Ubuntu 22.04 or 24.04, 64-bit | Ubuntu 22.04 |
| Other | 8 GB USB stick, internet connection, keyboard | |

The game was developed and tested on one computer: Intel Iris Xe graphics,
8 threads, 16 GB memory, Ubuntu 22.04. It runs there at about 35 to 60 frames per
second at 1280x720 with the default settings. The other figures are estimates.

- **Intel and AMD graphics:** the driver comes with Ubuntu. Very old graphics
  chips may not support OpenGL ES 3.2; step 2 checks this.
- **NVIDIA graphics:** not tested. Install NVIDIA's own driver (see
  [Problems](#problems)).
- **Windows laptops with an ARM processor (Snapdragon):** not supported.

## Step 1: Make an Ubuntu USB stick (in Windows)

1. **Back up your important files.** Step 3 changes the laptop's disk.
2. Download **Ubuntu Desktop 22.04 LTS** (64-bit PC) from
   <https://releases.ubuntu.com/22.04/>.
3. Download [Rufus](https://rufus.ie), select the USB stick and the Ubuntu file,
   and press **Start**. This erases the USB stick.
4. Copy the game's source folder to a second USB stick or to cloud storage, so
   you can reach it from Ubuntu.

## Step 2: Check the laptop before installing anything

1. In Windows, hold **Shift** and click **Restart**. Choose **Use a device**, then
   the USB stick. If it is not listed, open the laptop's boot menu at power-on
   (often F12, F9 or Esc).
2. Choose **Try Ubuntu**. This does not change the laptop.
3. Connect to Wi-Fi, open **Terminal** (Ctrl+Alt+T) and run:

   ```sh
   sudo add-apt-repository -y universe
   sudo apt update
   sudo apt install -y mesa-utils
   glxinfo -B | grep -E "Device|OpenGL ES profile version"
   glxinfo | grep -o "GL_EXT_clip_control" | sort -u
   ```

You need to see **OpenGL ES 3.2** and **GL_EXT_clip_control**. The device should
be your graphics card, not `llvmpipe`, which means no graphics driver is in use.

If the check fails on Intel or AMD graphics, the game will not run on this
laptop. On NVIDIA graphics, the check can fail here and still pass once the
NVIDIA driver is installed.

## Step 3: Install Ubuntu

Double-click **Install Ubuntu** on the desktop and choose **Install Ubuntu
alongside Windows**. Give Ubuntu at least 40 GB.

> **Do not choose "Erase disk and install Ubuntu".** It deletes Windows and all
> your files.

If the installer mentions **BitLocker**, Windows has encrypted the disk. Save your
BitLocker recovery key, then follow
[Ubuntu's BitLocker guide](https://ubuntu.com/desktop/docs/en/24.04/how-to/turn-off-bitlocker-in-windows/)
before trying again. You can also install Ubuntu on an external SSD, which leaves
the Windows partition alone.

From then on, a menu at power-on lets you pick Ubuntu or Windows. Do the remaining
steps in the **installed** Ubuntu, not the "Try Ubuntu" session.

## Step 4: Install the build tools

In Terminal:

```sh
sudo apt update
sudo apt install -y git curl unzip xz-utils zip clang cmake ninja-build \
  pkg-config libgtk-3-dev libstdc++-12-dev libegl-dev libgles-dev mesa-utils
```

Install Flutter 3.47.1, the version the game was built with:

```sh
git clone --branch 3.47.1 https://github.com/flutter/flutter.git ~/flutter
echo 'export PATH="$HOME/flutter/bin:$PATH"' >> ~/.bashrc
source ~/.bashrc
flutter doctor
```

`flutter doctor` should show a tick next to **Linux toolchain**. Ignore warnings
about Android and Chrome.

## Step 5: Build and play

Copy the source folder to your home folder and name it `carrace`. Then:

```sh
cd ~/carrace
flutter clean
flutter pub get
flutter build linux --release
./build/linux/x64/release/bundle/carrace
```

The first build needs the internet and can take several minutes. To play again
later, run only:

```sh
~/carrace/build/linux/x64/release/bundle/carrace
```

## Controls

| Key | Action | Key | Action |
|---|---|---|---|
| W A S D / arrows | Drive | C | Next camera |
| Space | Handbrake | V | Next car |
| Q / E | Shift down / up | L | Lights |
| R | Reset to road | G | Autopilot |
| T | Repair | H | Hide HUD |
| B | Horn (hold) | M | Mute |
| P | Photo mode | F12 | Screenshot |
| Esc | Menu: volume, weather, time, graphics | | |

## Problems

| Problem | Fix |
|---|---|
| The game is slow | Plug in the charger. Press Esc and lower the render scale, then the quality. Keep the window small. |
| "cannot create shared OpenGL ES 3.2 context" or "GPU driver lacks ..." | The graphics driver is missing or too old. Run `sudo apt upgrade`, restart, and repeat the check in step 2. |
| `glxinfo` shows `llvmpipe` on an NVIDIA laptop | Run `sudo ubuntu-drivers install`, then restart. If asked to set a Secure Boot password, enter it on the blue screen at the next start. |
| `flutter: command not found` | Close Terminal and open it again. |
| Flutter says the Dart SDK version is too old | Run `flutter --version`. It must be 3.47.1 or newer. |
| CMake reports a different source directory | Run `flutter clean`, then build again. |
| No sound | Press M, check the volume in the Esc menu, then check Ubuntu's sound settings. |
