# Problems in virtual reality

Start with **Settings › Virtual reality › Test the setup**: it tells what is missing.

| What you see | What to do |
|---|---|
| **A warning badge on the headset button** | The last start failed. The message says why and what to do; **Show Details** lists the runtime and the error. Correct the cause, then click the button again. |
| **No OpenXR runtime** | Start WiVRn or Monado (Linux), Meta Horizon Link or SteamVR (Windows). |
| **No answer from the headset** | Put it on and wake it. Check the cable or the Wi-Fi. |
| **WiVRn does not connect** | WiVRn must have the same version in the headset and on the computer. Over USB, `adb devices` must list the headset: if it does not, turn off Quest Link in the headset and allow USB debugging. |
| **No hands** | Turn on hand tracking in the headset (Quest: *Settings > Movement tracking > Hand and body tracking*, with the automatic switch between hands and controllers) and **Hand gestures** in SlicerAstro. Put the controllers down. On Windows use the controllers: the hand tracking is not fully supported through Meta Horizon Link. |
| **The panel does not show** (bare hands) | Open the left hand, fingers apart, and turn the palm towards your face. |
| **The panel does not react** (bare hands) | Push the right fingertip through the panel from the front, then pull it back before the next press. |
| **Blurry text, blocks, jerky images** | The video stream is the limit. With WiVRn, start from the [presets](setup_linux.md#image-quality-the-wivrn-settings). Over Wi-Fi, use a 5 GHz or 6 GHz network with the computer on a cable to the router, or use the USB cable. |
| ***Virtual reality is not available*** (extension in 3D Slicer) | Install SlicerVirtualReality from the Extensions Manager, and restart. |
