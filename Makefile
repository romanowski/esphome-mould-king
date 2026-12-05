CONFIG ?= mk-bridge.yaml
DC := docker compose
ESPHOME := $(DC) run --rm esphome

.PHONY: help config compile ota logs clean test dashboard dashboard-stop factory

help:
	@echo "make config            validate $(CONFIG)"
	@echo "make compile           build firmware (in Docker)"
	@echo "make factory           print path of the factory .bin for the first USB flash via https://web.esphome.io"
	@echo "make ota IP=x.x.x.x    build + flash over WiFi"
	@echo "make logs IP=x.x.x.x   stream device logs over WiFi"
	@echo "make test              run host unit tests (cipher vs. reference)"
	@echo "make dashboard         start ESPHome dashboard on http://localhost:6052"

config:
	$(ESPHOME) config $(CONFIG)

compile:
	$(ESPHOME) compile $(CONFIG)

factory: compile
	@echo "Flash this file at https://web.esphome.io (Chrome/Edge, USB):"
	@find .esphome/build -name 'firmware.factory.bin' -path '*/build/*' | head -1

ota:
	@test -n "$(IP)" || (echo "usage: make ota IP=<device ip>"; exit 1)
	$(ESPHOME) run $(CONFIG) --device $(IP) --no-logs

logs:
	@test -n "$(IP)" || (echo "usage: make logs IP=<device ip>"; exit 1)
	$(ESPHOME) logs $(CONFIG) --device $(IP)

clean:
	$(ESPHOME) clean $(CONFIG)

test:
	$(DC) run --rm --build test sh tests/run.sh

dashboard:
	$(DC) --profile dashboard up -d dashboard
	@echo "ESPHome dashboard: http://localhost:6052"

dashboard-stop:
	$(DC) --profile dashboard down
