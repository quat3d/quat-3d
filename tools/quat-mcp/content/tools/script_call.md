Call a function of a running gameplay script, as the game would: `fn(self, args...)` on the script attached to `entity`, in play mode. Use it to trigger behaviour while testing ("take_damage 50", "open the door") or to query a computed value.

`fn` is a plain name: a function the script itself defines on `self` or in its module table (`function M.take_damage(self, amount)`). Dotted paths, globals and library or engine functions are refused. `args` are JSON values (`[x, y, z]` arrays become `vec3`), at most 16.

The call runs under the same instruction and memory limits as the script's callbacks. A Lua error, or a limit hit, disables the instance exactly as an error in its `on_update` would. The user is asked to confirm each call.

Returns `{results, truncated}`: the function's return values (at most 64, and 200 table entries), converted as `script_inspect` converts them.
