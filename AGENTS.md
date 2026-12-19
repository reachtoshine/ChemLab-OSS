# Agent Instructions for ChemLab

This file guides autonomous coding agents working on the ChemLab project.

## Before Making Changes

1. Read `overview.md` for project goals and scientific principles.
2. Read `docs/progress.md` for current implementation status and blockers.
3. Read `docs/architecture.md` for the JSON Lines protocol and system design.
4. Read `README.md` for build and test instructions.
5. Inspect the actual source files you plan to modify.
6. Run `git status` if a Git repository exists.

## Development Principles

- **Inspect before editing.** Read existing code to understand conventions, then follow them.
- **Small, incremental changes.** Prefer focused modifications over large rewrites.
- **Preserve working functionality.** Do not break existing features when adding new ones.
- **Follow existing patterns.** Match naming conventions, code style, and architecture.
- **Avoid unnecessary dependencies.** Do not add libraries without a clear need.
- **Run tests.** Execute `python3 -m pytest -v` and the CMake test suite after changes.
- **Validate scientific calculations.** Check units, reference values, and plausibility.
- **Never claim a test passed unless you ran it** and observed the output.
- **Review diffs.** Run `git diff` before committing to check for unintended changes.
- **Report honestly.** State what was completed, what failed, and what remains.

## Architecture Summary

```
QML (ui/Main.qml, ui/EditorPage.qml, ui/MoleculeCanvas.qml)
  → C++ Model (app/MoleculeEditorModel.cpp) — editor structure, Molfile V2000 IO
  → C++ Controller (app/ChemistryController.cpp)
    → QProcess → Python Worker (engines/chemistry/worker.py)
      → RDKit for molecular analysis (SMILES or Molblock in, results out)
```

- **UI:** Qt Quick/QML in `ui/`. Handles input and display only.
- **Editor model:** C++ in `app/MoleculeEditorModel.*`. Owns the drawn structure; no chemistry logic (RDKit validates everything).
- **Controller:** C++ in `app/`. Manages worker lifecycle, request state, JSON parsing, QML properties. Request kinds: SMILES analysis, Molblock analysis, SMILES import.
- **Engine:** Python in `engines/chemistry/`. Performs chemical calculations using RDKit.
- **Protocol:** JSON Lines over stdin/stdout (see `docs/interfaces.md`). Stderr is for diagnostics only.
- **Tests:** `tests/test_worker.py` (pytest), `tests/tst_chemistrycontroller.cpp`, `tests/tst_moleculeeditormodel.cpp`, `tests/tst_chemistrygui.cpp` (end-to-end UI + worker; needs an RDKit-capable Python and skips visibly otherwise).

## What NOT to Do

- Do not run `git reset --hard`, `git clean -fdx`, or `git push --force`.
- Do not delete or overwrite existing source files without understanding them.
- Do not refactor unrelated modules while working on a specific task.
- Do not replace the build system or dependency manifest without authorization.
- Do not invent scientific facts or mark unvalidated chemistry as verified.
- Do not silently modify application code to make environment tests pass.
- Do not mix environment setup changes with application code changes.

## Build and Test Commands

### Python tests
```bash
python3 -m pytest tests/test_worker.py -v
```

### CMake build (Linux container)
```bash
cmake -S . -B build-linux -G Ninja
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
```

### CMake build (Windows — from project README)
```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$env:QTDIR"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```
