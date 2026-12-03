Run this Lua in the running game{% if entity is defined %}, with `self` bound to entity {{ entity }}{% endif %}? It runs in the scripts' sandbox (no files, no OS) and can change the game's state.
{% if code is defined %}
```lua
{{ code }}
```
{% endif %}
