FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl wget gnupg lsb-release \
        software-properties-common git cmake ninja-build xz-utils build-essential \
    && rm -rf /var/lib/apt/lists/*

RUN wget -qO /tmp/llvm.sh https://apt.llvm.org/llvm.sh \
    && bash /tmp/llvm.sh 19 \
    && apt-get install -y --no-install-recommends clang-19 lld-19 llvm-19 \
    && rm -rf /var/lib/apt/lists/* /tmp/llvm.sh

RUN curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal
ENV PATH=/root/.cargo/bin:$PATH
RUN cargo install xwin --locked \
    && xwin --accept-license splat --output /xwin \
    && rm -rf /root/.xwin-cache

RUN mkdir -p /opt/botpack-linux /opt/botpack-windows \
    && curl -fsSL https://github.com/VirxEC/pytorch-archive/releases/download/r-1/botpack_x86_64-linux.tar.xz | tar -xJ -C /opt/botpack-linux \
    && test -f /opt/botpack-linux/torch-archive/torch/share/cmake/Torch/TorchConfig.cmake \
    && curl -fsSL https://github.com/VirxEC/pytorch-archive/releases/download/r-1/botpack_x86_64-windows.tar.xz | tar -xJ -C /opt/botpack-windows \
    && test -f /opt/botpack-windows/torch-archive/torch/share/cmake/Torch/TorchConfig.cmake

COPY . /src

RUN cmake -G Ninja -S /src -B /build-linux -DCMAKE_BUILD_TYPE=Release \
        -DLIBTORCH_ROOT=/opt/botpack-linux/torch-archive/torch \
    && cmake --build /build-linux --target CarnageCore CarnageNew

RUN sed -i '/Zc:preprocessor/d' /src/cpp-interface/library/CMakeLists.txt \
    && cmake -G Ninja -S /src -B /build-windows -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain-clangcl.cmake \
        -DLIBTORCH_ROOT=/opt/botpack-windows/torch-archive/torch \
    && cmake --build /build-windows --target CarnageCore CarnageNew

RUN mkdir -p /out/x86_64-unknown-linux-gnu/000-runtime /out/x86_64-pc-windows-msvc/000-runtime \
    && cp /build-linux/CarnageNew /out/x86_64-unknown-linux-gnu/ \
    && cp /build-linux/CarnageCore /out/x86_64-unknown-linux-gnu/000-runtime/ \
    && cp /build-windows/CarnageNew.exe /out/x86_64-pc-windows-msvc/ \
    && cp /build-windows/CarnageCore.exe /out/x86_64-pc-windows-msvc/000-runtime/ \
    && cp /src/rlbot/POLICY.lt /out/x86_64-unknown-linux-gnu/ \
    && cp /src/rlbot/POLICY.lt /out/x86_64-pc-windows-msvc/ \
    && cp /src/LICENSE /out/x86_64-unknown-linux-gnu/LICENSE.txt \
    && cp /src/LICENSE /out/x86_64-pc-windows-msvc/LICENSE.txt

ENTRYPOINT ["tar", "--sort=name", "-C", "/out", "-cf", "-", "x86_64-unknown-linux-gnu", "x86_64-pc-windows-msvc"]
