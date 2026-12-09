# Regenerate the diagrams in ../Images from source
# Needs: python3 + matplotlib + pillow, graphviz (dot), mermaid-cli (mmdc)
IMG = ../Images

all: $(IMG)/fig2_1_arch.png $(IMG)/fig3_tinyml.png $(IMG)/fig3_seq.png drawings

$(IMG)/fig2_1_arch.png: arch.dot
	dot -Tpng -Gdpi=200 $< -o $@
$(IMG)/fig3_tinyml.png: tinyml.dot
	dot -Tpng -Gdpi=200 $< -o $@
$(IMG)/fig3_seq.png: seq.mmd mermaid.json
	mmdc -i seq.mmd -o $@ -c mermaid.json -s 2 -b white
drawings: draw2.py
	python3 draw2.py

.PHONY: all drawings
