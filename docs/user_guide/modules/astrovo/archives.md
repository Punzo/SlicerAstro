# The archives

The tab **Archives** of the sky browser lists the services that a search asks. A switch turns each one on or off, and the choice
is saved at once.

| Archive | Data | At first |
|---|---|---|
| CADC | the data of many observatories, the VLASS images included | on |
| CASDA | ASKAP and other telescopes of CSIRO | on |
| ALMA | the products of each observation | on |
| ESO | the telescopes of ESO, MUSE included | on |
| JVO | the Nobeyama 45 m telescope, and the ALMA files in FITS | on |
| CDS | the [surveys of the CDS](surveys.md) | on |
| MAST, GAVO, ESA JWST | less often useful for line data, and slower | off |
| ASTRON | the service often does not answer | off |

NRAO has a TAP service, but its table holds the visibilities of the VLA and links to pages of its portal, not to files.

## Add an archive

Every TAP service with an ObsCore table can be added, by its address or from the registry of the Virtual Observatory. **Find in the
registry** lists the services with this table, the radio ones first. Narrow the list with a keyword (e.g. ASKAP, VLBI, LOFAR) or
a waveband, and click **Add to the archives**.

## Archives with an account

Some archives need an account to download their data, e.g. CASDA (a CSIRO OPAL account). Their results are found without it; to
download, click **Sign in…**. The password can be kept in the keyring of the system.

## Packages of ALMA

ALMA delivers an observation as packages: tar files, often of several GB. The browser lists the files inside them one by one, the
cube of the result first, each with its cutout service. You download only the cube that you need, or a part of it.

## The weekly check

Every week a workflow of the repository (`vo-services.yml`) asks the archives as the sky browser does: an ObsCore query and a
search around NGC 4636. It also asks the name resolvers, the pictures and the registry. The table is in the summary of each run.
The same check runs from a terminal:

```
PYTHONPATH=AstroVO/Python python -m AstroVOLib.network
```
