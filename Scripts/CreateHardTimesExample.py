"""Creates the example of traits that come and go, scenario DA_Scenario_HardTimesExample.

Run it from the project folder with the editor closed:

    UnrealEditor-Cmd.exe <full path>/LivingWorldSim.uproject -run=pythonscript
        -script=<full path>/Scripts/CreateHardTimesExample.py -unattended -nullrhi

It writes only into the HardTimesExample folder below each type's folder. Running it again
brings those assets back to the values below. The valley, the needs and the actions are the
ones of the knowledge example, and the slow fading is a shared preset. They are used as they
are, so run CreateKnowledgeExample.py and CreateTraitPresets.py first if they are missing.

The story: two factions start with almost nothing to eat. The River Guild has enough hands and
recovers within days. It is desperate for a short while and then itself again. The Highland
Clan has to feed a garrison. Its hunger lasts, and it stays frugal after the worst is over.
Both want to know less about the world while they are desperate. In the Harbor League there is
enough to eat, and only the excitement about a traveller's tale wears off.
"""

import unreal

ROOT = "/Game/DataAssets"
FOLDER = "HardTimesExample"
SHARED = "KnowledgeExample"
CURIOSITY = "LivingWorld.Modifier.Curiosity"

saved = []


def asset(folder, name, asset_class, **values):
    path = "{}/{}/{}".format(ROOT, folder, FOLDER)
    full = "{}/{}".format(path, name)
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        found = unreal.EditorAssetLibrary.load_asset(full)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", asset_class)
        found = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, path, asset_class, factory)
    if not found or not isinstance(found, asset_class):
        raise RuntimeError("Could not create {}".format(full))
    fill(found, values)
    saved.append(full)
    return found


def shared(folder, name):
    found = unreal.EditorAssetLibrary.load_asset("{}/{}/{}/{}".format(ROOT, folder, SHARED, name))
    if not found:
        raise RuntimeError("{} is missing. Run CreateKnowledgeExample.py first.".format(name))
    return found


def fill(target, values):
    for name, value in values.items():
        target.set_editor_property(name, value)
    return target


def make(struct, **values):
    return fill(struct(), values)


def target(name):
    result = unreal.GameplayTag()
    result.import_text('(TagName="{}")'.format(name))
    return result


# --- Traits ----------------------------------------------------------------------------


def trait(name, display, description, amount, **more):
    return asset("Traits", "DA_Trait_Example" + name, unreal.TraitDefinition,
                 trait_id=name, display_name=display, description=description,
                 effects=[make(unreal.TraitEffect, target=target(CURIOSITY), amount=amount)], **more)


fade_slowly = unreal.EditorAssetLibrary.load_asset(ROOT + "/TraitChanges/DA_TraitChange_FadeSlowly")
if not fade_slowly:
    raise RuntimeError("DA_TraitChange_FadeSlowly is missing. Run CreateTraitPresets.py first.")

desperate = trait("Desperate", "Desperate", "Has no mind for anything but the next meal.", -0.30)
frugal = trait("Frugal", "Frugal", "Has learned what hunger is, and never forgets it.", -0.15)
excited = trait("Excited", "Excited", "Has heard a traveller's tale. That wears off.", 0.40, change_preset=fade_slowly)

# --- Rules -----------------------------------------------------------------------------

supply = shared("Needs", "DA_Need_ExampleSupply")


def rule(name, display, description, shortfall, days_needed, gives, days):
    return asset("TraitRules", "DA_TraitRule_Example" + name, unreal.TraitRuleDefinition,
                 rule_id=name, display_name=display, description=description,
                 when=make(unreal.TraitCircumstanceTest, need=supply, threshold=shortfall),
                 days_needed=days_needed, trait=gives, days=days)


# Given again every morning, so it ends two days after the last bad one.
hard_times = rule("HardTimes", "Hard times", "Half of the supplies are missing.", 0.5, 1, desperate, 2)
long_hunger = rule("LongHunger", "Long hunger", "Most of the supplies are missing, for days.", 0.75, 4, frugal, 0)

content = asset("ContentSets", "DA_ContentSet_HardTimesExample", unreal.LivingWorldContentSetDefinition,
                display_name="Hard Times Example",
                description="Traits that come and go. Everything else is from the knowledge example.",
                traits=[desperate, frugal, excited], trait_rules=[hard_times, long_hunger])

# --- Scenario --------------------------------------------------------------------------

supplies = shared("Resources", "DA_Resource_ExampleSupplies")
villager = shared("Units", "DA_Unit_ExampleVillager")
guard = shared("Units", "DA_Unit_ExampleGuard")
ranger = shared("Units", "DA_Unit_ExampleRanger")


def start(faction_id, kind, display, site_id, villagers, guards, rangers, stock, **more):
    counts = [(villager, villagers), (guard, guards), (ranger, rangers)]
    return make(unreal.ScenarioFactionStart, faction_id=faction_id, faction_type=kind, faction_name=display,
                starting_site_id=site_id, claims_starting_site=True,
                starting_resources=[make(unreal.ScenarioFactionResourceStart,
                                         resource_definition=supplies, starting_amount=stock)],
                starting_units=[make(unreal.ScenarioUnitStart, unit_definition=definition, starting_count=float(count))
                                for definition, count in counts if count > 0], **more)


scenario = asset("Scenarios", "DA_Scenario_HardTimesExample", unreal.ScenarioDefinition,
                 scenario_id="Scenario.HardTimesExample",
                 authored_geography=shared("Geography", "DA_Geography_KnowledgeExample"),
                 content_sets=[shared("ContentSets", "DA_ContentSet_KnowledgeExample"), content],
                 enable_knowledge=True,
                 knowledge=make(unreal.KnowledgeSettings, sight_stat=shared("Stats", "DA_Stat_ExampleSight")),
                 # No kind and no ID: they are for everybody.
                 trait_rules=[make(unreal.TraitRuleRow, rule=each) for each in (hard_times, long_hunger)],
                 faction_starts=[
                     start("RiverGuild", "Guild", "River Guild", "Crossing", 8, 2, 1, 10.0, curiosity=0.6),
                     start("HighlandClan", "Clan", "Highland Clan", "Fortress", 14, 10, 1, 10.0, curiosity=0.6),
                     start("HarborLeague", "League", "Harbor League", "Harbor", 8, 2, 1, 60.0, curiosity=0.2,
                           starting_traits=[make(unreal.ScenarioTraitStart, trait=excited, strength=1.0)])])

for path in saved:
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Could not save {}".format(path))

unreal.log("HardTimesExample: saved {} assets.".format(len(saved)))
