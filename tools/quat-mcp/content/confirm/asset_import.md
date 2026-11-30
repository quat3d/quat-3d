{% if _plan is defined -%}
Import "{{ _plan.title }}" from {{ _plan.source }} into {{ _plan.dest }}? Licence: {{ _plan.license }}{% if _plan.license_origin == "declared" %} (as declared; the source does not state one){% endif %}{% if _plan.attribution %}, attribution required (a credit line goes into assets/CREDITS.md){% endif %}. Authors: {% if _plan.authors %}{{ _plan.authors | join(", ") }}{% else %}not stated{% endif %}. Download: {% if _plan.bytes is defined %}{{ (_plan.bytes / 1048576) | round(1) }} MiB{% else %}size not announced by the source{% endif %}; unpacked at most {{ (_plan.max_unpacked_bytes / 1048576) | round(0) | int }} MiB (archives are only measured once downloaded; anything larger is refused).{% if _plan.overwrite %} Replaces what is already at {{ _plan.dest }}.{% endif %}
{%- else -%}
Import the asset of plan {{ plan | default("(none)") }}? The plan is unknown or expired, so the import will fail and ask for a new preview.
{%- endif %}
