# Credits and acknowledgements

The same information is in the application, in **About** (`F1`), **Credits**.

## Authors

**Davide Punzo** ([punzodavide@hotmail.it](mailto:punzodavide@hotmail.it)) and **Thijs van der Hulst**, Kapteyn Astronomical
Institute, University of Groningen.

## Funding

SlicerAstro was supported by the European Research Council (grant nr. 291531) and by the 3D Slicer community.

## Thanks

Special thanks to **Mpati Ramatsoku** for the WEIN069 data cube, the sample data of SlicerAstro since its first version. The
cube is from the WSRT Zone of Avoidance Perseus-Pisces Filament survey (Ramatsoku et al. 2016, MNRAS 460, 923).

The other samples come from public surveys and archives. [Sample data](../user_guide/sample_data.md) lists the source of each
one, and the release notes of [SampleData-v2](https://github.com/Punzo/SlicerAstro/releases/tag/SampleData-v2) have the
acknowledgements requested by each survey.

## Built with

| Software | Used for | Authors |
| --- | --- | --- |
| [3D Slicer](https://www.slicer.org), VTK, CTK, Qt | the platform: views, volume rendering, segmentations, interface | the 3D Slicer, VTK, CTK and Qt communities |
| [CFITSIO](https://heasarc.gsfc.nasa.gov/fitsio/) | FITS files | NASA |
| [WCSLIB](https://www.atnf.csiro.au/people/mcalabre/WCS/) | sky and spectral coordinates | M. Calabretta |
| [ERFA](https://github.com/liberfa/erfa) | reference frames | the liberfa project |
| [3DBarolo](https://github.com/editeodoro/Bbarolo) | tilted-ring models | E. Di Teodoro |
| [FFTW](https://www.fftw.org) | Fourier transforms, for 3DBarolo | M. Frigo, S. G. Johnson |
| [astropy reproject](https://github.com/astropy/reproject), from [Montage](http://montage.ipac.caltech.edu) | the exact overlap in the reprojection | T. Robitaille et al.; J. Good, Caltech/IPAC |
| [SlicerVirtualReality](https://github.com/KitwareMedical/SlicerVirtualReality) | the connection to the headset | the SlicerVirtualReality contributors |
| [FFmpeg](https://ffmpeg.org) | movies | the FFmpeg developers |

The algorithms of the reprojection follow astropy reproject, CASA, Miriad and Montage. The licences of all the parts are in
[Licence](license.md).

## Design, sky and music

- **Fonts**: Atkinson Hyperlegible Next and Mono, Braille Institute of America (SIL Open Font Licence 1.1).
- **Logo, icons and the Observatory and Daylight themes**: SlicerAstro.
- **The sky in virtual reality**: the Milky Way panorama of
  [ESO/S. Brunier](https://www.eso.org/public/images/eso0932a/) (CC BY 4.0, reduced to 4096 × 2048).
- **The music in virtual reality**: Gustav Holst, *Venus, the Bringer of Peace* (The Planets), rendered with MuseScore 4 by
  [Omega13a](https://commons.wikimedia.org/wiki/File:The_Planets,_Op.32_%E2%80%93_Gustav_Holst.ogg) (CC BY 4.0; cut from the
  whole suite, with fades at both ends).

## In your paper

If SlicerAstro is useful for your research, please cite it: [Citing SlicerAstro](citing.md) has the references, also for the
methods you used.
