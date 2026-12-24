# Set up on Linux

The headset needs an **OpenXR runtime**: a program that connects it to the computer. SlicerAstro finds the active runtime by
itself.

## Meta Quest: WiVRn

[WiVRn](https://github.com/WiVRn/WiVRn) streams the images from the computer to the Quest, over a USB cable or over Wi-Fi.
This is the setup with everything tested (Meta Quest 3): controllers, hand tracking and passthrough.

1. On the computer, install WiVRn from Flathub:

   ```bash
   flatpak install flathub io.github.wivrn.wivrn
   ```

   Your distribution may also package it (e.g. `wivrn` on Arch, Fedora,
   Ubuntu); see the [WiVRn installation
   guide](https://github.com/WiVRn/WiVRn#installation).
2. In the headset, install the **WiVRn** app: from the Meta Horizon Store,
   or from the WiVRn window on the computer (with the headset in developer
   mode and connected by USB, its connection wizard installs the app). Keep
   the app in the headset and WiVRn on the computer at the same version.
3. Start WiVRn on the computer (the **WiVRn** application, or
   `flatpak run io.github.wivrn.wivrn`). While it runs it is the active
   OpenXR runtime.
4. Connect the headset:
   - **Wi-Fi**: the computer and the headset on the same network (a 5 GHz or
     6 GHz network, or a cable from the computer to the router, gives the
     best images). Start the WiVRn app in the headset and choose the
     computer in its list.
   - **USB cable**: put the headset in developer mode (Meta Horizon app on
     the phone: *Devices > Headset settings > Developer mode*), install
     `adb` (e.g. `sudo apt install adb`), connect the cable and allow USB
     debugging in the headset. Then:

     ```bash
     adb reverse tcp:9757 tcp:9757
     adb shell am start -a android.intent.action.VIEW \
         -d "wivrn+tcp://localhost:9757" org.meumeu.wivrn
     ```

     The headset shows the WiVRn waiting screen. With the cable, *Quest
     Link* must be off in the headset (*Settings > System > Quest Link*).
5. For the hand gestures, turn on hand tracking in the headset:
   *Settings > Movement tracking > Hand and body tracking*, with the
   automatic switch between hands and controllers. Without it the Quest does
   not track the hands, and putting the controllers down does nothing.
6. In SlicerAstro, open the **Settings**, card **Virtual reality**: backend **OpenXR**, then **Test the setup**.

Passthrough needs no other step.

## Image quality: the WiVRn settings

The image in the headset is a video stream: how sharp and smooth it is
depends on the WiVRn settings in the headset, on your graphics card and on
the connection. The defaults work; if the image is not good, check these
settings in the **WiVRn app in the headset** (Settings tab, before
connecting: some of them are greyed out during a session):

| Where in the app | Setting | What it changes |
| --- | --- | --- |
| **Video** | **Refresh rate** | Frames per second. Higher is smoother but asks more of the graphics card and of the encoder. |
| **Video** | **Render resolution** (default 120%) | Pixels rendered per eye. Higher is sharper (labels, contours, the panel) and heavier for the graphics card. |
| **Streaming** | **Bitrate** (default 50 Mbit/s) | Data per second of the video. Higher removes the blocks and the banding in dark scenes; the connection must carry it. |
| **Streaming** | **Foveated encoding** (default 50%) | Detail taken away from the edges of the image. Lower keeps the edges sharp but needs more bitrate. |
| **Streaming** | **Video codec**, **10-bit color** | **HEVC (H.265)** with **10-bit color** on: fewer bands in the dark gradients of the sky and the colour maps. **Automatic** usually picks a good one. |

Presets to start from: pick the row of your connection, then lower the
**Refresh rate** and the **Render resolution** if your graphics card cannot
keep up.

:::{tip}
These presets are only advice, a first guess: every computer, graphics card,
cable and Wi-Fi network behaves differently. Experiment: change one setting
at a time, look at the data in the headset (the labels, the contours, a quick
turn of the head), and keep what looks best to you. A few minutes of trying
gives the best experience on your own setup.
:::

| Connection | Bitrate | Foveated encoding | Codec |
| --- | --- | --- | --- |
| USB cable (USB 3) | 150 Mbit/s | 30% | HEVC, 10-bit |
| Wi-Fi 6/6E, computer on a cable to the router, headset in the same room | 100 Mbit/s | 40% | HEVC, 10-bit |
| Wi-Fi 5, or a busy or distant network | 50 Mbit/s (lower if it stutters) | 50% | HEVC, 10-bit |

| Graphics card | Refresh rate | Render resolution |
| --- | --- | --- |
| High end (e.g. NVIDIA RTX 4070, AMD RX 7800 XT or faster) | 90 Hz | 120–140% |
| Mid range (e.g. NVIDIA RTX 3060, AMD RX 6600) | 72–80 Hz | 100–120% |
| Laptop or integrated graphics | 72 Hz | 80–100% |

Which setting to change:

- **Blocks, smearing or bands when you move**: the stream lacks data. Raise
  the **Bitrate** if the connection allows it; over Wi-Fi, move closer to the
  router or use the cable.
- **Stutter or jerky images**: over Wi-Fi, lower the **Bitrate**. If it also
  stutters on the cable, the graphics card cannot keep up: lower the
  **Refresh rate**, then the **Render resolution**, or choose **Adaptive**
  volume rendering quality in the panel of AstroVR.
- **Soft labels, contours or panel text**: raise the **Render resolution**,
  lower **Foveated encoding**.
- **Over the USB cable**, turn off Wi-Fi in the headset: WiVRn may otherwise
  use the Wi-Fi network.
- **NVIDIA graphics cards**: if the image stutters with a fast card, check
  with `nvidia-smi -q -d PERFORMANCE` while streaming whether the card stays
  in the P2 state; the [WiVRn NVIDIA
  notes](https://github.com/WiVRn/WiVRn/blob/master/docs/nvenc.md) give the
  fix.

**Reset** at the bottom of the Settings tab of the WiVRn app brings back the
defaults.

## Headsets on a cable: Monado or SteamVR

:::{note}
Monado has not been tested. SteamVR was tried only briefly, with a Meta Quest 3, and neither the controllers nor the hand
tracking seemed to work. With a Meta Quest, use WiVRn.
:::

- [Monado](https://monado.freedesktop.org) is the open-source OpenXR
  runtime for headsets connected to the computer (Valve Index, HTC Vive,
  and others): install it from your distribution (e.g. `monado-service`),
  start `monado-service`, then choose the backend **OpenXR** in the
  settings.
- **SteamVR**: install Steam and SteamVR, start SteamVR once with the
  headset connected, then choose the backend **SteamVR** in the settings
  (or **OpenXR**, with SteamVR made the active OpenXR runtime in its
  settings: *Developer > Current OpenXR Runtime*).

Next: [Start and leave](../virtual_reality.md#start-and-leave).
