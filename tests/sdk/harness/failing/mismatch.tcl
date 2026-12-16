# hefesto-plugin-test: a golden layout test that must fail and print the first differing line
# (plugin-sdk "Golden layout test"; golden/top.mag differs from the import on line 7).
snap internal
drc off
load top
expect_ok {import -format example.rect-csv three.csv}
expect_layout_equal top golden/top.mag
