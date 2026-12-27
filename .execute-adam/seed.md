# Vesper Radeon developer notes

Read the [driver overview](../readme.md), [decision record](../docs/adr/0006-vesper-discovery.md)
and [roadmap](../docs/roadmap.md) first. Keep the portable classifier free
of host services and run the smoke suite before changing its result codes.

The development board reports subclass 80. Looking only for VGA skips it.
Linux may expose a multifunction header. Mask bit 7 when checking the
header type. The first advertised panel mode only supports a memory estimate.

The Execute Starter Kit comes from
[610ead3](https://github.com/exec-software/exec/tree/610ead39ee131492a4c01c27546c0d43852876f5).
Retain the kit manifest beside the project manifest for the bundled tools.
