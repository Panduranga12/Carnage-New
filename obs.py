import math
import numpy as np
from rlbot.flat import AirState, FieldInfo, GamePacket, PlayerInfo

POS_COEF = np.array([1.0 / 4096.0, 1.0 / 5120.0, 1.0 / 2044.0], dtype=np.float32)
VEL_COEF = np.float32(1.0 / 2300.0)
ANG_VEL_COEF = np.float32(1.0 / 5.5)
INV_VEC = np.array([-1.0, -1.0, 1.0], dtype=np.float32)

BOOST_LOCATIONS = (
    (0.0, -4240.0),
    (-1792.0, -4184.0),
    (1792.0, -4184.0),
    (-3072.0, -4096.0),
    (3072.0, -4096.0),
    (-940.0, -3308.0),
    (940.0, -3308.0),
    (0.0, -2816.0),
    (-3584.0, -2484.0),
    (3584.0, -2484.0),
    (-1788.0, -2300.0),
    (1788.0, -2300.0),
    (-2048.0, -1036.0),
    (0.0, -1024.0),
    (2048.0, -1036.0),
    (-3584.0, 0.0),
    (-1024.0, 0.0),
    (1024.0, 0.0),
    (3584.0, 0.0),
    (-2048.0, 1036.0),
    (0.0, 1024.0),
    (2048.0, 1036.0),
    (-1788.0, 2300.0),
    (1788.0, 2300.0),
    (-3584.0, 2484.0),
    (3584.0, 2484.0),
    (0.0, 2816.0),
    (-940.0, 3310.0),
    (940.0, 3308.0),
    (-3072.0, 4096.0),
    (3072.0, 4096.0),
    (-1792.0, 4184.0),
    (1792.0, 4184.0),
    (0.0, 4240.0),
)

PLAYER_OBS_SIZE = 19
OBS_SIZE = 127


def _vec3_to_np(v) -> np.ndarray:
    return np.array([v.x, v.y, v.z], dtype=np.float32)


def _rotator_to_forward_up(pitch: float, yaw: float, roll: float) -> tuple[np.ndarray, np.ndarray]:
    """Exact port of RocketSim Angle::ToRotMat() -> btMatrix3x3::setEulerYPR(yaw, -pitch, -roll)."""
    ex = -roll
    ey = -pitch
    ez = yaw

    ci = math.cos(ex)
    si = math.sin(ex)
    cj = math.cos(ey)
    sj = math.sin(ey)
    ch = math.cos(ez)
    sh = math.sin(ez)

    cc = ci * ch
    cs = ci * sh
    sc = si * ch
    ss = si * sh

    forward = np.array([cj * ch, cj * sh, -sj], dtype=np.float32)
    up = np.array([sj * cc + ss, sj * cs - sc, cj * ci], dtype=np.float32)
    return forward, up


def has_flip_or_jump(player: PlayerInfo) -> bool:
    if player.air_state == AirState.OnGround:
        return True
    if (
        player.air_state == AirState.InAir
        and not player.has_jumped
        and not player.has_double_jumped
        and not player.has_dodged
    ):
        return True
    return player.dodge_timeout > 0.0 and not player.has_double_jumped and not player.has_dodged


def is_turtled(player: PlayerInfo) -> bool:
    if player.air_state == AirState.OnGround:
        return False
    rot = player.physics.rotation
    _, up = _rotator_to_forward_up(rot.pitch, rot.yaw, rot.roll)
    return bool(up[2] < -0.85 and player.physics.location.z < 60.0 and abs(player.physics.velocity.z) < 50.0)


class DefaultObsPadded:
    """Exact Python port of RLGC::DefaultObsPadded(2) (127 dims)."""

    def __init__(self, field_info: FieldInfo, max_players: int = 2):
        self.max_players = max_players
        self._pad_index_map = self._build_boost_pad_index_map(field_info)

    @staticmethod
    def _build_boost_pad_index_map(field_info: FieldInfo) -> list[int]:
        pads = list(field_info.boost_pads)
        if len(pads) != len(BOOST_LOCATIONS):
            return list(range(min(len(pads), len(BOOST_LOCATIONS))))

        mapping: list[int] = []
        used: set[int] = set()
        for tx, ty in BOOST_LOCATIONS:
            best_idx = -1
            best_dist_sq = float("inf")
            for j, pad in enumerate(pads):
                if j in used:
                    continue
                dx = pad.location.x - tx
                dy = pad.location.y - ty
                dist_sq = dx * dx + dy * dy
                if dist_sq < best_dist_sq:
                    best_dist_sq = dist_sq
                    best_idx = j
            if best_idx >= 0:
                used.add(best_idx)
                mapping.append(best_idx)
        return mapping

    @staticmethod
    def _add_player(player: PlayerInfo, inv: bool) -> np.ndarray:
        phys = player.physics
        pos = _vec3_to_np(phys.location)
        vel = _vec3_to_np(phys.velocity)
        ang_vel = _vec3_to_np(phys.angular_velocity)
        forward, up = _rotator_to_forward_up(phys.rotation.pitch, phys.rotation.yaw, phys.rotation.roll)

        if inv:
            pos = pos * INV_VEC
            forward = forward * INV_VEC
            up = up * INV_VEC
            vel = vel * INV_VEC
            ang_vel = ang_vel * INV_VEC

        on_ground = 1.0 if player.air_state == AirState.OnGround else 0.0
        flip_or_jump = 1.0 if has_flip_or_jump(player) else 0.0
        demoed = 1.0 if player.demolished_timeout >= 0.0 else 0.0

        return np.concatenate(
            [
                pos * POS_COEF,
                forward,
                up,
                vel * VEL_COEF,
                ang_vel * ANG_VEL_COEF,
                np.array(
                    [player.boost / 100.0, on_ground, flip_or_jump, demoed],
                    dtype=np.float32,
                ),
            ]
        )

    def build_obs(self, packet: GamePacket, local_index: int, prev_action: np.ndarray) -> np.ndarray:
        local_player = packet.players[local_index]
        inv = local_player.team == 1

        ball_phys = packet.balls[0].physics
        bpos = _vec3_to_np(ball_phys.location)
        bvel = _vec3_to_np(ball_phys.velocity)
        bang = _vec3_to_np(ball_phys.angular_velocity)
        if inv:
            bpos = bpos * INV_VEC
            bvel = bvel * INV_VEC
            bang = bang * INV_VEC

        num_pads = len(BOOST_LOCATIONS)
        pads_vec = np.zeros(num_pads, dtype=np.float32)
        pkt_pads = packet.boost_pads
        for i, mapped_idx in enumerate(self._pad_index_map):
            if mapped_idx < len(pkt_pads):
                pads_vec[i] = 1.0 if pkt_pads[mapped_idx].is_active else 0.0
        if inv:
            pads_vec = pads_vec[::-1].copy()

        self_obs = self._add_player(local_player, inv)

        teammates: list[np.ndarray] = []
        opponents: list[np.ndarray] = []
        for idx, other in enumerate(packet.players):
            if idx == local_index:
                continue
            p_obs = self._add_player(other, inv)
            if other.team == local_player.team:
                teammates.append(p_obs)
            else:
                opponents.append(p_obs)

        teammate_target = self.max_players - 1
        opponent_target = self.max_players
        teammates = teammates[:teammate_target]
        opponents = opponents[:opponent_target]

        zero_pad = np.zeros(PLAYER_OBS_SIZE, dtype=np.float32)
        while len(teammates) < teammate_target:
            teammates.append(zero_pad)
        while len(opponents) < opponent_target:
            opponents.append(zero_pad)

        parts = [
            bpos * POS_COEF,
            bvel * VEL_COEF,
            bang * ANG_VEL_COEF,
            np.asarray(prev_action[:8], dtype=np.float32),
            pads_vec,
            self_obs,
            *teammates,
            *opponents,
        ]
        return np.concatenate(parts).astype(np.float32, copy=False)
