Read what the water did to a floating body at the last physics tick: the entity needs a `buoyancy` component (and a dynamic `rigidbody` + `collider`), and the simulation must be running (`sim_play`).

Returns `{entity, simulated, step, hull: {triangles, vertices, volume_m3, area_m2, length_m}, submerged_volume_m3, submerged_fraction, wetted_area_m2, centre_of_buoyancy [x, y, z], hydrostatic_force [x, y, z], drag_force [x, y, z], added_mass_kg, force [x, y, z], torque [x, y, z]}`. Forces are in newtons and world space; `force` and `torque` are what the water applied to the body, and `added_mass_kg` is the entrained water the physics solver carried with it that tick. Before the first tick that floats the body, `simulated` is false and `hull` is null.

Use it to tune a boat or crate: a body at rest carries its weight (`force[1]` ≈ mass × 9.81) with `submerged_fraction` ≈ mass / (density × hull volume). If it rides too deep or too high, change its mass or the buoyancy's `volume_scale`. If it bobs for too long, raise `linear_drag` / `angular_drag`. If it skips over waves shorter than the hull, lower `resolution_m`, so more hull vertices sample the waves.

An entity without a `buoyancy` component fails with `has no buoyancy component`.
