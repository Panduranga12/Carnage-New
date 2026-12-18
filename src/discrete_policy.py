import os
import sys
from pathlib import Path

try:
    import torch
except ImportError:
    _candidates = ["../../torch-archive"]
    if getattr(sys, "frozen", False):
        _candidates.append(str(Path(sys.executable).resolve().parents[2] / "torch-archive"))
    for _torch_dir in _candidates:
        if os.path.isdir(_torch_dir) and _torch_dir not in sys.path:
            sys.path.insert(0, _torch_dir)
    import torch

import torch.nn as nn


class CarnageLitePolicy(nn.Module):
    """Feed-forward discrete policy matching GigaLearnCPP Model::seq (no shared head)."""

    def __init__(
        self,
        obs_size: int = 127,
        num_actions: int = 108,
        layer_sizes: tuple[int, ...] = (2048, 2048, 1024),
        add_layer_norm: bool = True,
    ):
        super().__init__()
        layers: list[nn.Module] = []
        last_size = obs_size
        for size in layer_sizes:
            layers.append(nn.Linear(last_size, size))
            if add_layer_norm:
                layers.append(nn.LayerNorm(size))
            layers.append(nn.ReLU())
            last_size = size
        layers.append(nn.Linear(last_size, num_actions))
        self.seq = nn.Sequential(*layers)

    def forward(self, obs: torch.Tensor) -> torch.Tensor:
        return self.seq(obs)

    def load_libtorch_checkpoint(self, policy_path: str, device: torch.device) -> None:
        scripted = torch.jit.load(policy_path, map_location=device)
        self.seq.load_state_dict(scripted.state_dict())
        self.eval()
