# Report — Smart Greenhouse (IoT, HK261)

The project report is written in LaTeX. The diagrams are generated from code.

```
report/
├── main.tex            # preamble, cover page, chapter list
├── Chapters/           # Front, Ch1–Ch6, Refs, Appendix
├── Images/             # figures + screenshots used by the report
├── figures/            # diagram sources (Graphviz, Mermaid, matplotlib)
└── main.pdf            # compiled report
```

## Build the PDF

```bash
cd report
latexmk -pdf main.tex        # or: make
```

On Windows, install MiKTeX or TeX Live (both include `latexmk`), or upload the
`report/` folder to Overleaf and compile `main.tex` with pdfLaTeX.

GitHub Actions (`.github/workflows/report.yml`) also rebuilds `main.pdf` on every
push that changes `report/`; download it from the run's **Artifacts**.

## Regenerate the diagrams

```bash
cd report/figures
make            # needs python3 + matplotlib + pillow, graphviz, mermaid-cli
```

| Figure | Source |
|---|---|
| 2.1 System architecture | `figures/arch.dot` |
| 2.2 Functional decomposition | `figures/draw2.py` |
| 3.2 Wiring diagram | `figures/draw2.py` |
| 3.x Sequence diagram | `figures/seq.mmd` |
| 3.x TinyML pipeline | `figures/tinyml.dot` |

## Still to fill in

- Screenshots: a missing file in `Images/` shows a dashed **Insert screenshot** box
  with the expected file name (`hw_photo.jpg`, `node_console.png`, `sink_log.png`,
  `local_ui.png`, `tinyml_serial.png`, `notification_inbox.png`,
  `assistant_chat.png`, `test_log.png`). Drop the file in with that name and rebuild.
- Values in red brackets (`\todo{...}`): test measurements S1–S6, class/group code,
  video link and timestamps, contribution split.
