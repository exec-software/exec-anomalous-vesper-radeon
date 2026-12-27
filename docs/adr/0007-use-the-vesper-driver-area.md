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

## Verification

Start with a clean clone of the renamed repository. Follow the
[setup and smoke checks](../../readme.md) and confirm Djinn finds
no deviations. Verify the project name `radeon` in both `djinn.radeon.nildata`
and `nil.project.nildata`. Check the version in the Djinn manifest. List the driver entry points with
`git grep -h '^pub fn exec_anomalous_vesper_radeon_' -- code/vesper | sort`.
In Anomalous, run `git submodule status vesper/radeon` and
`make vesper-smoke uniscreen-smoke` to check the pin and both consumers.
