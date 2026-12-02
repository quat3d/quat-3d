-- Coin Collector: the player camera, the worked example of a follow rig
-- (docs/scripting.md, "Cameras"). The engine's follow_rig on this entity
-- follows the player with springs, look-ahead and wall collision, and
-- follow_rig_input orbits it with the right stick or a right-drag and zooms
-- with the wheel. This script is the game's behaviour on top:
--   * Tab (or a right stick click) swaps the shoulder;
--   * the camera leans back as the player runs, in on_camera: the per-frame
--     hook between the rig's springs and its collision. It edits the solved
--     pose, so it never fights the springs, and a wall still pulls the
--     camera in afterwards.

local Cam = {
    properties = {
        shoulder = 0.5,      -- metres to the right of the player (Tab swaps sides)
        run_pull_back = 1.5, -- extra metres of distance at full speed
        run_speed = 5,       -- the speed that counts as full speed, m/s
    },
}

function Cam:on_start()
    self.side = 1
    self.speed = 0
    -- The swap action comes from assets/input/actions.json; a project
    -- without it simply has no shoulder swap.
    self.can_swap = pcall(input.action_pressed, "camera.shoulder")
    self.entity:set("follow_rig", { shoulder_offset = self.shoulder })
    camera.set_active(self.entity)
end

function Cam:on_update(dt)
    if self.can_swap and input.action_pressed("camera.shoulder") then
        self.side = -self.side
        self.entity:set("follow_rig", { shoulder_offset = self.side * self.shoulder })
    end
end

function Cam:on_camera(dt, pose)
    -- The player's speed from the pivot's motion, smoothed (frame-rate
    -- independent), then a pull-back proportional to it.
    local pivot = pose.pivot
    if self.last_pivot and dt > 0 then
        local v = (pivot - self.last_pivot):length() / dt
        self.speed = self.speed + (v - self.speed) * (1 - math.exp(-6 * dt))
    end
    self.last_pivot = pivot
    pose.distance = pose.distance + math.min(self.speed / self.run_speed, 1) * self.run_pull_back
end

return Cam
