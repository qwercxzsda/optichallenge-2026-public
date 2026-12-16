# All targets run from the repository root. Use an activated Python 3.12 environment.
PYTHON ?= python
BUILD_PYTHON ?= $(PYTHON)
JOBS ?= 4
NATIVE := ogc2026/baseline/src/native
BUILD_DIR := build/native

.PHONY: demo build data test benchmark crane check-geometry benchmark-geometry benchmark-solve compare-baseline compare-demo

demo: build
	$(PYTHON) examples/demo.py

build:
	cmake -S $(NATIVE) -B $(BUILD_DIR) -G Ninja -DCMAKE_BUILD_TYPE=Release \
		-DPython_EXECUTABLE="$$($(BUILD_PYTHON) -c 'import sys; print(sys.executable)')"
	cmake --build $(BUILD_DIR) --target _solver_cpp --parallel $(JOBS)

data:
	$(PYTHON) tools/fetch_data.py

test: build data
	$(PYTHON) examples/demo.py --check
	$(PYTHON) examples/crane_order.py --check
	cd ogc2026/baseline && $(PYTHON) -m unittest discover -s src/tests -t .

benchmark: build data
	$(PYTHON) ogc2026/run.py --prob-dir stage1_problems --problems prob_1.json \
		--workers 1 --nfp-threads 1 --repair-threads 1 --max-alns-iterations 10 \
		--json-output output/benchmark.json

crane: build
	$(PYTHON) examples/crane_order.py

check-geometry: build data
	$(PYTHON) tools/check_geometry.py

benchmark-geometry: build data
	$(PYTHON) tools/benchmark_geometry.py

benchmark-solve: build data
	$(PYTHON) tools/benchmark_solve.py

compare-demo: build
	$(PYTHON) tools/fetch_data.py --starter-only
	$(PYTHON) tools/compare_baseline.py --demo

compare-baseline: build data
	$(PYTHON) tools/compare_baseline.py
