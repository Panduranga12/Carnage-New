import numpy as np

from agent import Agent
from obs import DefaultObsPadded, has_flip_or_jump, is_turtled

from rlbot.flat import AirState, ControllerState, GamePacket
from rlbot.managers import Bot


class Carnage(Bot):
    tick_skip = 8
    action_delay = 7

    def initialize(self):
        self.agent = Agent()
        self.obs_builder = DefaultObsPadded(self.field_info, max_players=2)
        self.controls = ControllerState()
        self.queued_action = np.zeros(8, dtype=np.float32)
        self.current_action = np.zeros(8, dtype=np.float32)
        self.prev_frame = 0
        self.ticks = -1
        self.update_action = True
        self.logger.info("Carnage New initialized")

    def get_output(self, packet: GamePacket) -> ControllerState:
        if len(packet.balls) == 0 or len(packet.players) <= self.index:
            return self.controls

        cur_frame = packet.match_info.frame_num
        ticks_elapsed = cur_frame - self.prev_frame
        self.prev_frame = cur_frame
        if ticks_elapsed < 1 or ticks_elapsed > self.tick_skip:
            ticks_elapsed = 1

        if self.ticks >= 0:
            self.ticks += ticks_elapsed

        player = packet.players[self.index]

        if self.update_action:
            self.update_action = False
            obs = self.obs_builder.build_obs(packet, self.index, self.current_action)
            self.queued_action = self.agent.act(
                obs,
                on_ground=(player.air_state == AirState.OnGround),
                boost=float(player.boost),
                has_flip_or_jump=has_flip_or_jump(player),
                turtled=is_turtled(player),
            )

        if self.ticks >= (self.action_delay - 1) or self.ticks == -1:
            self.current_action = self.queued_action
            self._apply_controls(self.current_action)

        if self.ticks >= self.tick_skip or self.ticks == -1:
            self.ticks = 0
            self.update_action = True

        return self.controls

    def _apply_controls(self, action: np.ndarray) -> None:
        self.controls.throttle = float(action[0])
        self.controls.steer = float(action[1])
        self.controls.pitch = float(action[2])
        self.controls.yaw = float(action[3])
        self.controls.roll = float(action[4])
        self.controls.jump = bool(action[5] > 0.0)
        self.controls.boost = bool(action[6] > 0.0)
        self.controls.handbrake = bool(action[7] > 0.0)


if __name__ == "__main__":
    Carnage("vfxjamer/carnage-new/v1").run(
        wants_match_communications=False, wants_ball_predictions=False
    )
