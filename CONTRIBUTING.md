# Contributing to ChemLab

Start from the [build guide](docs/BUILD.md), run the Python and Qt checks, and choose a scoped issue from the [roadmap](ROADMAP.md). Open an issue for changes you want to discuss before sending a pull request.

1. Reproduce the issue with a small synthetic example. Record the version and actual versus expected behavior. For scientific changes include source, model assumptions, units and numerical tolerance.
2. Keep the patch scoped. QML presents results, C++ owns editing and persistence, and Python handles scientific calculations. Follow the [protocol](docs/interfaces.md) and maintain compatibility with existing project files when changing data.
3. Run the affected tests and report exact results in the PR. For interface changes include the affected workflow and a real screenshot. For packaging changes verify the relocated binary or installer.
4. Request review. A maintainer reviews scientific evidence, tests, compatibility and relevant data and asset rights before merging. A new model or dataset needs a reviewable source and validation evidence. Revisions to sensitive areas also need the maintainer's review.

Any contributor can reproduce, propose fixes, document behavior or review a change. A maintainer owns triage, merge decisions, disclosure handling, release approval and license and data decisions. Maintainers confirm impact and reproduction before assigning a priority. Fixes with safety, data loss or security impact take precedence. Security reports use the private path in [SECURITY.md](SECURITY.md). Community conduct follows the [code of conduct](CODE_OF_CONDUCT.md).

The [maintainer guide](docs/MAINTAINERS.md) lists labels, triage steps and concrete starter issues.
