# Standalone Dockerfile for ATC Nexus C++17 REST Backend (Render-ready)
# Build context: ./backend
FROM ubuntu:24.04 AS builder

RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ cmake ninja-build libsqlite3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . ./

RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build \
    && ./build/atc_tests

FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    libsqlite3-0 ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
RUN mkdir -p /app/data
COPY --from=builder /app/build/atc_server /app/atc_server

ENV PORT=8080
ENV ATC_DB_PATH=/app/data/atc_nexus.db
EXPOSE 8080

CMD ["/app/atc_server"]
