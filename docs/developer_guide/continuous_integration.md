# Continuous integration

Every change of SlicerAstro is built and tested on machines that are not those of the developers. Three systems do it, each for a
different product.

![A change of the extension and of the application: which machines build it and test it, and how it becomes a release](../images/scheme_ci.svg)

| Where | What | When |
|---|---|---|
| **SlicerAstro**, GitHub Actions | the extension, on Linux, with Qt 6 and with Qt 5 | each push to `main`, and every week |
| **SlicerAstroApp**, GitHub Actions | the application, on Linux, Windows and macOS (arm64 and Intel), and the image for the web browser | each push and pull request |
| **Kitware**, the extensions factory of 3D Slicer | the extension that users install from 3D Slicer, on Linux, Windows and macOS | every night ([dashboard](https://slicer.cdash.org/index.php?project=SlicerPreview)) |

A release of SlicerAstroApp does not build anything again: it publishes the packages of the run that tested its commit. The files
that you download are the files that passed the tests.

## The workflows of SlicerAstro

They are in `.github/workflows/`, and the scripts they run in `.github/ci/`. The scripts can be run on your computer too.

| Workflow | What it does |
|---|---|
| `extension.yml` | builds 3D Slicer and SlicerAstro, and runs all the tests ([details](continuous_integration/extension_linux.md)) |
| `dependencies.yml` | builds CFITSIO, WCSLIB, ERFA, FFTW and 3DBarolo on the three systems, when their version or their build changes |
| `vo-services.yml` | asks the [archives of the sky search](../user_guide/modules/astrovo/archives.md#the-weekly-check), every week: an archive can change without notice |
| `docs.yml` | builds these pages and the ebook, with each warning as an error, and publishes those of `main` on GitHub Pages |

The two jobs of `extension.yml` follow the machines of Kitware: the Linux packages are built there with Qt 5.15 in the image
`slicer/buildenv-qt5-almalinux8-gcc14`, the macOS and Windows packages with Qt 6. The Qt 5 job uses the same image.

## The workflow of SlicerAstroApp

The application fixes the commit of SlicerAstro and of the forks of 3D Slicer and VTK, so a build can be repeated. Its run also
tests these forks on each system: the rendering of large cubes, the volume rendering, the segmentations.

Each run keeps the logs and the times of the tests in the artifacts `test-logs-<platform>`. More is in the
[BUILD.md](https://github.com/Punzo/SlicerAstroApp/blob/main/BUILD.md) of the application.

## Reading failures

Job logs can be downloaded only by repository administrators. To make
failures readable by everyone, the workflows run `.github/ci/annotate-errors.sh`
when a step fails. It publishes the compiler, linker and test errors of the
log as **annotations**:

- They appear on the run's summary page.
- They can also be fetched without a token:

  ```bash
  curl -s https://api.github.com/repos/Punzo/SlicerAstro/check-runs/<job id>/annotations
  ```

GitHub keeps about 4 KB per annotation, so the script leaves out compiler and
linker command lines and splits the errors over several annotations. When a
test fails, the CTest logs are also uploaded as the `test-logs` artifact.

```{toctree}
:hidden:

continuous_integration/extension_linux
```
