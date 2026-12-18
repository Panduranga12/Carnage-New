import numpy as np


class CarnageAction:
    """Exact Python port of RLGC::DefaultAction + RLGC::CarnageAction (108 actions)."""

    def __init__(self):
        r_b = (0.0, 1.0)
        r_f = (-1.0, 0.0, 1.0)

        actions: list[list[float]] = []

        # Ground actions (24)
        for throttle in r_f:
            for steer in r_f:
                for boost in r_b:
                    for handbrake in r_b:
                        if boost == 1.0 and throttle != 1.0:
                            continue
                        actions.append([throttle, steer, 0.0, steer, 0.0, 0.0, boost, handbrake])

        num_ground_actions = len(actions)

        # Aerial actions (66)
        for pitch in r_f:
            for yaw in r_f:
                for roll in r_f:
                    for jump in r_b:
                        for boost in r_b:
                            if jump == 1.0 and yaw != 0.0:
                                continue
                            if pitch == 0.0 and roll == 0.0 and jump == 0.0:
                                continue
                            handbrake = 1.0 if (jump == 1.0 and (pitch != 0.0 or yaw != 0.0 or roll != 0.0)) else 0.0
                            actions.append([boost, yaw, pitch, yaw, roll, jump, boost, handbrake])

        n_base = len(actions)
        ground_mask = [False] * n_base
        air_mask = [False] * n_base
        jump_mask = [False] * n_base
        boost_mask = [False] * n_base

        for i, action in enumerate(actions):
            throttle, _, _, yaw, _, jump, boost, handbrake = action
            if jump:
                jump_mask[i] = True
            if boost:
                boost_mask[i] = True
            if i < num_ground_actions:
                ground_mask[i] = True
            if i > num_ground_actions and not jump:
                air_mask[i] = True
            if i < num_ground_actions:
                if throttle == boost and (yaw != 0.0) == bool(handbrake):
                    air_mask[i] = True

        # CarnageAction: append jump-bearing rows a second time while preserving masks
        for i in range(n_base):
            if not actions[i][5]:
                continue
            actions.append(list(actions[i]))
            ground_mask.append(ground_mask[i])
            air_mask.append(air_mask[i])
            jump_mask.append(jump_mask[i])
            boost_mask.append(boost_mask[i])

        self.lookup_table = np.asarray(actions, dtype=np.float32)
        self.ground_mask = np.asarray(ground_mask, dtype=bool)
        self.air_mask = np.asarray(air_mask, dtype=bool)
        self.jump_mask = np.asarray(jump_mask, dtype=bool)
        self.boost_mask = np.asarray(boost_mask, dtype=bool)
        self.num_actions = len(self.lookup_table)

    def get_action_mask(self, on_ground: bool, boost: float, has_flip_or_jump: bool, is_turtled: bool = False) -> np.ndarray:
        mask = self.ground_mask.copy() if on_ground else self.air_mask.copy()
        if boost <= 0.0:
            mask &= ~self.boost_mask
        if has_flip_or_jump or is_turtled:
            mask |= self.jump_mask
        return mask

    def parse_action(self, index: int) -> np.ndarray:
        return self.lookup_table[index]
