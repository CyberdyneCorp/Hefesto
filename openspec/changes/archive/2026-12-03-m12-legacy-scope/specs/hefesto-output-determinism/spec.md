## MODIFIED Requirements

### Requirement: Name-keyed hash order is reproduced
Wherever Magic's output order, or a choice that changes a result, comes from iterating a Magic string hash table whose keys are names (requirement "Magic string hash table"), Hefesto SHALL reproduce Magic's order exactly, so that the output is byte-identical. Such an order depends only on names and insertion history. In several places it decides results that canonicalized comparison cannot hide, such as the LEF layer-map winner and implicit SPICE port numbering. This covers:
- netlist device, subcircuit, instance and flatten order, and implicit port numbering (capabilities `ext-flattening-hierarchy`, `netlist-spice-options`)
- LEF `-tech` LAYER blocks, PROPERTYDEFINITIONS keys, SITE blocks and the magic-type-to-LEF-layer winner (capability `lef-write`)
- DEF `VIAS`, `NONDEFAULTRULES` and BLOCKAGES order (capability `def-write`)
- `.ext` subcell and array `merge` groups (capability `extract-file-format`)

The only exceptions are the name-keyed records listed in requirement "Deterministic order where Magic's order is arbitrary", whose order never affects any result.

Compatibility: exact

(Hefesto decision: docs/decisions/cross-cutting.md#X-1)

#### Scenario: Layer-map winner follows hash order
- **GIVEN** a 32-bucket layer table holding route records `metal1` (bucket 11) and `met1` (bucket 6), both with magic type `m1`
- **WHEN** Hefesto writes LEF for paint of type `m1`
- **THEN** the paint SHALL be written under `LAYER met1 ;`, as Magic writes it, because bucket 6 is visited first
