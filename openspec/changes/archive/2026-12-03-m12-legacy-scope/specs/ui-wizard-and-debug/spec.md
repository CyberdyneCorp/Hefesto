## MODIFIED Requirements

### Requirement: Layout wizard commands
Hefesto SHALL NOT be required to match the layout client's wizard commands; they MAY be implemented as developer tools. Magic provides (informative):

| Command | Effect |
|---|---|
| `*coord` | prints the point, box, root cell and edit cell rectangles. Each is given in root coordinates (`r=(x,y)::(x,y)`) and, when the edit cell is in that root, in edit coordinates (`e=…`). |
| `*extract [args]` | extractor debugging (owned by the extraction capability) |
| `*plow cmd [args]` | plow debugging (owned by `plow`) |
| `*psearch plane count` | times point searches over the box area |
| `*tsearch plane count` | times area searches over the box area |
| `*showmem [file]` | prints internal memory use |
| `*showtech [file]` | dumps the internal technology tables |
| `*tilestats [file]` | prints tile-use statistics |
| `*watch [plane] [demo] [types]` | tile-structure overlay (see Requirement: Tile structure overlay) |

With the router modules, these are added: `*garoute`, `*groute`, `*iroute`, `*mzroute` and `*seeflags`. `*iroute` and `*mzroute` are owned by the maze-router capabilities; `*garoute`, `*groute` and `*seeflags` belong to the channel and gate-array routers, which were removed from scope, and fail with UI-SCOPE-001 (capability `ui-command-dispatch`, "Commands of removed capabilities").

Compatibility: informative
(Magic ref: dbwind/DBWcommands.c:200-230, dbwind/DBWcommands.c:670-720, commands/CmdWizard.c:86-1300)

#### Scenario: coord output
- **GIVEN** a box at (0,0)-(10,10) in the edit cell's root, with the edit cell at the root
- **WHEN** `*coord` is executed
- **THEN** a line starting with `Box:` and containing `r=(0,0)::(10,10)` and `e=(0,0)::(10,10)` SHALL be printed
