# hefesto-plugin-test: rect-csv-io (PLUGIN-IO-01 through the harness; plugin-sdk "Golden layout test").
# Run with --tech tools/golden/authoring/drctest.tech; golden/top.mag is PLUGIN-IO-01's Magic capture.
snap internal
drc off
load top
expect_ok {import -format example.rect-csv three.csv}
expect_layout_equal top golden/top.mag
expect_diagnostics golden/import.jsonl
expect_error EXAMPLE-CSV-004 {import -format example.rect-csv bad.csv}
expect_diagnostics golden/bad.jsonl
expect_result 1 {llength [split [string trim [import -list]] \n]}
