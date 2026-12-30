# XLSX files for the tests

One table saved by several programs, read by `tools/test_xlsx.cpp`:

| File | Program |
|---|---|
| `openpyxl.xlsx` | openpyxl (Python); the formulas have no value |
| `libreoffice.xlsx` | the previous file saved by LibreOffice, which calculates the formulas |
| `writexl.xlsx`, `openxlsx.xlsx` | the R packages of the same names |

`sheets.xlsx` (openpyxl) has two visible sheets and a hidden one, for the tests of the interface.

`make_fixtures.py` creates them. The special cases (other calendar, prefixes, damaged files...) are built by the test itself.

Missing: files saved by Excel (Windows and macOS) and by Google Sheets.
