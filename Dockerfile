
FROM ubuntu:24.04 AS build

WORKDIR /app

# 빌드에 필요한 패키지 설치
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    libasio-dev \
    libpq-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Crow 프레임워크 다운로드 및 설치
RUN git clone --depth 1 --branch v1.3.4 \
    https://github.com/CrowCpp/Crow.git /tmp/Crow

RUN cmake -S /tmp/Crow -B /tmp/Crow/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr/local \
    -DCROW_BUILD_EXAMPLES=OFF \
    -DCROW_BUILD_TESTS=OFF \
    -DCROW_ENABLE_SSL=OFF \
    -DCROW_ENABLE_COMPRESSION=OFF

RUN cmake --build /tmp/Crow/build --target install -j2

# 시의 바다 프로젝트 빌드
COPY . .

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
RUN cmake --build build -j2

# =================================
# 실행 환경
# =================================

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
