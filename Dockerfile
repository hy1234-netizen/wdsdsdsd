
FROM ubuntu:24.04 AS build

WORKDIR /app

RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    libasio-dev \
    libpq-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

COPY . .

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
RUN cmake --build build -j2

FROM ubuntu:24.04

WORKDIR /app

RUN apt-get update && apt-get install -y \
    libpq5 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /app/build/main /app/main

COPY index.html .
COPY poems.html .
COPY write.html .
COPY style.css .

ENV PORT=10000

EXPOSE 10000

CMD ["./main"]
