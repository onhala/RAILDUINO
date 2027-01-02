# Copyright (C) 2026-2027  Ondřej Hala
# SPDX-License-Identifier: GPL-3.0-or-later
# Prostředí pro překlad firmwaru a simulátor.  Použití: tests/sim/README.md
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    python3 gcc g++ libc6-dev arduino-builder arduino-core-avr arduino-ctags gcc-avr avr-libc binutils-avr libsimavr-dev libelf-dev ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /repo/tests/sim
ENTRYPOINT ["python3", "run.py"]
