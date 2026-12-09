# Build the report PDF (needs a TeX distribution with latexmk: TeX Live or MiKTeX)
main.pdf: main.tex Chapters/*.tex Images/*
	latexmk -pdf -interaction=nonstopmode main.tex

figures:
	$(MAKE) -C figures

clean:
	latexmk -c

.PHONY: figures clean
