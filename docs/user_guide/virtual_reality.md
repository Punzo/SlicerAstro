# Virtual reality (AstroVR)

On a screen the third axis of a cube, the velocity, is hard to judge; in a headset you see it directly. In AstroVR the data float in front of you, inside a sphere of
about 1.2 m, the *orb*. You walk around them, take them in your hands, turn and enlarge them, step through the channels, paint
masks and measure in three dimensions.

![WEIN069 in the orb, under the Milky Way](../images/astrovr_scene.webp)

The depth is still the [velocity](../concepts/visualization.md#the-third-axis-is-velocity), not the distance: you stand
in front of the cube, not of the galaxy.

It is the same session as on the desktop: the same cube, masks and measurements. What you change on one side
changes on the other.

## What you need

- The **SlicerAstro application** on Linux or Windows. In 3D Slicer, install the **SlicerVirtualReality** extension too; the hand
  gestures work only in the application.
- A **headset** and its **runtime**, the program that connects it to the computer. AstroVR uses OpenXR, the open standard of
  virtual reality, or SteamVR.

| Headset | Linux | Windows |
| --- | --- | --- |
| **Meta Quest** 2, 3, 3S, Pro | WiVRn: controllers, hands and passthrough. **Tested** with a Quest 3 | Meta Horizon Link: controllers. **Tested** with a Quest 3; the hand tracking is not fully supported |
| **Valve Index, HTC Vive**, other SteamVR headsets | SteamVR or Monado, not tested | SteamVR, not tested |
| **Windows Mixed Reality** | — | not tested |

SteamVR on Linux was tried briefly with a Meta Quest 3: neither the controllers nor the hand tracking seemed to work.

:::{admonition} Not on macOS
:class: warning
There is no OpenXR or SteamVR runtime for these headsets on macOS. The headset button shows this message.
:::

## In detail

::::{grid} 1 2 3 3
:gutter: 3

:::{grid-item-card} {tile}`headset data` Set up on Linux
:link: virtual_reality/setup_linux
:link-type: doc
WiVRn with a Meta Quest, image quality, Monado and SteamVR.
:::

:::{grid-item-card} {tile}`headset data` Set up on Windows
:link: virtual_reality/setup_windows
:link-type: doc
Meta Horizon Link with a Meta Quest, and SteamVR.
:::

:::{grid-item-card} {tile}`pointer ui` Controls
:link: virtual_reality/controls
:link-type: doc
The controllers, the hands and [the panel](virtual_reality/panel.md).
:::

:::{grid-item-card} {tile}`effectPaint logic` Paint and measure
:link: virtual_reality/paint_and_measure
:link-type: doc
Edit a mask and measure with your hands.
:::

:::{grid-item-card} {tile}`warning base` Problems
:link: virtual_reality/problems
:link-type: doc
What to do when the headset does not start.
:::

::::

## Start and leave

Show a cube in a 3D view, then click the headset {icon}`headset ui` in the bar of the view.

![The bar of the 3D view: the headset button is circled](../images/workbench_vr_button.webp)

The headset shows this 3D view, about a metre in front of you. To leave, click the button again, or choose **Leave virtual
reality** on the panel.

The views of the desktop keep working. Points that you place on the desktop are not moved by the hands in the headset.

If the headset does not start, the button gets a warning badge and a message says what to do: see
[Problems](virtual_reality/problems.md).

## Example: a first session

1. On the desktop, load **WEIN069** and **WEIN069_MASK** from the Home page. Start the headset and its runtime, then click the
   headset button of the 3D view.
2. **Look around.** Press a grip to take the cube and move it, and both grips to zoom and turn it. The left stick steps through the
   channels, and **B** hides the mask. **Y** goes back to the start.

   ![The SoFiA mask of WEIN069 in the orb](../images/astrovr_mask.webp)

3. **Paint.** Open the panel with the menu button, tab **Mask**. Choose **Paint** and a segment, hold the right trigger and move
   through the emission. **Undo the last stroke** takes it back.
4. **Measure.** In the tab **Measure**, choose the type **Line** and the tool **Place**. Pull the trigger at the centre of the largest
   galaxy, then at the source to the west. The panel gives their separation on the sky and their velocity difference.
5. Take off the headset. The mask and the line are in the **Mask** and **Measure** tabs, ready for the moment maps.

With bare hands: a fist takes the cube, two fists zoom and turn it, the left palm towards the eyes shows the panel, and a pinch of the
right hand paints. See [Controls](virtual_reality/controls.md).

## The settings

In the **Settings** of the Workbench, card **Virtual reality**. A change applies at once, also during a session; the backend is used at the
next start of virtual reality.

| Setting | |
| --- | --- |
| **Backend** | **OpenXR** (default) for WiVRn, Monado, Meta Horizon Link, Windows Mixed Reality and SteamVR; **SteamVR** for HTC Vive and Valve Index |
| **Hand gestures** | the bare hands control AstroVR when the controllers are put down. On by default |
| **Passthrough** | your room around the data, in place of the Milky Way. Off by default |
| **Hints** | cards beside the hands, with what each button or gesture does. On by default |
| **Music** | Holst's *Venus* in the headset. On by default |
| **Test the setup** | finds the runtime, shows the 3D view for a moment, and tells what is missing |

**Passthrough** is useful to see your keyboard, or the people you show the data to. It needs OpenXR and a headset with cameras,
such as the Meta Quest. It can also be chosen on the panel, as the background **Room**. The view goes dark for a moment while the
headset reconnects.

**Music** plays on the sound output of the computer: choose the headset as output to hear it there. It is *Venus, the Bringer of
Peace* from *The Planets* by Gustav Holst, rendered with MuseScore 4 by
[Omega13a](https://commons.wikimedia.org/wiki/File:The_Planets,_Op.32_%E2%80%93_Gustav_Holst.ogg) (CC BY 4.0).

```{toctree}
:hidden:

virtual_reality/setup_linux
virtual_reality/setup_windows
virtual_reality/controls
virtual_reality/panel
virtual_reality/paint_and_measure
virtual_reality/problems
```
