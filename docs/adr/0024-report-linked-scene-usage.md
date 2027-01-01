# ADR 0024 — Report the last completed scene to Session

Accepted 2027-01-01.

## Context

The same Ny dial runs on a live Uniscreen and in the linked Radeon
presenter. An in-progress list would include different amounts of the
dial's own drawing depending on the order of the cards.

## Decision

Read Workspace's two bounded usage words after a successful draw and any
requested comparison, before resetting the composition. Return them through
display words 42 and 43 on the next frame. Clear the pair after the fixture
pass so the first application frame has no observation. The Ny presenter
decides whether to request a reading for the selected source.

## Tradeoffs

The reading trails the display by one successful presentation. It counts
draw commands and explicit layers against their limits, without GPU timing,
machine utilization, polling or a new packet format. Both sources include
desktop chrome and the meter itself.

## Verification

Run `./djinn run -- uniscreen-radeon-reference` and
`./djinn run -- uniscreen-radeon-smoke` in the matching Anomalous tree.
The fixtures assert an initially absent observation, empty and populated
scenes, and all 24 explicit layers. Existing pixel comparisons still run.
