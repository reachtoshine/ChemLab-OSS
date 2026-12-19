# Public launch checkpoint

## Baseline and implementation

The independently audited public GPL-3.0-only repository starts this phase
at `487a75e`. The desktop release is source-only `v1.0.0-rc.2`. The
corresponding public-source local Windows package and the reviewed
`workstation-03` agree on all 61 desktop app/UI build inputs.

The web implementation lives under `website/app/`. GitHub Pages hosts the
front end and same-origin RDKit WebAssembly. The site uses the real Windows
screenshot, offers English and Korean navigation, and links launch, release,
source, contribution, support, license, and installation resources.
Production download metadata reads published GitHub Releases with no manually
maintained file sizes or checksums. The site displays an accurate source
candidate status while a stable asset set is absent.

The [web guide](WEB_EDITION.md) records the architecture, data and scientific
tolerances. The [feature matrix](WEB_FEATURE_PARITY.md) lists desktop-only
workflows and remaining interoperability limits.

The website and workbench were inspected using native browser screenshots at
1440 × 900 CSS pixels (English, dark, selected oxygen in ethanol) and 390 × 844
CSS pixels (Korean, light, reaction equation). Visual review found and fixed
an editor toolbar below the desktop viewport and incorrectly wrapped rate
constant labels on mobile. [Verified web capture](../website/web-editor.png)

Local implementation checks include 20 web and desktop-parity tests, 24
browser checks across Chrome for Testing, Edge, Firefox and Playwright
WebKit, 443 Python tests, and 30 QML tests. Playwright WebKit is an engine
check and does not replace Safari on macOS or iOS. Windows Release CTest
passed all six targets, including native import of a browser-generated
molecular project under a Korean filename.

The existing internal RC.2 installer and portable ZIP match their SHA256SUMS
on this workstation. That check does not constitute a clean Windows install
or public release verification.

## Windows production gates

- **NUBASE2020.** The reviewed source contains the parser and pinned location.
  The desktop internal packager embeds the standalone raw ASCII table. The
  paper's CC BY 3.0 language does not identify the separately hosted mirror
  bytes. Obtain permission for those bytes, or ship a reviewed article-based
  equivalent, or implement a first-use local import with a separately tested
  offline workflow. The web preview implements a local file import.
- **Qt, CPython and bundled native code.** The internal Qt 6.12.0 and CPython
  3.11.9 pair needs a current patch review and exact Corresponding Source
  access. A project source snapshot is not the complete Qt Corresponding
  Source. Align the Qt, Python and compiler runtime inventory with the
  reviewed kit and chosen license path. See [redistribution](REDISTRIBUTION.md).
- **Windows environments.** Current visual evidence includes actual system
  200% scaling. Obtain native clients at 100%, 125% and 150%, and an independent
  clean Windows x64 installation with and without VC++ runtime, representative
  graphics hardware, Korean paths and uninstallation evidence.
- **Release task.** Once the gates above are verified, update the desktop
  version and notes, rerun packaging and clean-install verification from the
  approved commit, preserve the corresponding source, verify SHA256SUMS,
  publish the stable release, and then verify the public binary URLs and hashes.

The current GitHub tag stays at the tested source release. Local installer and
ZIP from previous internal verification do not establish public redistribution
readiness.

## Next milestones

1. Expand transferable project state and geometry to desktop projects with
   conformers, measurements and cached runs. Test lossless import and restore.
2. Reuse isolated science workers for configurable conformers, reaction rules,
   atom mapping and mechanisms. Measure response bounds before adding hosting.
3. Extend verified numerical parity to decay chains and stochastic experiments,
   then complete the chart, learning and repository release gates above.
