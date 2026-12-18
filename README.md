# Carnage-New

**Carnage-Lite [Diamond]** is a toned-down 1v1 checkpoint of Carnage-Lite running natively in C++ (RLBot v5 + LibTorch) for the public RLBot v5 Botpack.

## Architecture
- **Inference:** Native C++20 (`CarnageCore`) using `torch::nn::Sequential` (`127 -> 2048 -> 2048 -> 1024 -> 108` with `LayerNorm` + `ReLU`), `DefaultObsPadded(2)`, and `CarnageAction` (108 actions).
- **Runtime:** Lightweight launcher (`CarnageNew` / `CarnageNew.exe`) resolves RLBot's shared `torch-archive` (LibTorch 2.4.1 CPU) and starts `000-runtime/CarnageCore` — zero bundled `libtorch` binaries, zero RocketSim/collision meshes.
- **Build:** Built for both Linux (`x86_64-unknown-linux-gnu`) and Windows (`x86_64-pc-windows-msvc`) via `bob` and `cpp.Dockerfile`.
