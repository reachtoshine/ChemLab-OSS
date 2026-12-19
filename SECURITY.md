# Security and privacy

## Supported versions and reporting

The maintained line is the current internal Windows candidate, `1.0.0-rc.2`. Older internal candidates are historical. Report vulnerabilities privately to the maintainer through the trusted distribution channel. Use GitHub private vulnerability reporting once it is configured and independently checked. Include the candidate version, impact and smallest safe reproduction. Redact personal paths, inputs and credentials. The maintainer coordinates disclosure and remediation and avoids public debug artifacts while a report is open.

## Local and network data

ChemLab has no application account. Explicit compound lookups can send a name, formula, CID or SMILES to NCBI PubChem. An editor lookup can send the drawn structure as isomeric SMILES. The app uses a bounded in-memory response cache. Turn off PubChem in Settings to use the offline catalog. Local projects can contain private molecular structures, inputs, outputs and run history. Opening them requires normal file trust, and local worker overrides should point to trusted executables or scripts.

## Candidate integrity

Check the candidate's `SHA256SUMS` against digests obtained from the same trusted distribution channel. Keep Windows security controls enabled. Internal artifacts are unsigned. The dedicated Windows candidate workflow is manual on a trusted ref. GitHub-hosted jobs process pull-request code. See the [redistribution review](docs/REDISTRIBUTION.md) for local scan scope and [publication gates](docs/publication.md) for pending release decisions.
