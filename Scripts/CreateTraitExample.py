"""Creates the content of the actor trait example, scenario DA_Scenario_TraitExample.

Run it from the project folder with the editor closed:

    UnrealEditor-Cmd.exe <full path>/LivingWorldSim.uproject -run=pythonscript
        -script=<full path>/Scripts/CreateTraitExample.py -unattended -nullrhi

It writes only into the TraitExample folder below each type's folder. Running it again
brings those assets back to the values below. The valley, the needs and the actions are the
ones of the knowledge example. They are used as they are and never changed, so run
CreateKnowledgeExample.py first if they are missing.

The story: the River Guild is almost out of supplies and not very curious. It has a trait of
its own, a private package and one that the River Clan, an organization without any plans,
gives to everybody who follows it. Together they make it curious enough to send its scout out
on the first day. Without the clan's teachings everybody gathers supplies first and the scout
leaves a day later. Mira is a single person with the same kind of traits, to show that nobody
needs to be a faction.
"""

import unreal

ROOT = "/Game/DataAssets"
FOLDER = "TraitExample"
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

def trait(name, display, description, amount=None, needs=()):
    effects = []
    if amount is not None:
        effects = [make(unreal.TraitEffect, target=target(CURIOSITY), amount=amount,
                        conditions=[make(unreal.TraitCondition, trait=other) for other in needs])]
    return asset("Traits", "DA_Trait_Example" + name, unreal.TraitDefinition,
                 trait_id=name, display_name=display, description=description, effects=effects)


inquisitive = trait("Inquisitive", "Inquisitive", "Wants to know how things are.", 0.10)
well_read = trait("WellRead", "Well read", "Knows what there is to find.", 0.15)
wayfaring = trait("Wayfaring", "Wayfaring", "Feels at home on the road.", 0.25)
# Has no effect of its own. It only matters to others.
veteran = trait("Veteran", "Veteran", "Has been through a war.")
# Nobody here is a veteran, so the breakdown shows this one as inactive.
rivalry = trait("Rivalry", "Rivalry", "A veteran keeps an eye on old enemies.", 0.05, [veteran])

# --- Packages --------------------------------------------------------------------------


def package(name, display, description, *rows):
    return asset("TraitPackages", "DA_Package_Example" + name, unreal.TraitPackageDefinition,
                 package_id=name, display_name=display, description=description,
                 traits=[make(unreal.TraitPackageEntry, trait=row, strength=strength) for row, strength in rows])


scholars = package("Scholars", "Scholars", "What a guild of scholars has in common.", (well_read, 1.0), (rivalry, 1.0))
teachings = package("ClanTeachings", "Clan teachings", "What the River Clan teaches those who follow it.",
                    (wayfaring, 1.0))

content = asset("ContentSets", "DA_ContentSet_TraitExample", unreal.LivingWorldContentSetDefinition,
                display_name="Trait Example",
                description="The traits and packages of the trait example. Everything else is from the knowledge example.",
                traits=[inquisitive, well_read, wayfaring, veteran, rivalry],
                trait_packages=[scholars, teachings])

# --- Scenario --------------------------------------------------------------------------

supplies = shared("Resources", "DA_Resource_ExampleSupplies")
villager = shared("Units", "DA_Unit_ExampleVillager")
guard = shared("Units", "DA_Unit_ExampleGuard")
ranger = shared("Units", "DA_Unit_ExampleRanger")
river_clan = make(unreal.TraitActor, kind="Organization", id="RiverClan")
mira = make(unreal.TraitActor, kind="Person", id="Mira")


def has(*traits):
    return [make(unreal.ScenarioTraitStart, trait=each, strength=1.0) for each in traits]


def follows(which, issuer=None):
    row = make(unreal.ScenarioTraitPackageStart, package=which)
    if issuer:
        row.set_editor_property("issuer", issuer)
    return row


def start(faction_id, kind, display, site_id, villagers, guards, rangers, stock, **more):
    counts = [(villager, villagers), (guard, guards), (ranger, rangers)]
    return make(unreal.ScenarioFactionStart, faction_id=faction_id, faction_type=kind, faction_name=display,
                starting_site_id=site_id, claims_starting_site=True,
                starting_resources=[make(unreal.ScenarioFactionResourceStart,
                                         resource_definition=supplies, starting_amount=stock)],
                starting_units=[make(unreal.ScenarioUnitStart, unit_definition=definition, starting_count=float(count))
                                for definition, count in counts if count > 0], **more)


scenario = asset("Scenarios", "DA_Scenario_TraitExample", unreal.ScenarioDefinition,
                 scenario_id="Scenario.TraitExample",
                 authored_geography=shared("Geography", "DA_Geography_KnowledgeExample"),
                 content_sets=[shared("ContentSets", "DA_ContentSet_KnowledgeExample"), content],
                 enable_knowledge=True,
                 knowledge=make(unreal.KnowledgeSettings, sight_stat=shared("Stats", "DA_Stat_ExampleSight")),
                 faction_starts=[
                     start("RiverGuild", "Guild", "River Guild", "Crossing", 8, 2, 1, 10.0, curiosity=0.2,
                           starting_traits=has(inquisitive),
                           # The first package is the guild's own. The second it shares with the league.
                           starting_packages=[follows(scholars), follows(teachings, river_clan)]),
                     start("HarborLeague", "League", "Harbor League", "Harbor", 8, 2, 1, 60.0,
                           starting_packages=[follows(teachings, river_clan)]),
                     start("HighlandClan", "Clan", "Highland Clan", "Fortress", 14, 12, 0, 60.0)],
                 other_actors=[
                     make(unreal.ScenarioTraitActorStart, actor=river_clan),
                     make(unreal.ScenarioTraitActorStart, actor=mira,
                          base_values=[make(unreal.TraitBaseValue, target=target(CURIOSITY), value=0.3)],
                          starting_traits=has(inquisitive), starting_packages=[follows(teachings, river_clan)])])

for path in saved:
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Could not save {}".format(path))

unreal.log("TraitExample: saved {} assets.".format(len(saved)))
