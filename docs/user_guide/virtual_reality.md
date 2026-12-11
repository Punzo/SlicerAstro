# Virtual reality (AstroVR)

AstroVR shows a 3D view of the AstroWorkbench in a virtual reality headset.
The data float in front of you in a crystal ball (the *orb*, about 1.2 m
across), under the Milky Way or in your room (passthrough). You walk around
the data, take them in your hands, turn and zoom them, step through the
channels, paint masks and measure in 3D. Hints beside your hands tell what
each button or gesture does, and an ambient music plays while you are in the
headset.

![WEIN069 in the orb, under the Milky Way (the scene of AstroVR, rendered on the desktop)](../images/astrovr_scene.webp)

```{important}
AstroVR has been tested only with a **Meta Quest 3**, in two setups:

- **Linux**, OpenXR through **WiVRn**: everything works, the controllers
  (Meta Quest Touch Plus), the hand tracking and the passthrough;
- **Windows**, OpenXR through **Meta Horizon Link** (tested over Air Link):
  the controllers work, the hand tracking is not fully supported. On Windows,
  use the controllers.

SteamVR has been tried only briefly, with the same Meta Quest 3 and only on
Linux: neither the controllers nor the hand tracking seemed to work. With a
Meta Quest, use WiVRn on Linux and Meta Horizon Link on Windows.

Everything else has not been tested: other headsets and controllers,
Monado, SteamVR on Windows, Windows Mixed Reality, Virtual Desktop. Each
setup section below says what was tested.
```

```{warning}
AstroVR is **not available on macOS**. No OpenXR or SteamVR runtime drives
these headsets on macOS, VTK has no OpenXR graphics binding for it, and
SlicerVirtualReality does not exist for it, so the macOS packages do not
include virtual reality. The headset button of the 3D views is still there:
clicking it shows this warning, and a warning badge on the button. Use
SlicerAstro on Linux or Windows for virtual reality.
```

AstroVR uses OpenXR, the open standard of virtual reality, or SteamVR. Any
headset with an OpenXR runtime should work, for example (only the Meta
Quest 3 has been tried, in the two setups marked as tested):

| Headset | Linux | Windows |
| --- | --- | --- |
| Meta Quest 2, 3, 3S, Pro | WiVRn, USB cable or Wi-Fi (**tested**, Quest 3) | Meta Horizon Link, cable or Air Link (**tested**, Quest 3: the controllers; the hand tracking not fully supported) |
| Valve Index, HTC Vive and other SteamVR headsets | SteamVR or Monado (not tested) | SteamVR (not tested) |
| Windows Mixed Reality headsets | — | Windows Mixed Reality, SteamVR (not tested) |

The SlicerAstro application includes everything AstroVR needs. With the
SlicerAstro extension in 3D Slicer, also install the **SlicerVirtualReality**
extension (the Extensions Manager installs it with SlicerAstro). The hand
gestures (bare hands, without controllers) need the SlicerAstro application,
which includes the versions of SlicerVirtualReality and VTK that track the
hands.

## Setup on Linux

On Linux the headset needs an **OpenXR runtime**, a program that connects
the headset to the computer. SlicerAstro finds the active runtime by itself
(`~/.config/openxr/1/active_runtime.json`, or `/etc/xdg/openxr/1/`).

### Meta Quest: WiVRn

```{note}
**Tested** with a Meta Quest 3: controllers, hand tracking and passthrough,
over the USB cable and over Wi-Fi.
```

[WiVRn](https://github.com/WiVRn/WiVRn) streams the images from the computer
to the Quest, over a USB cable or over Wi-Fi.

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
6. In SlicerAstro, open **Settings** (header of the Workbench), card
   **Virtual reality**: backend **OpenXR**, then **Test the setup**.

**Passthrough** (the room in place of the Milky Way): WiVRn shows the room
seen by the cameras of the Quest. Nothing else to set up.

#### Image quality: the WiVRn settings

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

```{tip}
These presets are only advice, a first guess: every computer, graphics card,
cable and Wi-Fi network behaves differently. Experiment: change one setting
at a time, look at the data in the headset (the labels, the contours, a quick
turn of the head), and keep what looks best to you. A few minutes of trying
gives the best experience on your own setup.
```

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

### Headsets on a cable: Monado or SteamVR

```{note}
**Not tested**: Monado. **SteamVR** was tried only briefly, with a Meta
Quest 3 on Linux: neither the controllers nor the hand tracking seemed to
work. With a Meta Quest, use WiVRn (above).
```

- [Monado](https://monado.freedesktop.org) is the open-source OpenXR
  runtime for headsets connected to the computer (Valve Index, HTC Vive,
  and others): install it from your distribution (e.g. `monado-service`),
  start `monado-service`, then choose the backend **OpenXR** in the
  settings.
- **SteamVR**: install Steam and SteamVR, start SteamVR once with the
  headset connected, then choose the backend **SteamVR** in the settings
  (or **OpenXR**, with SteamVR made the active OpenXR runtime in its
  settings: *Developer > Current OpenXR Runtime*).

## Setup on Windows

### Meta Quest: Meta Horizon Link

```{note}
**Tested** with a Meta Quest 3 over Air Link, backend OpenXR with Meta Horizon
Link as the active OpenXR runtime: the controllers work; the **hand
tracking is not fully supported** through Meta Horizon Link. Use the
controllers on Windows; for the hand gestures, use Linux with WiVRn.
```

1. Install the [Meta Horizon Link](https://www.meta.com/quest/setup/) app
   (formerly the Oculus app) on the computer and pair the headset with it.
2. In the app, *Settings > General*: **OpenXR Runtime: Set Meta Horizon Link
   as active**.
3. Connect the headset with a USB cable (Link) or over Wi-Fi (Air Link), and
   start **Quest Link** in the headset (*Settings > System > Quest Link*).
4. Optionally, for the hand gestures (not fully supported on Windows, see
   above), turn on hand tracking in the headset: *Settings > Movement
   tracking > Hand and body tracking*, with the automatic switch between
   hands and controllers.
5. In SlicerAstro, open **Settings**, card **Virtual reality**: backend
   **OpenXR**, then **Test the setup**.

**Passthrough** (the room in place of the Milky Way): in the Meta Horizon
Link app, turn on **Developer runtime features**, then **Passthrough over
Meta Horizon Link** (*Settings > Developer* in recent versions of the app,
*Settings > Beta* in older ones).

### SteamVR headsets

```{note}
**Not tested**: SteamVR on Windows (with any headset) and Windows Mixed
Reality. On Linux, SteamVR was tried only briefly with a Meta Quest 3:
neither the controllers nor the hand tracking seemed to work. With a Meta
Quest, use Meta Horizon Link (above).
```

Install Steam and SteamVR, start SteamVR once with the headset connected,
then choose the backend **SteamVR** in the settings (or **OpenXR**, with
SteamVR as the active OpenXR runtime: SteamVR settings, *Developer > Current
OpenXR Runtime*). Windows Mixed Reality headsets work with the OpenXR backend
(Mixed Reality Portal) or through SteamVR.

## The settings

**Settings** (header of the Workbench), card **Virtual reality**:

| Setting | |
| --- | --- |
| **Backend** | **OpenXR** (default): Meta Horizon Link, SteamVR, Windows Mixed Reality; on Linux WiVRn and Monado. **SteamVR**: OpenVR through SteamVR (HTC Vive, Valve Index). |
| **Hand gestures** | With the controllers put down, the hands drive AstroVR (on by default). |
| **Passthrough** | The room, seen by the cameras of the headset, around the data in place of the Milky Way (OpenXR headsets with passthrough, such as the Meta Quest; off by default). |
| **Hints** | Cards beside the controllers or the hands in the headset: what each button or gesture does (on by default). |
| **Music** | Holst's *Venus* while in the headset (on by default; see [Music](#music)). |
| **Check the headset** | **Test the setup** finds the runtime, shows the 3D view in the headset for a moment and tells what is missing, if anything. |

The settings apply at once, also during a session.

## Start and leave

Load a data cube and show it in a 3D view (volume rendering), then click the
**headset** button in the bar of the 3D view: the small visor icon, second
from the right.

![The bar of the 3D view: the headset button (the visor) is circled](../images/workbench_vr_button.webp)

The headset shows that 3D view: the data in the orb, about a metre in front
of you. The tooltip of the
button tells the state of the session (e.g. *In the headset · WiVRn*); click
the button again to leave virtual reality, or use **Leave virtual reality** on
the panel.

If the headset cannot be reached (no runtime running, the headset asleep or
not connected), the headset button gets a **warning badge** and a message
says what went wrong and what to do; **Show Details** in the message has
everything known (the backend, the runtime found, the error of
SlicerVirtualReality, the system), useful when asking for help. The badge
stays until the headset starts; its tooltip repeats the reason. Click the
button again to try again.

The view on the desktop keeps working: what you change there (rendering,
masks, channel, measurements) is seen in the headset. Markups placed on the
desktop stay on the desktop: while you place them there, the hands and
controllers in the headset do not move the point being placed. To measure in
the headset, see [Measuring](#measuring).

## The controllers

The buttons of the Meta Quest Touch controllers; the other controllers do the
same with their own buttons.

| Control | Action |
| --- | --- |
| **A** (right) | Volume rendering on/off |
| **B** (right) | Masks on/off |
| **X** (left) | Measurements (markups) on/off |
| **Y** (left) | Back to the start: the orb in front of you |
| **Left stick** left/right | The previous/next channel (held: on and on) |
| **Right stick** left/right | Turn the data about the vertical through the centre of the orb |
| **Right stick** forward/back | Zoom in/out about the centre of the orb |
| **Menu** (left) | The panel on/off |
| **Trigger** (right) | On the panel: the item under the ray. Elsewhere: the tool that is on (the mask brush while held, or place or move markup points) |
| **Grip** (one hand), held | Take the data: they follow the hand; turn the wrist to turn them any way, e.g. to look from below |
| **Grip** (both hands), held | Move, turn and zoom: pull the hands apart to zoom in, bring them together to zoom out |

The sky stays level with the floor while the data turn. **Y** (or *Back to
the start* on the panel) brings the orb back in front of you.

The controllers are drawn as glass, so they do not hide the data. On the
Meta Quest controllers the letters of the buttons (**A**, **B**, **X**,
**Y**, and **☰** for the menu button) float above them, facing you. The right
controller has a ray: the pointer of the panel.

## The hands

Put the controllers down and the headset tracks your bare hands (Meta Quest,
and other OpenXR runtimes with hand tracking). Tested with WiVRn on Linux;
through Meta Horizon Link on Windows the hand tracking is not fully
supported, so use the controllers there. The hands are drawn as glass,
brighter at the edges and fading at the wrist.

| Gesture | Action |
| --- | --- |
| **Left palm** towards you, hand open | The panel shows above the hand; it hides when you turn the palm away |
| **Both palms** towards you, hands open, held 1 s | Back to the start: the orb in front of you (as **Y**) |
| **Right index finger** on the panel | Press the item it touches, as on a touch screen |
| **Pinch** (right hand: thumb and index together), held | The tool that is on: the mask brush, or place or move markup points |
| **Fist** (one hand), held | Take the data: they follow the hand, turned with it |
| **Fists** (both hands), held | Move, turn and zoom: hands apart to zoom in, together to zoom out |

A gesture counts only once it is held for a moment, so a hand that closes or
turns by chance does nothing: the panel shows after about half a second, a
fist takes the data after 0.4 s, a pinch acts after 0.3 s, and both palms go
back to the start after 1 s. Letting go acts at once.

To use the panel with bare hands:

1. Open the left hand and turn its palm towards your eyes: after about half
   a second the panel appears above it.
2. Bring the right index finger close to the panel: the item under the
   fingertip lights up.
3. Push the fingertip through the panel to press the item. To press it (or
   another one) again, pull the finger back first.

The panel stays while your finger is on it, and hides a moment after you
turn the left palm away or close the hand.

Each gesture has its own shape, so a fist does not also count as a pinch. The
tips of the thumb and index glow as they come together, so you see a pinch
coming; the hand turns amber while pinching. The buttons that have no gesture
(A, B, X, the stick) are items of the panel. Without hand tracking of the
joints (some runtimes), a pinch of the right hand presses the item under the
ray and a pinch of the left hand shows or hides the panel. Turn the gestures
off with **Hand gestures** in the settings or on the panel (*Session* tab).

## The panel

The panel floats above the left controller (or the left hand), upright and
turned towards your eyes. Point at an item with the ray of the right
controller and pull the trigger; with the bare hands, touch it with the right
index finger. It has four tabs:

```{list-table}
:widths: 1 1

* - ![View](../images/astrovr_panel_view.webp)
  - ![Mask](../images/astrovr_panel_paint.webp)
* - ![Measure](../images/astrovr_panel_measure.webp)
  - ![Session](../images/astrovr_panel_session.webp)
```

**View**
: **Volume rendering** (on/off); its **Quality** in the headset:
  **Adaptive** (lowers the detail to keep the headset smooth), **Normal** or
  **Maximum** (the finest, the slowest). It is the quality of the desktop
  (*3D rendering* in the inspector): changed on either side, it changes on
  both; the
  **channel** (‹ and › to step, the eye to show the channel map); the
  **background**: **Sky** (the Milky Way), **Room** (passthrough) or
  **None** (black); the **Orb** (on/off).

**Mask**
: **Masks** (on/off); their **Opacity** in 3D (− and +, by 10 %; the
  desktop 3D view the same); the mask brush: **Off**, **Paint** or **Erase**; the
  **segment** painted, with its colour (‹ and › to step through the segments
  of the mask, + to add one); the **brush size** (− and +: the radius in
  pixels of the data, 2 at the start); **Undo the last stroke**.

**Measure**
: **Measurements** (on/off); the measure tool: **Off**, **Place** or
  **Move**; the **type** placed: **Point**, **Line**, **Angle** or
  **Curve**; the **markup** chosen, with its colour, name and values (‹ and
  › to step through the markups, + to start a new one); **Delete the last
  point**; **Delete the markup**.

**Session**
: **Back to the start** (the orb in front of you); **Hand gestures**
  (on/off); **Hints beside the hands** (on/off); **Music** (on/off);
  **Leave virtual reality**.

## Painting masks

The mask brush paints the segment selected in the **Mask** tab of the
inspector, with the settings of its editor (e.g. only where the data are above
a threshold, or not over other segments). The headset and the desktop are in
step: a segment chosen in the headset is selected in the inspector (its editor
on), and the other way round.

1. In the headset, panel, **Mask** tab: choose the segment to paint (‹ and
   ›), or add one (+). On the desktop, selecting it in the **Mask** tab of
   the inspector does the same.
2. **Paint** (or **Erase**), and a brush size.
3. Hold the right trigger (or pinch with the right hand) and move the hand
   through the data: the sphere at the tip of the brush paints the voxels it
   passes through. The size of the sphere is the size painted.

**Undo the last stroke** undoes it, as *Undo* on the desktop does. The mask
is the same as on the desktop: save it, or use it in the other modules, as
any mask.

## Measuring

The measurements in the headset are the markups of the desktop: the same
distances, angles, points and paths, with their values on the sky
(separation, velocity difference, angle on the sky), shown in the **Measure**
tab of the inspector and in the views. You place their points in the air, at
the tip of the right controller or hand (a small sphere in front of it).

1. In the headset, panel, **Measure** tab: choose the **type** (Point, Line,
   Angle or Curve) and the tool **Place**.
2. Pull the right trigger (or pinch with the right hand) where each point
   goes. A line is complete with 2 points and an angle with 3: the next pull
   starts a new one. Points and curves take points until you press **+** (a
   new markup) or choose another tool. While you place, a line joins the last
   point to the tip.
3. To move a point, choose **Move**: the point nearest the tip, within a few
   centimetres, lights up. Hold the trigger (or pinch) and move the hand; the
   values follow.

The markup chosen in the headset is the one selected in the **Measure** tab
of the inspector (and the active markup of the Markups module), and the other
way round. **Delete the last point** and **Delete the markup** act on it. The
mask brush and the measure tools share the trigger: turning one on turns the
other off.

## Hints

Hints are cards beside your hands that tell what each button or gesture
does: beside the controllers, their buttons; with the bare hands, the
gestures. The line of the right trigger (or pinch) says what it does now:
press the panel, paint or erase, place or move a point. They are on at the
start, so the first sessions teach the controls; turn them off on the panel
(*Session* tab, **Hints beside the hands**) or in the settings (**Hints**).

## Music

While you are in the headset, Gustav Holst's *Venus, the Bringer of Peace*
(from *The Planets*) plays in a loop, in the full orchestral score rendered
with MuseScore 4 by
[Omega13a](https://commons.wikimedia.org/wiki/File:The_Planets,_Op.32_%E2%80%93_Gustav_Holst.ogg)
(CC BY 4.0; Venus is cut from the whole suite). It fades in when AstroVR
starts and fades out when you leave. It plays on the sound output of the computer: with WiVRn or Meta Horizon Link, choose the
headset as the output of the computer to hear it in the headset. Turn it off on the panel
(*Session* tab, **Music**) or in the settings (**Music**); it is on by
default.

## Passthrough

With passthrough the headset shows your room around the data, in place of the
Milky Way: useful to see your desk and keyboard, or to show the data to
others in the room. Choose it in the settings (**Passthrough**) or in the
headset (panel, *View* tab, background **Room**). It needs the OpenXR backend
and a headset with passthrough (e.g. Meta Quest); for Meta Horizon Link on
Windows, see [above](#meta-quest-meta-horizon-link).

Switching it reconnects the headset: the view goes dark for a moment, then
comes back where you were. The background row of the panel tells the state:
*Passthrough*, *Passthrough…* (switching) or *No passthrough* (the runtime
did not give it: see the setup of your headset).

## Troubleshooting

- **A warning badge on the headset button**: the last start failed; the
  message says why and what to do on your system (WiVRn or Monado on Linux,
  Meta Horizon Link or SteamVR on Windows), and its details list the runtime
  and the error. Fix the cause, then click the button again.
- **Test the setup** tells what is missing: no OpenXR runtime (start WiVRn,
  Monado, Meta Horizon Link or SteamVR), no SteamVR, or no answer from the
  headset (put it on and wake it, check the cable or the Wi-Fi).
- **WiVRn**: the WiVRn app in the headset and WiVRn on the computer must have
  the same version. Over USB, `adb devices` must list the headset; if it does
  not, turn off Quest Link in the headset and allow USB debugging.
- **No hands**: hand tracking must be on in the headset itself (Quest:
  *Settings > Movement tracking > Hand and body tracking*, with the automatic
  switch between hands and controllers), **Hand gestures** on in the
  settings, and the controllers put down. On Windows, through Meta Horizon
  Link, the hand tracking is not fully supported: use the controllers.
  Through SteamVR (tried only on Linux), neither the hands nor the
  controllers seemed to work.
- **The panel does not show with bare hands**: open the left hand, fingers
  apart, and turn the palm towards your face; a closed or half-closed hand
  does not show it.
- **Touching the panel does nothing**: push the right fingertip through the
  panel from the front, then pull it back before the next press.
- **Blurry panel or text, blocks, or choppy images**: the image of the
  headset is limited by the stream of the runtime. With WiVRn, check its
  settings in the headset (**Render resolution**, **Bitrate**, **Foveated
  encoding**, **Refresh rate**) and start from the presets in *Image quality:
  the WiVRn settings* above. Over Wi-Fi, use a 5 GHz or 6 GHz network with
  the computer on a cable to the router, or the USB cable.
- With the extension in 3D Slicer, *Virtual reality is not available*:
  install SlicerVirtualReality from the Extensions Manager and restart.
