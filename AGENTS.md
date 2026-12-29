# TranscribePsy2 4D plugin

The product specification is [DESIGN.md](DESIGN.md).

Before changing build, version or release workflows, read
[4d-plugin-template/SKILL.md](4d-plugin-template/SKILL.md). Workflows and the
helpers in `scripts/` are generated: never edit them by hand. Check drift with

    python3 4d-plugin-template/scripts/generate_plugin_pipeline.py \
      --config .github/plugin-pipeline.json --output . --check
