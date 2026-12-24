# WEIN069 in virtual reality

AstroVR shows a 3D view in a virtual reality headset: the cube floats in
front of you in a crystal ball, under the Milky Way or in your room. You move
it, zoom it, paint its mask and measure on the sky with the controllers or
your bare hands.

![WEIN069 in the orb of AstroVR, under the Milky Way (the scene rendered on the desktop)](../images/astrovr_scene.webp)

The setup of the headset (OpenXR or SteamVR, Meta Quest with WiVRn on Linux
or Meta Horizon Link on Windows) is described in
[Virtual reality](../user_guide/virtual_reality.md). AstroVR is available on
Linux and Windows. The hand gestures are tested with WiVRn on Linux; on
Windows, through Meta Horizon Link, the hand tracking is not fully supported:
use the controllers there.

## Start

1. Load **WEIN069** and **WEIN069_MASK** from the Home page.
2. Connect the headset and start its runtime (e.g. WiVRn, Meta Horizon Link
   or SteamVR).
3. In the bar at the top of the **3D view** (the view whose title starts
   with **3D**), click the small **visor** icon, the headset button: the
   second icon from the right, circled here.

   ![The bar of the 3D view: the headset button (the visor) is circled](../images/workbench_vr_button.webp)

4. Put on the headset: the 3D view is there, the cube in the orb in front of
   you.

The headset shows what the 3D view shows: the volume rendering, the mask,
the markups. The visor icon turns amber while the headset runs; click it
again to stop. If the headset cannot be reached, the icon gets a warning
badge and a message says what to do (see
[Virtual reality](../user_guide/virtual_reality.md#start-and-leave)).

![The SoFiA mask of WEIN069 in the orb](../images/astrovr_mask.webp)

## Move around the data

| With the controllers | |
|---|---|
| grip (one hand) | take the data and move it |
| grips (both hands) | zoom and turn the data |
| right stick | turn, zoom |
| left stick | previous or next channel (the channel map in the orb) |
| A | volume rendering on or off |
| B | mask on or off |
| X | markups on or off |
| Y | back to the start, the orb in front of you |
| menu (left) | the panel on or off |

With the controllers put down, the hands work instead: fists move the scene,
the left palm turned to the eyes shows the panel, a pinch of the right hand
paints, and both palms held go back to the start.

## The panel

The panel floats above the left controller (or the left hand). Point at an
item with the ray of the right controller and pull the trigger, or touch it
with the right index finger.

```{list-table}
:widths: 1 1

* - ![View](../images/astrovr_panel_view.webp)
  - ![Mask](../images/astrovr_panel_paint.webp)
* - ![Measure](../images/astrovr_panel_measure.webp)
  - ![Session](../images/astrovr_panel_session.webp)
```

- **View**: the volume rendering and its quality, the channel map, the
  background (**Sky**: the Milky Way; **Room**: your room through the
  cameras of the headset; **None**), the orb.
- **Mask**: the masks and their opacity, the **mask brush** (**Paint** or
  **Erase** the segment chosen, in 3D, with the right trigger), the brush
  size, undo.
- **Measure**: the markups, and a tool to **Place** or **Move** points,
  lines, angles and curves in 3D, measured on the sky.
- **Session**: back to the start, the hand gestures, the hints beside the
  hands, the music, and *Leave virtual reality*.

## Paint the mask in 3D

1. Open the **Mask** tab of the panel and choose **Paint**.
2. Choose a segment (‹ and ›), or **+** for a new one.
3. Hold the right trigger (or pinch the right hand) and move through the
   emission: the voxels under the brush join the segment. **Erase** takes
   them out; **Undo the last stroke** undoes a stroke.

The mask painted in the headset is the mask of the Mask tab on the desktop:
it is there when you take off the headset, ready for the moment maps.

## Measure in 3D

1. Open the **Measure** tab of the panel: the type **Line**, then the tool
   **Place**.
2. Pull the right trigger (or pinch the right hand) at the centre of the
   largest galaxy, then at the source to the west. The points go where the
   small sphere at the tip of your hand is, in the cube, at the depth (the
   velocity) you reach. The panel shows the line with its **angular
   separation** and the **velocity difference** of its two points.
3. Choose **Move**, hold the trigger (or pinch) on a point and move the hand:
   the values follow.

The line is a markup of the desktop, as the ones of
[Measure on the sky](sources_and_masks.md#measure-on-the-sky): it is in the
**Measure** tab of the inspector when you take off the headset. **Angle**
measures an angle on the sky, **Curve** a length along a path, **Point**
marks positions. See [Measuring](../user_guide/virtual_reality/paint_and_measure.md#measuring)
in the virtual reality guide.

Back to the [tutorials](index.md).
