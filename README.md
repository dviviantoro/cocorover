# CocoRover, powered by FikraKit

A phone-driven robot for elementary pupils, and the web page that guides them: build it, name it,
load the program from the browser, and drive it.

| Model | What it does | Extra parts |
|---|---|---|
| **CocoRover Basic** | Drives forward, back, left and right | none |
| **CocoRover Premium** | Basic, plus a face on a screen and a voice | 0.96" SSD1306 I2C OLED (4 pins), MAX98357A amplifier, 4 ohm 3 W speaker |

Pupils choose the model on the first page. The same program serves both models.

## Publish (once)

GitHub compiles the firmware and publishes the page with it built in. No install is needed.

1. Create a new **public** repository on GitHub.
2. In **Settings > Pages**, set **Source** to **GitHub Actions**.
3. Upload these files to the `main` branch, keeping the same paths:
   - `index.html`
   - `cocorover/cocorover.ino`
   - `cocorover/face.h`
   - `cocorover/page.h`
   - `cocorover/voice.h`
   - `.github/workflows/build.yml`

   `.github` is a hidden folder. If it does not upload, use **Add file > Create new file**,
   type `.github/workflows/build.yml` as the name, and paste the contents.
4. Open the **Actions** tab and wait for **Build and publish CocoRover** to turn green
   (use **Run workflow** if it has not started). The run shows your page address.

Updating an older repository: upload all the files above again, including `build.yml`.
The old `robot_c3_hotspot` folder can be deleted.

## Use

The page opens in Bahasa Indonesia. The **Indonesia / English** buttons switch the language.
It has four missions: **Build**, **Name it**, **Load program** and **Drive**.
Loading the program needs Chrome or Edge on a computer, with internet.

The **Drive** mission shows two QR codes for the phone's camera: the first joins the robot's Wi-Fi,
the second opens the control page. They can be printed as a sticker. The page remembers the name,
PIN and model in that browser. For the next robot, press **New number and PIN** in mission 2.

## How a phone connects

No hotspot or router is needed. Each robot makes its own Wi-Fi.

1. Join the robot's Wi-Fi (`CocoRover-...`) with its 8-digit PIN, or scan QR code 1.
2. The control page pops up. If it does not, open `cocorover.local` or `192.168.4.1`.

Each robot accepts one phone at a time. The phone has no internet while joined; if the page
does not open, choose to stay connected and turn off mobile data.

The name and PIN are not stored in the repository. A robot loaded without them (for example from
Arduino IDE) is called `CocoRover` with PIN `12345678`, and is Premium if a screen is attached.

## Premium wiring

| Part pin | Goes to |
|---|---|
| OLED VCC | ESP32-C3 3V3 |
| OLED GND | GND (module OUT-) |
| OLED SDA | GPIO10 |
| OLED SCL | GPIO8 |
| Amplifier VIN | 5 V after the switch |
| Amplifier GND | GND (module OUT-) |
| Amplifier BCLK | GPIO0 |
| Amplifier LRC | GPIO1 |
| Amplifier DIN | GPIO3 |
| Speaker | amplifier + and - |

## Use your own voice

The robot's sentences are in `cocorover/voice.h`, made with a computer voice. To use recordings:

1. Record each sentence (under 3 seconds) and name the files `id_hello`, `id_play`, `id_thanks`,
   `id_hooray`, `id_excuse`, `id_bye`, and the same with `en_`. WAV, MP3 and M4A all work.
2. On a computer with Python 3, numpy, ffmpeg and espeak-ng:
   `python3 tools/make_voice.py --record my_recordings`
   (espeak-ng is only needed for sentences you did not record).
3. Upload the new `cocorover/voice.h`. GitHub rebuilds the page.

## Power

One 18650 cell and one charger + 5 V step-up module power the whole robot.

- Pick a module with 5 V output of at least 2 A, battery protection, and OUT+ / OUT- solder points.
- The switch sits between OUT+ and the robot. Keep it off while charging or while USB is plugged in.
- Some modules (for example IP5306 boards) turn their output off when little current is drawn.

## Notes

- Boards with a CH340 or CP2102 chip: in `build.yml`, change `CDCOnBoot=cdc` to `CDCOnBoot=default`.
- The build uses Arduino ESP32 core 3.3.12. The firmware has not been checked against 4.x.
- In Arduino IDE, choose **Partition Scheme: Huge APP**. The sound makes the program larger.
- The QR code maker built into `index.html` is QR Code Generator by Kazuhiko Arase (MIT licence).
