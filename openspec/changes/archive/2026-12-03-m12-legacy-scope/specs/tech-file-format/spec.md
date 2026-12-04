## ADDED Requirements

### Requirement: Router technology section grammar
The technology file `router` section SHALL be parsed with the following grammar, each statement on one line, keywords compared case-sensitively by exact string match:

```ebnf
router_section = "router" , NL , { router_stmt , NL } , "end" ;
router_stmt    = layer_stmt | contacts_stmt | grid_stmt ;
layer_stmt     = ( "layer1" | "layer2" ) , type_name , width , { obstacle_types , separation } ;
contacts_stmt  = "contacts" , type_name , width , [ metal_surround , poly_surround ] ;
grid_stmt      = "gridspacing" , integer ;
obstacle_types = type_list ;      (* comma-separated type names / aliases, as in other tech sections *)
width          = integer ;        (* > 0 *)
separation     = integer ;        (* >= 0 *)
metal_surround = integer ;        (* >= 0, must be an integer literal *)
poly_surround  = integer ;        (* >= 0, must be an integer literal *)
```

The channel and gate-array routers that used this section were removed from Hefesto's scope on 2026-12-03 (Q-LEGACY-149), but technology files keep it. Every line SHALL therefore be checked as Magic checks it, in both `magic-compat` modes, and SHALL be kept with the technology as written. The PostScript label offset reads the `layer1` and `layer2` widths (capability `plot-output`, Requirement "PostScript labels"; 2 when absent or not positive). The values Magic derives at the end of the section (contact offset, per-type paint separations, subcell separations, and their rescaling by `scalegrid`) SHALL NOT be computed: only the removed `route tech` command printed them (Q-LEGACY-150).

Each error SHALL be reported at its line as TECH-ROUTER-001. Processing then continues, and the load SHALL NOT fail because of it. Numbers are read as C `atoi` reads them:
- wrong field count: `Wrong number of arguments in router %s statement.` This covers `layer1`/`layer2` with fewer than three fields, or with an odd trailing field (all complete type/separation pairs are checked first); `contacts` with other than three or five fields; and `gridspacing` with other than two.
- non-positive width: `Layer1 width must be positive; %d is illegal.`, `Layer2 width must be positive; %d is illegal.`, `Contact width must be positive; %d is illegal.`
- negative separation: `Layer1 obstacle separation must be positive; %d is illegal.` or `Layer2 obstacle separation must be positive: %d is illegal.` (with a colon, as Magic prints it)
- surround: `Metal contact surround "%s" isn't integral.`, `Metal contact surround "%s" mustn't be negative.` and the same two for `Poly`
- non-positive grid spacing: `Gridspacing must be positive; %d is illegal.`
- any other keyword: `Unknown router statement "%s".`

An unknown or ambiguous type name or type list SHALL report the usual type-name message of the technology reader. That message does not fail the load either.

Compatibility: exact
(Magic ref: router/rtrTech.c:70-330, scmos/scmos.tech.in router section)

#### Scenario: scmos router section
- **GIVEN** the section `layer1 metal1 3 allMetal1 3` / `layer2 metal2 3 allMetal2 4 allPoly,allDiff 1` / `contacts m2contact 4` / `gridspacing 8`
- **WHEN** the technology is loaded, in either `magic-compat` mode
- **THEN** no router message is reported, the load succeeds and the four lines are kept with the technology

#### Scenario: Negative separation ignored
- **GIVEN** `layer1 metal1 3 poly -1`
- **WHEN** the line is parsed
- **THEN** the error `Layer1 obstacle separation must be positive; -1 is illegal.` is reported and the technology still loads

#### Scenario: PDK technology files
- **GIVEN** the sky130A, gf180mcuD or ihp-sg13g2 technology file, whose `router` section is empty
- **WHEN** it is loaded in either `magic-compat` mode
- **THEN** no router message is reported and the load succeeds

## MODIFIED Requirements

### Requirement: Section registry and prerequisites

The loader SHALL recognize exactly the sections in the table below, in this registration order. The section number is its position in the table, starting at 0. The loader SHALL enforce the listed prerequisites and the required/optional status.

Compatibility: exact

| # | Section name (alias) | Prerequisites (must already be read) | Status | Owner capability |
|---|---|---|---|---|
| 0 | `tech` | none | required | tech-file-format |
| 1 | `version` | none | optional | tech-file-format |
| 2 | `planes` | none | required | tech-layers-and-planes |
| 3 | `types` | planes | required | tech-layers-and-planes |
| 4 | `styles` | types | required | tech-styles-section |
| 5 | `contact` (`images`) | types, planes | required | tech-contacts-and-stacking |
| 6 | `aliases` | planes, types, contact | optional | tech-layers-and-planes |
| 7 | `compose` | types, planes, contact | required | tech-compose-and-connect |
| 8 | `connect` | types, planes, contact | required | tech-compose-and-connect |
| 9 | `cifoutput` | none | required | mask-* |
| 10 | `cifinput` | none | required | mask-* |
| 11 | `mzrouter` | types, planes | optional | router capabilities |
| 12 | `drc` | types, planes | required | drc-* (two handlers: DRC rules, then plowing rules derived from the same lines) |
| 13 | `lef` | types, planes | optional | lef-* |
| 14 | `extract` | types, connect | required | extract-* |
| 15 | `wiring` | types | optional | wiring capability |
| 16 | `router` | types | optional | this capability (Requirement "Router technology section grammar") |
| 17 | `plowing` | types, connect, contact | optional | plow capability |
| 18 | `plot` | types | optional | plot capability |

The loader checks prerequisites when it reads a header line. If any prerequisite has not been read (or is not excluded by a partial reload; see capability `tech-loading-and-scaling`), the loader SHALL report `Section <name> appears too early.` and `\tMissing prerequisite sections:`. It then lists each missing section name, in registration order, on its own line prefixed by two TABs. The whole section is then skipped.

After the whole file has been read, the loader SHALL report `Section "<name>" was missing from <file>.` for every required section that was not read and is not excluded. These are reported in registration order, and each one makes the load fail.

Header matching is exact. A section name that differs only in case, such as `Planes`, is unrecognized.

A Magic build without the CIF, router, plot or LEF modules registers do-nothing handlers for those sections, except `lef`, which is then unrecognized. Hefesto SHALL register every section in the table.

(Magic ref: utils/main.c:631-716, utils/tech.c:358-403, utils/tech.c:696-706, utils/tech.c:773-784)

#### Scenario: Types before planes
- **GIVEN** a file whose first section is `types` with no earlier `planes` section
- **WHEN** it is loaded
- **THEN** the loader reports `Section types appears too early.` followed by the missing prerequisite `planes`
- **AND** the `types` section is skipped, and at the end `Section "types" was missing from <file>.` is reported and the load fails

#### Scenario: Optional sections may be omitted
- **GIVEN** a file containing only the sections tech, planes, types, styles, contact, compose, connect, cifoutput, cifinput, drc and extract, each possibly empty
- **WHEN** it is loaded
- **THEN** no missing-section error is reported

#### Scenario: Images alias
- **GIVEN** a section header `images`
- **WHEN** it is read
- **THEN** the lines are handled exactly as for a `contact` section
