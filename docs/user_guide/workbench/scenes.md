# Scenes

![The Scenes page](../../images/workbench_scenes.webp)

A scene is the whole state of your work: the data, the masks, the products, the measurements and the views. Save it with a
name and notes on the **Scenes** page of the rail, and open it again to continue where you stopped.

The page is a logbook. The scenes are listed by date with a preview, and can be updated, renamed, exported as a zip file and
deleted.

A scene contains the data themselves, not links to the files: it can be moved to another computer, and it is as large as the
data. Large cubes are written with a progress bar and **Cancel**. An existing file is replaced only when the new one is
complete.

## Where the scenes are

Each scene is a folder in the scenes folder, by default `SlicerAstro/Scenes` in your home folder:

```text
<scenes folder>/<scene name>/
    scene.mrb          the scene
    preview.png        the views when the scene was saved
    scene.json         name, dates, datasets, notes
```

Choose another folder in the [settings](settings.md), in **Files**, or from Python:

```python
from AstroWorkbenchLib import Scenes
Scenes.setScenesDirectory("/data/my-scenes")
```

Scenes of SlicerAstro 1.x cannot be opened: see [Troubleshooting](../troubleshooting.md#scenes-of-slicerastro-1x).
