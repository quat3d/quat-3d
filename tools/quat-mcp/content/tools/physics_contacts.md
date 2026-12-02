What an entity touches right now: every body it is in contact with, and every trigger volume it overlaps (or, for a trigger, every body inside it). Use it to check a state directly, for example "is the player standing on the platform?", "which crates are in the goal zone?" or "is the door blocked?", instead of replaying `events_poll` from the start.

`entity` is an id or a unique name. Returns `{entity, contacts: [{kind, entity, name?, point, normal, age_s, sleeping}], total, truncated?}`:

- `kind` is `"contact"` (bodies touching) or `"trigger"` (a sensor overlap).
- `entity` is the other side, or null for static world geometry no entity owns, such as the terrain.
- `point` and `normal` are where the contact began, with the normal from this entity towards the other.
- `age_s` is how long the contact has lasted, in simulated seconds.
- `sleeping` means a body fell asleep while touching (the contact still holds).

At most 256 contacts come back, oldest first; `total` counts them all and `truncated` marks a cut list. Contacts exist only while the simulation runs (`sim_play`); outside it the call is `unavailable`.
