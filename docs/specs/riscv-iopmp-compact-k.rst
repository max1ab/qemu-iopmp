.. _riscv-iopmp-compact-k:

RISC-V IOPMP (compact-k) QEMU Design Specification
===================================================

Overview
--------

This document defines the QEMU implementation profile for a new RISC-V IOPMP
device based on the RISC-V IOPMP architecture specification (draft v0.9.0,
May 2024), constrained to the ``compact-k`` model.

The purpose of this document is to remove ambiguity before implementation by
pinning down:

- the implemented register map and bit semantics
- supported and unsupported architectural features
- reset values and write behavior (RW, WARL, W1C, W1SS)
- behavior for unimplemented optional registers/fields
- data-path enforcement and error reporting behavior


Scope
-----

This is a final implementation profile for QEMU.  It fixes the complete
software-visible behavior for the ``riscv-iopmp`` device under the compact-k
model, including:

- control-plane MMIO register behavior
- access-check semantics for I/O transactions
- violation reporting behavior and record update rules
- explicitly unsupported optional extensions


Integration Profile
-------------------

Machine integration
~~~~~~~~~~~~~~~~~~~

- Machine: ``-M virt,iopmp=on``
- MMIO base: ``0x10200000``
- MMIO size: ``0x10000`` (64 KiB)
- One IRQ output line is exposed and wired on ``virt`` to IRQ ``12``.

Device identity
~~~~~~~~~~~~~~~

- QOM type: ``riscv-iopmp`` (SysBus device)
- Spec model: compact-k (``HWCFG0.model = 0x4``)


Architectural Parameters
------------------------

The implementation profile fixes the following parameters:

- ``md_num``: 8
- ``rrid_num``: 8
- ``k`` (entries per memory domain): 8
- ``entry_num``: ``md_num * k = 64``
- ``prio_entry``: 64 (all entries are priority entries)

These parameters are implementation-configurable (rather than architecturally
fixed constants) to improve flexibility, as long as compact-k constraints are
preserved.

Notes:

- In compact-k, each memory domain has exactly ``k`` entries.
- Only ``MDCFG(0)`` is implemented and exposes ``k``.
- RRID to MD association follows isolation behavior:
  RRID ``s`` maps to MD ``s`` when ``s < md_num``.
  RRID ``s >= md_num`` is treated as unknown RRID.


Register Map
------------

All offsets are relative to device base address.

INFO block
~~~~~~~~~~

- ``0x0000 VERSION`` (RO)
  - ``vendor[23:0]``: implementation-defined constant
  - ``specver[31:24]``: ``0x09`` (for spec draft line used by this design)
- ``0x0004 IMPLEMENTATION`` (RO)
  - implementation-defined constant, non-zero
- ``0x0008 HWCFG0`` (RO except noted)
  - ``model[3:0] = 0x4`` (compact-k)
  - ``tor_en[4] = 1``
  - ``sps_en[5] = 0``
  - ``user_cfg_en[6] = 0``
  - ``prient_prog[7] = 0`` (wired low)
  - ``rrid_transl_en[8] = 0``
  - ``rrid_transl_prog[9] = 0`` (wired low)
  - ``chk_x[10] = 0``
  - ``no_x[11] = 0``
  - ``no_w[12] = 0``
  - ``stall_en[13] = 0``
  - ``peis[14] = 1`` (per-entry interrupt suppression supported)
  - ``pees[15] = 0``
  - ``mfr_en[16] = 0``
  - ``md_num[30:24] = 8``
  - ``enable[31]``: W1SS, reset ``0``
- ``0x000C HWCFG1`` (RO)
  - ``rrid_num[15:0] = 8``
  - ``entry_num[31:16] = 64``
- ``0x0010 HWCFG2`` (RO)
  - ``prio_entry[15:0] = 64``
  - ``rrid_transl[31:16] = 0``
- ``0x0014 ENTRYOFFSET`` (RO)
  - ``offset = 0x1800``

Programming protection (unsupported in this profile)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

- ``0x0030 MDSTALL``: reads ``0``, writes ignored
- ``0x0034 MDSTALLH``: reads ``0``, writes ignored
- ``0x0038 RRIDSCP``: reads ``0``, writes ignored

Configuration protection
~~~~~~~~~~~~~~~~~~~~~~~~

- ``0x0040 MDLCK``: reads ``0``, writes ignored
- ``0x0044 MDLCKH``: reads ``0``, writes ignored
- ``0x0048 MDCFGLCK``:
  - ``l[0] = 1`` (RO, compact-k requirement)
  - ``f[7:1] = 0`` (ignored in compact-k)
- ``0x004C ENTRYLCK``:
  - ``l[0]``: W1SS, reset ``0``
  - ``f[16:1]``: WARL, monotonic non-decreasing
  - entry ``i`` is locked when ``i < f``

Error capture and reporting
~~~~~~~~~~~~~~~~~~~~~~~~~~~

- ``0x0060 ERR_CFG``:
  - ``l[0]``: W1SS
  - ``ie/ire/iwe``: RW/WARL
  - ``ixe/rxe`` hardwired ``0`` when ``chk_x = 0``
  - ``rre/rwe``: WARL
- ``0x0064 ERR_REQINFO``:
  - ``v[0]``: W1C; reset ``0``
  - ``ttype/etype`` set by the first captured violation
- ``0x0068 ERR_REQADDR``: RO, low address bits of the first captured violation
- ``0x006C ERR_REQADDRH``: RO, high address bits of the first captured violation
- ``0x0070 ERR_REQID``:
  - ``rrid[15:0]`` from the first captured violation
  - ``eid[31:16]`` is the matched entry index, or ``0xffff`` for not-hit/unknown
- ``0x0074 ERR_MFR``: RO ``0`` (unsupported)
- ``0x0080..0x009C ERR_USER(0..7)``: RO ``0`` (not implemented)

MDCFG table
~~~~~~~~~~~

- ``0x0800 MDCFG(0)``:
  - ``t[15:0] = k = 8``
  - read-only in compact-k profile
- ``0x0804`` and above ``MDCFG(i>0)``:
  - read ``0``
  - writes ignored

SRCMD table
~~~~~~~~~~~

Compact-k (based on isolation model) omits SRCMD tables.

- ``0x1000`` table range reads ``0``
- writes ignored

Entry array
~~~~~~~~~~~

Base is ``ENTRYOFFSET = 0x1800``.

For ``i = 0..63``:

- ``ENTRY_ADDR(i)`` at ``0x1800 + i * 16``: WARL
- ``ENTRY_ADDRH(i)`` at ``0x1804 + i * 16``: WARL
- ``ENTRY_CFG(i)`` at ``0x1808 + i * 16``: WARL
  - implemented fields:
    - ``r[0]``, ``w[1]``
    - ``a[4:3]`` (OFF/TOR/NA4/NAPOT)
    - ``sire[5]``, ``siwe[6]`` (interrupt suppression for read/write violation)
  - unimplemented fields read ``0`` and ignore writes
- ``ENTRY_USER_CFG(i)`` at ``0x180C + i * 16``:
  - not implemented, read ``0``, writes ignored

Lock interaction:

- if ``ENTRYLCK.f > i``, writes to ``ENTRY_ADDR/ADDRH/CFG`` for entry ``i`` are
  ignored.


Access Check Semantics
----------------------

This profile enforces access checks on I/O transactions routed through the
IOPMP datapath:

- A transaction is described by ``(rrid, addr, size, access_type)`` where
  ``access_type`` is read or write.
- If ``HWCFG0.enable == 0``, the transaction is accepted and no error is
  captured.
- If ``HWCFG0.enable == 1``:
  - unknown RRID (``rrid >= rrid_num``) is illegal with ``etype = 0x06``
  - RRID ``s`` selects MD ``m = s``
  - candidate entries are ``i in [m * k, m * k + k)``
  - matching uses ``ENTRY_CFG.a`` with OFF/TOR/NA4/NAPOT encoding
  - lower entry index has higher priority
  - the first candidate that matches any byte of the transaction is the
    selected entry
  - selected priority entry must match all bytes; otherwise transaction is
    illegal with ``etype = 0x04`` (partial hit on a priority rule)
  - if selected entry matches all bytes and grants sufficient permission
    (``r`` for read, ``w`` for write), the transaction is allowed
  - if no matching entry exists, the transaction is illegal with ``etype = 0x05``
  - if selected matching entry lacks permission, transaction is illegal with
    ``etype = 0x01`` for read and ``etype = 0x02`` for write

Error handling for illegal transactions:

- bus response follows ``ERR_CFG.rre`` (read) / ``ERR_CFG.rwe`` (write)
  - ``0``: bus error
  - ``1``: success response with implementation-defined data for reads and
    success for writes
- capture record keeps first violation only when ``ERR_REQINFO.v == 0``
- ``ERR_REQINFO.v`` stays set until software writes ``1`` to clear it
- when ``v == 1``, subsequent violations do not overwrite captured fields

Interrupt generation:

- an interrupt is generated for illegal read/write only
- instruction-fetch interrupt is unsupported (``chk_x = 0`` and ``ixe = 0``)
- trigger condition:
  - illegal read: ``ERR_CFG.ie == 1`` and ``ERR_CFG.ire == 1``
  - illegal write: ``ERR_CFG.ie == 1`` and ``ERR_CFG.iwe == 1``
- per-entry suppression:
  - if the violating access is read and the matched violating entry has
    ``ENTRY_CFG.sire == 1``, interrupt is suppressed
  - if the violating access is write and the matched violating entry has
    ``ENTRY_CFG.siwe == 1``, interrupt is suppressed
  - suppression applies only when a violating entry is matched; for ``not hit``
    violations (``etype = 0x05``) and unknown RRID (``etype = 0x06``), no local
    suppression applies
- interrupt output is level-sensitive and tied to ``ERR_REQINFO.v``:
  - on first capturable violation, ``v`` becomes ``1`` and IRQ is asserted
  - IRQ remains asserted while ``v == 1``
  - writing ``1`` to ``ERR_REQINFO.v`` (W1C) clears ``v`` and deasserts IRQ


Behavior for Unimplemented Optional Features
--------------------------------------------

Unless otherwise specified above:

- unimplemented optional registers read as ``0``
- writes to unimplemented optional registers are ignored
- unimplemented optional fields within implemented registers read as ``0`` and
  ignore writes

This rule is intentionally strict in QEMU for deterministic software behavior.


Compatibility and Testing Contract
----------------------------------

The following are considered stable ABI for this implementation:

- base address on ``virt``: ``0x10200000``
- compact-k identification via ``HWCFG0.model = 0x4``
- ``MDCFGLCK.l = 1``
- ``MDCFG(0)`` read-only and equal to fixed ``k``
- entry-array offset and indexing scheme
- lock behavior for ``ENTRYLCK.f``
- RRID-to-MD mapping rule ``MD = RRID`` for ``RRID < md_num``
- all entries in the selected MD are priority-ordered by index
- deterministic error capture fields for first violation semantics

QTests must assert at least:

- INFO register readability and fixed model value
- compact-k constraints above
- read-only semantics of ``MDCFG(0)``
- monotonic/lock semantics for ``ENTRYLCK`` and entry writes
- allow/deny behavior for read and write with valid RRID
- priority ordering behavior among entries in one MD
- partial-hit behavior (``etype = 0x04``) for priority entries
- ``not hit`` and ``unknown RRID`` error typing
- first-fault retention and W1C clear on ``ERR_REQINFO.v``
- IRQ assert/deassert behavior linked to ``ERR_REQINFO.v`` and
  ``ERR_CFG.ie/ire/iwe`` gating
- local suppression behavior via ``ENTRY_CFG.sire/siwe``
