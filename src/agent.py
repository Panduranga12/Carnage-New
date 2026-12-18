import os
import sys
from pathlib import Path
import numpy as np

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

from discrete_policy import CarnageLitePolicy
from obs import OBS_SIZE
from your_act import CarnageAction

ACTION_DISABLED_LOGIT = -1e10


def _resolve_resource(filename: str) -> str:
    if getattr(sys, "frozen", False) and hasattr(sys, "_MEIPASS"):
        return os.path.join(sys._MEIPASS, filename)
    return os.path.join(os.path.dirname(os.path.realpath(__file__)), filename)


class Agent:
    def __init__(self):
        self.action_parser = CarnageAction()
        self.num_actions = self.action_parser.num_actions

        policy_path = _resolve_resource("POLICY.lt")
        device = torch.device("cpu")

        self.policy = CarnageLitePolicy(
            obs_size=OBS_SIZE,
            num_actions=self.num_actions,
            layer_sizes=(2048, 2048, 1024),
            add_layer_norm=True,
        ).to(device)
        self.policy.load_libtorch_checkpoint(policy_path, device)
        torch.set_num_threads(2)

    def act(
        self,
        obs: np.ndarray,
        on_ground: bool,
        boost: float,
        has_flip_or_jump: bool,
        turtled: bool = False,
    ) -> np.ndarray:
        mask = self.action_parser.get_action_mask(on_ground, boost, has_flip_or_jump, turtled)
        with torch.no_grad():
            x = torch.as_tensor(obs, dtype=torch.float32).unsqueeze(0)
            logits = self.policy(x)
            logits = logits.masked_fill(
                ~torch.as_tensor(mask, dtype=torch.bool).unsqueeze(0),
                ACTION_DISABLED_LOGIT,
            )
            action_idx = int(logits.argmax(dim=-1).item())
        return self.action_parser.parse_action(action_idx)
