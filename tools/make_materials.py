"""Create every generated material in one headless editor run.

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript -script=tools/make_materials.py -unattended -AllowCommandletRendering

Each script below makes one asset under /Game/ZZT; starting the editor takes
longer than any of them, so they share a run.
"""
import os
import runpy

import unreal

# This folder: beside the project, whether or not the editor set __file__.
if "__file__" in globals():
    HERE = os.path.dirname(os.path.abspath(__file__))
else:
    HERE = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "..", "tools")
for script in ("make_view3d_lit_material.py", "make_real_material.py"):
    runpy.run_path(os.path.join(HERE, script), run_name="__main__")
