# ChemLab — Project Overview

## What Is ChemLab?

ChemLab is a desktop scientific learning environment for exploring chemistry and nuclear physics through interactive models, calculations, and simulations. Its purpose is to make scientific structures and processes easier to inspect, experiment with, and understand—not to replace validated scientific references or professional laboratory tools.

The application is intended to bring molecule exploration, chemical-property analysis, reaction modeling, kinetics, thermodynamics, and nuclear processes together in one coherent workspace.

## Project Goals

1. **Explore molecular structures.** Create, inspect, import, and identify chemical structures using standard molecular representations.
2. **Understand molecular properties.** Calculate useful molecular descriptors and display sourced experimental properties separately from calculated or predicted values.
3. **Model chemical reactions.** Represent reactants and products, balance reaction equations where supported, and explore reaction progress and kinetics under explicitly stated assumptions.
4. **Explore thermodynamics.** Provide educational calculations and visualizations for relevant thermodynamic quantities and relationships.
5. **Explore nuclear processes.** Represent nuclides and model selected radioactive-decay and nuclear-reaction calculations, including conservation checks and energy changes.
6. **Make results inspectable.** Present results with units, conditions, assumptions, data provenance, and uncertainty where available.
7. **Support repeatable investigations.** Let users organize work into projects, save inputs and results, and return to previous investigations.
8. **Remain extensible.** Keep the application modular so additional scientific capabilities can be introduced without rewriting unrelated features.

## Intended User Experience

ChemLab should feel like a focused scientific workstation: a clear, modern desktop interface with a persistent application shell, task-oriented workspaces, readable result panels, and useful visualizations. The interface should favor clarity and efficient experimentation over decorative complexity.

Users should be able to move naturally from a molecular structure to its calculated properties, use supported species in a reaction study, inspect time-dependent results, and separately investigate nuclear systems.

## Planned Functional Areas

- **Molecule workspace:** 2D structure editing, structure import/export, validation, and structure identification.
- **Properties workspace:** molecular descriptors and lookup of sourced experimental data.
- **Reaction workspace:** reaction representation, equation balancing where applicable, and reaction-kinetics simulations.
- **Thermodynamics workspace:** educational thermodynamic calculations and visualizations.
- **Nuclear workspace:** nuclide data, radioactive decay, decay chains, nuclear-reaction bookkeeping, and Q-value calculations.
- **Project and results workspace:** saved projects, calculation history, plots, units, assumptions, and data-source information.

These are intended capabilities, not a claim that they have already been implemented. Actual implementation status belongs in `docs/progress.md`.

## Scientific and Engineering Principles

- **Correctness before breadth.** Prefer a smaller feature with validated behavior over a larger collection of unverified features.
- **Traceable results.** Distinguish experimental, tabulated, calculated, estimated, and model-predicted values. Record sources, conditions, assumptions, and uncertainty when available.
- **Explicit units.** Every physical quantity must have a clear unit or be explicitly dimensionless. Unit conversions should be tested.
- **Conservation and validation.** Encode appropriate checks such as elemental and charge balance in chemical reactions, and nucleon-number and charge conservation in nuclear processes. State the assumptions and scope of each model.
- **Preserve source input.** Keep original user-entered structures and inputs distinct from normalized or canonical forms so normalization does not silently erase information.
- **Separation of concerns.** Keep the interface, application orchestration, scientific engines, data access, and persistence logically separated.
- **Responsive interaction.** Long-running calculations must not block the UI thread. Work should report progress or status, handle cancellation where practical, and return useful errors.
- **Reproducibility.** Record sufficient input, settings, and version information to understand or repeat a calculation.
- **Honest limitations.** Do not present estimates as authoritative facts, and do not claim a calculation, build, or test succeeded unless it was actually performed.
- **Maintainable development.** Favor clear interfaces, automated tests, focused changes, and documented architectural decisions.

## Intended Technical Direction

The current planned direction is a Qt 6 Quick/QML desktop interface, a C++/Qt application core, and a Python-based chemistry calculation worker using RDKit, with SciPy available for numerical simulation. SQLite and project files are candidates for local persistence. A JSON Lines protocol over standard input/output is the initial candidate for communication with an out-of-process Python worker.

This is a planned direction, not a substitute for environment checks or technical validation. Specific libraries, versions, process boundaries, and packaging decisions should be confirmed during implementation and documented when changed. Nuclear calculations should have a clearly separated scientific pipeline from the chemistry engine, while sharing suitable presentation, units, provenance, and job-management conventions.

## Scope and Boundaries

ChemLab is an educational and exploratory simulator. It should explain model assumptions and limitations, use trustworthy reference data when available, and avoid implying that every predicted value or simulated mechanism is experimentally verified. Advanced quantum-chemistry calculations, exhaustive reaction prediction, or high-fidelity nuclear modeling should only be added when their computational requirements, data sources, and validation strategy are understood.

## Source of Truth for Project Information

- `overview.md` describes what ChemLab is, its intended goals, user experience, and enduring scientific and engineering principles.
- `docs/progress.md` records the verified current state of implementation, completed work, test evidence, blockers, and next actions.
- `docs/architecture.md` describes the actual and planned architecture in detail.
- `docs/interfaces.md` describes module contracts and inter-process protocols.
- `docs/decisions/` records significant technical decisions and the reasons for them.
- `README.md` explains environment setup, building, running, and testing.

Do not put changing progress reports or completion claims in this overview. Update `docs/progress.md` instead.
