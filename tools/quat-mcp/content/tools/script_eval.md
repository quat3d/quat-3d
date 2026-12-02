Run a snippet of Lua inside the running game (play mode), with the same API gameplay scripts have: `scene`, `physics`, `input`, `vec3`, entities and so on. Use it to probe the world ("how many enemies are alive?", "where is the player?") or to set up a test situation. Pass `entity` to bind `self` to that entity's script instance and read or change its state.

```lua
local n = #scene.query({ all = { "health" }, where = { { component = "health", field = "hp", op = "gt", value = 0 } } })
print("alive", n)
return n
```

The snippet runs in the scripts' sandbox and nowhere else:
- **Nothing outside the game:** no files, no OS, no `io`, `os`, `debug`, `load` or `require` outside `assets/scripts`.
- **Shared tables are read-only:** the libraries and engine tables cannot be changed, and globals it defines vanish when it ends.
- **Bounded work:** at most `instructions` VM instructions (default 1,000,000, never above a callback's budget) and a callback's memory. `pcall` inside the snippet cannot catch hitting a limit.

The user is asked to confirm each snippet.

Returns `{values, output, truncated}`: the `return` values (converted as `script_inspect` converts them) and the lines it `print`ed (at most 200 lines and 16 KiB). At most 64 return values and 200 table entries come back; `truncated` says something was cut.
