# Native development image: engine tests, fake UPS, UI tooling (runs on the host architecture).
# Same image as CrystalDiskInfo for DSM (cdi-dsm-dev), with NUT's clients for cross-checks.
FROM debian:12-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      g++ make python3 ca-certificates nut-client xxd file curl procps util-linux \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
