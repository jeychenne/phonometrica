#!/usr/bin/env python3
"""Create the files of this folder, read by tools/test_xlsx.cpp: the same table saved by several programs.

Usage: python3 make_fixtures.py    (needs openpyxl, LibreOffice, and R with the packages writexl and openxlsx)

The expected values are written in tools/test_xlsx.cpp, not computed here.
"""
import datetime as dt
import os
import shutil
import subprocess
import tempfile

import openpyxl
from openpyxl.cell.rich_text import CellRichText, TextBlock
from openpyxl.cell.text import InlineFont

here = os.path.dirname(os.path.abspath(__file__))
tmp = tempfile.mkdtemp()

# openpyxl. Formulas are written without a value.
wb = openpyxl.Workbook()
notes = wb.active
notes.title = "Notes"
notes["A1"] = "hidden sheet"
notes.sheet_state = "hidden"
ws = wb.create_sheet("Données é & <1>")
wb.active = 1
ws.append(["mot", "F1 [Hz]", "voisé", "date", "heure", "moment", "formule", "erreur", "locuteur"])
ws.append(["ɛ̃fɑ̃ 😀 <&>", 512.25, True, dt.date(2026, 12, 30), dt.time(14, 5), dt.datetime(2026, 12, 30, 14, 5, 30),
           "=B2*2", "#N/A", "007"])
ws.append([None] * 9)
ws.append([" deux\nlignes ", 0.1, False, dt.date(1900, 1, 1), dt.time(0, 0, 1), dt.datetime(1999, 1, 1), '="a"&"b"', "#DIV/0!", "s\u00a01"])
ws.append([CellRichText("en ", TextBlock(InlineFont(b=True), "gras"), " ici"), -1e-300, None, None, None, None, None, None, "_x000D_"])
ws.append(["fusion", None, None, 46386])
ws.merge_cells("A6:C6")
ws.append(["masquée", 3])
ws.row_dimensions[7].hidden = True
ws["B4"].number_format = "0.00"
wb.save(os.path.join(here, "openpyxl.xlsx"))

# Several sheets, one of which is hidden, for the choice of the sheet.
wb = openpyxl.Workbook()
speakers = wb.active
speakers.title = "Speakers"
for row in [["Speaker", "Age"], ["ana", 31], ["bo", 42]]:
    speakers.append(row)
words = wb.create_sheet("Words & codes")
for row in [["Word", "Freq [log]", "Code"], ["w1", 1.5, "01"], ["w2", 2.25, "02"], ["w3", 3, "03"], ["w4", "=1+1", "04"]]:
    words.append(row)
old = wb.create_sheet("Old")
old.append(["x"])
old.sheet_state = "hidden"
wb.save(os.path.join(here, "sheets.xlsx"))

# LibreOffice calculates the formulas.
subprocess.run(["soffice", "-env:UserInstallation=file://" + tmp + "/profile", "--headless", "--convert-to", "xlsx",
                "--outdir", tmp, os.path.join(here, "openpyxl.xlsx")], check=True, stdout=subprocess.DEVNULL, timeout=100)
shutil.copy(os.path.join(tmp, "openpyxl.xlsx"), os.path.join(here, "libreoffice.xlsx"))

# R.
script = os.path.join(tmp, "fixtures.R")
with open(script, "w", encoding="utf8") as f:
    f.write('''
a <- commandArgs(TRUE)
d <- data.frame(mot = c("\\u025b\\u0303f\\u0251\\u0303", "a & b", NA), F1 = c(512.25, NA, 0.1), `voisé` = c(TRUE, FALSE, NA),
                date = as.Date(c("2026-12-30", "1970-01-01", NA)),
                moment = as.POSIXct(c("2026-12-30 14:05:30", "2000-02-29 00:00:00", NA), tz = "UTC"),
                locuteur = c("007", "", "x"), check.names = FALSE)
writexl::write_xlsx(list(R = d), a[1])
openxlsx::write.xlsx(list(R = d), a[2])
''')
subprocess.run(["Rscript", script, os.path.join(here, "writexl.xlsx"), os.path.join(here, "openxlsx.xlsx")], check=True)
shutil.rmtree(tmp)
