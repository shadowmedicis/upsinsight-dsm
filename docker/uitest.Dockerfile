# UI harness image: dev image + headless Chromium for screenshots of the interface.
FROM upsi-dsm-dev
RUN apt-get update && apt-get install -y --no-install-recommends chromium fonts-liberation \
    && rm -rf /var/lib/apt/lists/*
