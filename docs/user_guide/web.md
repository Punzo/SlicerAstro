# SlicerAstro on a server

Modern radio surveys produce data cubes that are often too large for a personal computer, and
that take a long time to download. Copying them to each computer is often not practical.

The alternative is **remote visualization**: the analysis goes to the data. SlicerAstro runs
on a computer close to the data, and you use it from a web browser.

![SlicerAstro in a web browser, with the cube WEIN069 and its mask (the address is an example)](../images/web_browser.webp)

It is the complete SlicerAstro, with the same tools as the [application](installation.md).

::::{grid} 1 2 2 4
:gutter: 3

:::{grid-item-card} Hardware
:link: web/hardware
:link-type: doc
RAM, graphics card, how many people
:::

:::{grid-item-card} Install it
:link: web_setup
:link-type: doc
One command, on a Linux computer
:::

:::{grid-item-card} Give access
:link: web/access
:link-type: doc
From another computer, for several people
:::

:::{grid-item-card} Options and problems
:link: web/options
:link-type: doc
Versions, graphics cards, virtual reality
:::
::::

## How it works

![Left: each user copies the cube. Right: the cube stays on the server and only the video of the window travels](../images/scheme_server.svg)

The server reads the FITS file, does the computations and draws the views. It sends the
window to your browser as a live video. Your browser sends back only the movements of the
mouse and the keys.

The network traffic therefore depends on the size of the window, and **not on the size of the
cube**. For comparison, this is the time to download a cube once, at the full speed of the
network:

| Size of the cube | at 100 Mbit/s | at 1 Gbit/s |
| --- | --- | --- |
| 10 GB | 13 minutes | 80 seconds |
| 100 GB | 2 hours | 13 minutes |
| 600 GB | 13 hours | 80 minutes |

## When to use it

| Your situation | Suggestion |
| --- | --- |
| The cube fits in the memory of your computer | The [application](installation.md): simpler, and faster to respond |
| You need only a part of a large cube | The application, and [open only that part](../tutorials/large_cubes.md) |
| The cube does not fit, or takes too long to download | A server |
| Several people study the same data | A server, with one copy of the data |
| The data must not leave the archive | A server |
| You work from different places or computers | A server: the session stays open when you close the browser |

There are also limits to keep in mind:

- **Response time.** Each action travels to the server and back. A short network delay is more
  important than a high speed.
- **Image quality.** The video is compressed, and can lose faint details while the picture
  moves. Do not measure or publish from a screenshot of the browser: the pictures of the
  [Export tab](workbench/export.md) and all the measurements are made on the server, from
  the original data.
- **Virtual reality** needs the headset near the server
  ([details](web/options.md#virtual-reality)).

```{toctree}
:hidden:

web/hardware
web_setup
web/access
web/options
web/codespaces
```
