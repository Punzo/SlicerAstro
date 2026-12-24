# Set up on Windows

## Meta Quest: Meta Horizon Link

Tested with a Meta Quest 3 over Air Link. The controllers work. The hand tracking is not fully supported through Meta Horizon
Link: use the controllers, or [Linux with WiVRn](setup_linux.md) for the hand gestures.

1. Install the [Meta Horizon Link](https://www.meta.com/quest/setup/) app
   (formerly the Oculus app) on the computer and pair the headset with it.
2. In the app, *Settings > General*: **OpenXR Runtime: Set Meta Horizon Link
   as active**.
3. Connect the headset with a USB cable (Link) or over Wi-Fi (Air Link), and
   start **Quest Link** in the headset (*Settings > System > Quest Link*).
4. Optionally, for the hand gestures, turn on hand tracking in the headset: *Settings > Movement
   tracking > Hand and body tracking*, with the automatic switch between
   hands and controllers.
5. In SlicerAstro, open **Settings**, card **Virtual reality**: backend
   **OpenXR**, then **Test the setup**.

**Passthrough** (the room in place of the Milky Way): in the Meta Horizon
Link app, turn on **Developer runtime features**, then **Passthrough over
Meta Horizon Link** (*Settings > Developer* in recent versions of the app,
*Settings > Beta* in older ones).

## SteamVR headsets

:::{note}
SteamVR on Windows and Windows Mixed Reality have not been tested. With a Meta Quest, use Meta Horizon Link.
:::

1. Install Steam and SteamVR, and start SteamVR once with the headset connected.
2. In the settings of SlicerAstro, choose the backend **SteamVR**. **OpenXR** works too, with SteamVR as the active runtime:
   SteamVR settings, *Developer > Current OpenXR Runtime*.

Windows Mixed Reality headsets use the OpenXR backend (Mixed Reality Portal) or SteamVR.

Next: [Start and leave](../virtual_reality.md#start-and-leave).
