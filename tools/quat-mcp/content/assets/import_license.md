# {{ title }}

Imported from {{ source }}{% if source_url is defined %}: {{ source_url }}{% endif %}

{% if license_name is defined -%}
License: **{{ license_name }}**, a commercial licence declared by the project's owner, who bought the asset{% if license_proof is defined %} (proof of purchase: {{ license_proof }}){% endif %}. quat-mcp does not verify it.

**Not redistributable.** Games may use these assets under that licence's terms, but the files themselves must not be shared:
- This folder has a `.gitignore` that keeps every file in it out of version control. Do not commit them, and never add them to the SDK or sample repositories. Their hashes are listed in `assets/.restricted-hashes`, which is committed, and `scripts/check-commercial-assets.py` checks both.
- `quat-pack` ships these models only in their cooked form (GLB and KTX2 written by `quat-cook`). Textures and audio a game uses directly ship inside the game's package in the format the engine loads (PNG, JPEG, KTX2, WAV, OGG), as they are. Source files (FBX, TGA / PSD textures, `provenance.json`, this file) never ship.
- No line is written to `assets/CREDITS.md`. If the store licence asks for credit, add it yourself.
{%- else -%}
License: [{{ license }}]({{ license_url }}){% if license_origin == "declared" %}, as declared by the user who imported it (the source does not state one){% endif %}.
{%- if attribution_required %}
This licence requires attribution: a game that ships these files must credit the authors. quat-mcp added a line to `assets/CREDITS.md`; keep it, and ship that file with the game.
{%- else %}
A public domain dedication: you may use, modify and redistribute these files, commercially or not, without asking permission. Attribution is not required but appreciated.
{%- endif %}
{%- endif %}

Authors:
{% for author in authors %}
- {{ author }}
{%- else %}
- not stated by the source
{%- endfor %}

Imported {{ imported_at }} by {{ imported_by }} into `{{ dest }}`. `provenance.json` lists every download and every file with its SHA-256.
