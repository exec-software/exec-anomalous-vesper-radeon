# ADR 0007 — Use the Vesper driver area

Accepted on 2026-12-27.

The repository is `exec-anomalous-vesper-radeon`. The area is `vesper`
for all drivers. The project is `radeon` for this AMD display implementation.
It mounts at `vesper/radeon` in Anomalous. The corresponding Djinn and NIL
manifests name the project `radeon`. Its Ny module is `vesper.radeon`.
The function names `exec_anomalous_vesper_radeon_probe` and
`exec_anomalous_vesper_radeon_description` sort together. A prefix
search for `exec_anomalous_vesper_` covers every driver.

This corrects the initial area assignment in ADR 0006. A familiar remains
the OS term for a driver vessel. Area-first names let the planned CI and
system update services associate repositories with versioned packages.
A repository rename alone does not publish an installable update.
