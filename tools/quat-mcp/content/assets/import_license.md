# {{ title }}

Imported from {{ source }}{% if source_url is defined %}: {{ source_url }}{% endif %}

License: [{{ license }}]({{ license_url }}){% if license_origin == "declared" %}, as declared by the user who imported it (the source does not state one){% endif %}.
{%- if attribution_required %}
This licence requires attribution: a game that ships these files must credit the authors. quat-mcp added a line to `assets/CREDITS.md`; keep it, and ship that file with the game.
{%- else %}
A public domain dedication: you may use, modify and redistribute these files, commercially or not, without asking permission. Attribution is not required but appreciated.
{%- endif %}

Authors:
{% for author in authors %}
- {{ author }}
{%- else %}
- not stated by the source
{%- endfor %}

Imported {{ imported_at }} by {{ imported_by }} into `{{ dest }}`. `provenance.json` lists every download and every file with its SHA-256.
