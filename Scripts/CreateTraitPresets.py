"""Creates the shipped ways in which a trait can fade or grow, in /Game/DataAssets/TraitChanges.

Run it from the project folder with the editor closed:

    UnrealEditor-Cmd.exe <full path>/LivingWorldSim.uproject -run=pythonscript
        -script=<full path>/Scripts/CreateTraitPresets.py -unattended -nullrhi

Running it again brings these assets back to the values below. To vary one, copy it.
"""

import unreal

FOLDER = "/Game/DataAssets/TraitChanges"


def preset(name, description, **change):
    full = "{}/{}".format(FOLDER, name)
    found = unreal.EditorAssetLibrary.load_asset(full) if unreal.EditorAssetLibrary.does_asset_exist(full) else None
    if not found:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.TraitChangePreset)
        found = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.TraitChangePreset, factory)
    if not found:
        raise RuntimeError("Could not create {}".format(full))
    values = unreal.TraitChange()
    for key, value in change.items():
        values.set_editor_property(key, value)
    found.set_editor_property("description", description)
    found.set_editor_property("change", values)
    if not unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False):
        raise RuntimeError("Could not save {}".format(full))
    found.call_method("PreviewChange")


preset("DA_TraitChange_FadeFast", "Gone after four days: a quarter less each day.",
       mode=unreal.TraitChangeMode.STEADY, goal=0.0, per_day=0.25)
preset("DA_TraitChange_FadeSlowly", "Half is left after a week, a quarter after two. Gone after about seven weeks.",
       mode=unreal.TraitChangeMode.HALVES, goal=0.0, halving_days=7.0)
preset("DA_TraitChange_GrowSlowly", "A tenth stronger each day, up to twice the trait's amounts.",
       mode=unreal.TraitChangeMode.STEADY, goal=2.0, per_day=0.1)
unreal.log("TraitPresets: done.")
