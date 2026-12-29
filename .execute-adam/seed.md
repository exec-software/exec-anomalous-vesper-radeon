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

For SDMA, query the discovery version on the EGL render node. Hardware
IP major and minor alone omit the stepping. In libdrm 2.4.125 the short
VA helper substitutes default access bits. Use the raw operation to retain
the permissions in [ADR 0010](../docs/adr/0010-submit-radeon-sdma-copies.md).
A successful GL import consumes the exported descriptor.

The private display update still passes through the existing Rite
metadata check before the supervisor sees its header. Keep the length
after the first 40 bytes divisible by three, including every short final
chunk. An 80-byte header failed at first presentation. A 76-byte header
admits 331 records in the same mailbox.

For the [guarded SDMA layout](../docs/adr/0012-scope-radeon-mappings-to-a-copy.md),
reserve the complete range before allocating any buffer objects. Keep
reservation, GPU mappings and CPU mappings separate in failure tests.
The CPU fixture must keep both destinations inaccessible until the last
successful unmap, including the source unmap after a completed fence.

For [SDM2](../docs/adr/0013-translate-sdma-addresses-in-the-guest.md), keep
the requested GPU address exact. Reserve before the queue is advertised.
Install the private checked guest packet only after both startup copies
have been retired. The 124-byte workspace header and the shared VRQ1
header have different offsets. Check the command address in addition to
the slot when exercising a failed fence or revocation.

For the [Ny transfer policy](../docs/adr/0015-drive-readback-lifetime-in-ny.md),
keep destination CPU access strictly after all three GPU releases. Staging
can contain new pixels even when CPU unmap fails. Publish only after both
the policy and the adapter confirm release. Never retry an uncertain unmap.
