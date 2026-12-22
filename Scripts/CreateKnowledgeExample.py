"""Creates the content of the knowledge example, scenario DA_Scenario_KnowledgeExample.

Run it from the project folder with the editor closed:

    UnrealEditor-Cmd.exe <full path>/LivingWorldSim.uproject -run=pythonscript
        -script=<full path>/Scripts/CreateKnowledgeExample.py -unattended -nullrhi

It writes only into the KnowledgeExample folder below each type's folder, because the
Asset Manager looks for each type in one place. Running it again brings those assets back
to the values below, so change values here rather than in the editor if you want to keep
the script useful. No other asset is read or changed.

The story: the River Guild has a scout, the Harbor League has ears. The scout maps the
valley and finds a fortress under a banner nobody knows. It counts the guards there, the
guild tells the league, and both train guards against a group they cannot name. Then the
guild sends the scout as an envoy. From that day it knows that this is the Highland Clan,
everything it knew about the banner stands under that name, and the league is told.
"""

import unreal

ROOT = "/Game/DataAssets"
FOLDER = "KnowledgeExample"
STRENGTH_FACT = "Metric.Strength"
TOLL_FACT = "Trade.Toll"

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


def fill(target, values):
    for name, value in values.items():
        target.set_editor_property(name, value)
    return target


def make(struct, **values):
    return fill(struct(), values)


def tags(*names):
    text = ",".join('(TagName="{}")'.format(name) for name in names)
    container = unreal.GameplayTagContainer()
    container.import_text("(GameplayTags=({}))".format(text))
    return container


# --- Resources -------------------------------------------------------------------------

def resource(name, resource_id, display, stored=False, maximum=10000.0):
    behavior = unreal.ResourceBehaviorType.STORED if stored else unreal.ResourceBehaviorType.POPULATION
    return asset("Resources", "DA_Resource_" + name, unreal.ResourceDefinition,
                 resource_id=resource_id, display_name=display, behavior_type=behavior,
                 min_value=0.0, max_value=maximum, can_decay=False, refreshes_each_day=False)


supplies = resource("ExampleSupplies", "Supplies", "Supplies", stored=True, maximum=200.0)
mouths = resource("ExampleMouths", "Mouths", "Mouths to feed")
strength = resource("ExampleStrength", "Strength", "Strength")
threat = resource("ExampleStrongestRival", "StrongestRival", "Believed strength of the strongest rival")
# Each knowledge need has two resources that nothing else touches.
known_sites = resource("ExampleKnownSites", "KnownSites", "Sites surveyed")
reachable_sites = resource("ExampleReachableSites", "ReachableSites", "Sites heard of")
measured = resource("ExampleMeasuredRivals", "MeasuredRivals", "Rivals measured")
measurable = resource("ExampleMeasurableRivals", "MeasurableRivals", "Rivals to measure")
fresh = resource("ExampleFreshReports", "FreshReports", "Fresh reports on rivals")
refreshable = resource("ExampleRefreshableReports", "RefreshableReports", "Reports to keep fresh")
identified = resource("ExampleIdentifiedGroups", "IdentifiedGroups", "Groups known by name")
identifiable = resource("ExampleIdentifiableGroups", "IdentifiableGroups", "Groups to know by name")

# --- Stats and units -------------------------------------------------------------------


def stat(name, stat_id, display, source=None):
    rules = []
    if source:
        rules = [make(unreal.DerivedStatRule, source_stat=source, weight=1.0)]
    return asset("Stats", "DA_Stat_" + name, unreal.StatDefinition,
                 stat_id=stat_id, display_name=display, derived_rules=rules)


labor = stat("ExampleLabor", "Labor", "Labor")
scouting = stat("ExampleScouting", "Scouting", "Scouting")
sight = stat("ExampleSight", "Sight", "Sight")
might = stat("ExampleMight", "Might", "Might")
appetite = stat("ExampleAppetite", "Appetite", "Appetite")
# A stat with the ID of a resource writes the sum over all units into it.
strength_stat = stat("ExampleStrength", "Strength", "Strength", might)
mouths_stat = stat("ExampleMouths", "Mouths", "Mouths to feed", appetite)


def unit(name, unit_id, display, attacks, unit_tags, **values):
    known = {"labor": labor, "scouting": scouting, "sight": sight, "might": might, "appetite": appetite}
    stats = [make(unreal.StatValue, stat=known[key], value=value) for key, value in values.items()]
    return asset("Units", "DA_Unit_" + name, unreal.UnitDefinition,
                 unit_type_id=unit_id, display_name=display, can_attack=attacks,
                 unit_tags=unit_tags, unit_stats=stats)


villager = unit("ExampleVillager", "Villager", "Villager", False,
                tags("Unit.Civilian", "Unit.Labor"), labor=1.0, appetite=1.0)
guard = unit("ExampleGuard", "Guard", "Guard", True,
             tags("Unit.Military"), might=10.0, appetite=1.0)
ranger = unit("ExampleRanger", "Ranger", "Ranger", False,
              tags("Unit.Recon"), scouting=1.0, sight=1.0, appetite=1.0)

# --- Needs and goals -------------------------------------------------------------------


def need(name, need_id, display, tracked, baseline, desired, scale, exposure, terms=(), curiosity=0.0):
    return asset("Needs", "DA_Need_" + name, unreal.NeedDefinition,
                 need_id=need_id, display_name=display, tracked_resource=tracked, baseline_resource=baseline,
                 desired_coverage_ratio=desired, need_score_scale=scale, max_surplus_value=0.0,
                 deficit_exposure_weight=exposure, knowledge_terms=list(terms), curiosity_weight=curiosity)


def term(mode, fact=None):
    counted = make(unreal.CoverageTerm, mode=mode, weight=1.0)
    if fact:
        counted.set_editor_property("fact_id", fact)
    return counted


supply_need = need("ExampleSupply", "Supply", "Enough supplies", supplies, mouths, 3.0, 100.0, 0.25)
safety_need = need("ExampleSafety", "Safety", "Keep up with the strongest rival", strength, threat, 0.8, 100.0, 0.25)
map_need = need("ExampleKnowTheLand", "KnowTheLand", "Know the land", known_sites, reachable_sites,
                1.0, 20.0, 0.25, [term(unreal.CoverageMode.SURVEYED)], 1.0)
rival_need = need("ExampleKnowTheRivals", "KnowTheRivals", "Know the rivals", measured, measurable,
                  1.0, 20.0, 0.25, [term(unreal.CoverageMode.FIRST_READING, STRENGTH_FACT)], 1.0)
fresh_need = need("ExampleStayInformed", "StayInformed", "Stay informed", fresh, refreshable,
                  0.65, 8.0, 0.1, [term(unreal.CoverageMode.FRESHNESS, STRENGTH_FACT)])
# Less urgent than knowing how strong somebody is: an unknown army is a threat either way.
name_need = need("ExampleKnowTheBanners", "KnowTheBanners", "Know who they are", identified, identifiable,
                 1.0, 12.0, 0.25, [term(unreal.CoverageMode.IDENTIFIED)], 1.0)


def goal(name, goal_id, display, *needs):
    return asset("Goals", "DA_Goal_" + name, unreal.GoalDefinition,
                 goal_id=goal_id, display_name=display, relevant_needs=list(needs))


provide = goal("ExampleProvide", "Provide", "Provide", supply_need)
defend = goal("ExampleDefend", "Defend", "Defend", safety_need)
explore = goal("ExampleExplore", "Explore", "Explore", map_need)
watch = goal("ExampleWatch", "Watch", "Watch the rivals", rival_need, fresh_need)
meet = goal("ExampleMeet", "Meet", "Get in contact", name_need)

# --- Actions ---------------------------------------------------------------------------


def action(name, action_id, display, serves, needs_stat=None, days=1, **more):
    values = dict(action_id=action_id, display_name=display, duration_days=days, minimum_plan_score=0.0,
                  goal_influences=[make(unreal.ActionGoalInfluence, goal=serves, weight=1.0)])
    if needs_stat:
        values["unit_stat_requirements"] = [
            make(unreal.UnitStatRequirement, required_stat=needs_stat[0], required_amount=needs_stat[1])]
    values.update(more)
    return asset("Actions", "DA_Action_" + name, unreal.ActionDefinition, **values)


gather = action("ExampleGather", "Gather", "Gather supplies", provide, (labor, 2.0),
                resource_outputs=[make(unreal.ResourceAmount, resource=supplies, amount=10.0)])
train = action("ExampleTrainGuard", "TrainGuard", "Train a guard", defend,
               resource_costs=[make(unreal.ResourceAmount, resource=supplies, amount=6.0)],
               unit_conversions=[make(unreal.UnitConversionAmount, from_unit=villager, to_unit=guard, count=1.0)])
# All three need the same ranger, so a faction with one of them has to choose.
survey = action("ExampleSurvey", "Survey", "Survey a site", explore, (scouting, 1.0),
                knowledge_effect=make(unreal.KnowledgeEffect, mode=unreal.KnowledgeMode.SURVEY))
investigate = action("ExampleInvestigate", "Investigate", "Investigate a rival", watch, (scouting, 1.0), 2,
                     knowledge_effect=make(unreal.KnowledgeEffect, mode=unreal.KnowledgeMode.INVESTIGATE,
                                           fact_id=STRENGTH_FACT, discovery_effort=2, reliability=0.95))
# Talks to them openly and brings a gift, so both sides know each other afterwards. A
# prisoner, a raid or a search of their camp would be further actions with the same effect,
# other costs and crews, and noticed or not as the author sees fit.
envoy = action("ExampleSendEnvoy", "SendEnvoy", "Send an envoy", meet, (scouting, 1.0), 2,
               resource_costs=[make(unreal.ResourceAmount, resource=supplies, amount=5.0)],
               knowledge_effect=make(unreal.KnowledgeEffect, mode=unreal.KnowledgeMode.CONTACT,
                                     noticed=True, discovery_effort=1, reliability=1.0))

# --- Rules -----------------------------------------------------------------------------

meals = asset("Rules/SimRules", "DA_Rule_ExampleMeals", unreal.SimulationRuleDefinition,
              rule_id="Meals", display_name="Everybody eats", driver_resource=mouths, driver_amount=1.0,
              affected_resource=supplies, affected_amount_per_driver_unit=-1.0)
# The floor is what everybody is prepared for without knowing anybody.
strongest = asset("Rules/EvaluationRules", "DA_Eval_ExampleStrongestRival", unreal.EvaluationRuleDefinition,
                  rule_id="StrongestRival", metric_definition=strength, output_resource=threat,
                  only_known_entities=True, unknown_metric_prior=20.0, minimum_output_value=20.0)

# --- The valley ------------------------------------------------------------------------


def site(site_id, display, x, y):
    return make(unreal.SiteDefinition, site_id=site_id, display_name=display,
                graph_position=unreal.Vector2D(x, y))


def road(start, end, cost, kind):
    return make(unreal.SiteConnectionDefinition, from_site_id=start, to_site_id=end,
                connection_type=kind, travel_cost=cost, bidirectional=True)


lowlands = make(unreal.DistrictDefinition, district_id="Lowlands", display_name="Lowlands", sites=[
    site("Harbor", "Harbor", 0, 0), site("Crossing", "Crossing", 200, 0),
    site("Ruins", "Old Ruins", 200, 200), site("Marsh", "Marsh", 400, 200)])
highlands = make(unreal.DistrictDefinition, district_id="Highlands", display_name="Highlands", sites=[
    site("Hills", "Hills", 400, 0), site("Pass", "High Pass", 600, 0), site("Fortress", "Fortress", 800, 0)])
valley = make(unreal.RegionDefinition, region_id="Valley", display_name="The Valley",
              districts=[lowlands, highlands])
path_kind = unreal.SiteConnectionType.PATH
# Only Harbor and Crossing are near enough to talk, at the default ContactCost of 1.
geography = asset("Geography", "DA_Geography_KnowledgeExample", unreal.WorldGeographyDefinition,
                  geography=make(unreal.WorldGeographyData, world_id="KnowledgeExample",
                                 display_name="Knowledge Example", regions=[valley], site_connections=[
                                     road("Harbor", "Crossing", 1.0, path_kind),
                                     road("Crossing", "Hills", 2.0, path_kind),
                                     road("Crossing", "Ruins", 2.0, path_kind),
                                     road("Hills", "Marsh", 2.0, path_kind),
                                     road("Hills", "Pass", 2.0, path_kind),
                                     road("Pass", "Fortress", 2.0, path_kind)]))

# --- Scenario --------------------------------------------------------------------------


def soft(items):
    return list(items)


content = asset("ContentSets", "DA_ContentSet_KnowledgeExample", unreal.LivingWorldContentSetDefinition,
                display_name="Knowledge Example",
                description="Everything the knowledge example needs. Uses nothing from other sets.",
                resources=soft([supplies, mouths, strength, threat, known_sites, reachable_sites,
                                measured, measurable, fresh, refreshable, identified, identifiable]),
                stats=soft([labor, scouting, sight, might, appetite, strength_stat, mouths_stat]),
                units=soft([villager, guard, ranger]),
                needs=soft([supply_need, safety_need, map_need, rival_need, fresh_need, name_need]),
                goals=soft([provide, defend, explore, watch, meet]),
                actions=soft([gather, train, survey, investigate, envoy]),
                simulation_rules=soft([meals]), evaluation_rules=soft([strongest]))


def start(faction_id, kind, display, site_id, villagers, guards, rangers, claims=True, **more):
    counts = [(villager, villagers), (guard, guards), (ranger, rangers)]
    return make(unreal.ScenarioFactionStart, faction_id=faction_id, faction_type=kind, faction_name=display,
                starting_site_id=site_id, claims_starting_site=claims,
                starting_resources=[make(unreal.ScenarioFactionResourceStart,
                                         resource_definition=supplies, starting_amount=60.0)],
                starting_units=[make(unreal.ScenarioUnitStart, unit_definition=definition, starting_count=float(count))
                                for definition, count in counts if count > 0], **more)


def fact_key(kind, subject, fact):
    return make(unreal.FactKey, subject=make(unreal.SubjectRef, kind=kind, id=subject), fact_id=fact)


# A fact the simulation knows nothing about. It only travels, for the game to read. It is
# about the harbor and not the league, because no faction retells reports about itself.
toll = make(unreal.KnowledgeSeed, key=fact_key("Site", "Harbor", TOLL_FACT),
            value=make(unreal.FactValue, number=5.0))


def knows(faction_id):
    """An old acquaintance. Whoever is not introduced like this is a stranger."""
    return make(unreal.KnowledgeSeed, key=fact_key("Faction", faction_id, "Faction.Exists"),
                value=make(unreal.FactValue, kind=unreal.FactValueKind.BOOL, value=True))


knowledge = make(unreal.KnowledgeSettings, sight_stat=sight, facts=[
    # Public, so that neighbours may pass it on. A row replaces the half-life as well,
    # which is 4 days for every amount unless it is written here.
    make(unreal.FactDefinition, fact_id=STRENGTH_FACT, subject_kind="Faction", half_life_days=4.0,
         override_information_control=True, information_control=unreal.InformationControl.PUBLIC),
    make(unreal.FactDefinition, fact_id=TOLL_FACT, subject_kind="Site", half_life_days=0.0,
         override_information_control=True, information_control=unreal.InformationControl.PUBLIC)])

scenario = asset("Scenarios", "DA_Scenario_KnowledgeExample", unreal.ScenarioDefinition,
                 scenario_id="Scenario.KnowledgeExample", authored_geography=geography, content_sets=soft([content]),
                 enable_knowledge=True, knowledge=knowledge, faction_starts=[
                     start("RiverGuild", "Guild", "River Guild", "Crossing", 8, 2, 1, curiosity=1.0,
                           starting_reports=[knows("HarborLeague")]),
                     # No ranger: all it ever learns about the valley, it is told. It
                     # announces its own strength for everybody to hear.
                     start("HarborLeague", "League", "Harbor League", "Harbor", 8, 2, 0, starting_reports=[toll, knows("RiverGuild")],
                           disclosure=[make(unreal.MetricDisclosure, fact_id=STRENGTH_FACT,
                                            mode=unreal.Disclosure.BROADCAST)]),
                     start("HighlandClan", "Clan", "Highland Clan", "Fortress", 14, 12, 0),
                     # Holds nothing openly and hides, so its neighbours need several
                     # days to notice it, and nothing tells them that they are close.
                     start("Hermits", "Order", "Hermits", "Ruins", 4, 1, 0, claims=False,
                           information_controls=[make(unreal.InformationControlOverride, fact_id="Site.Presence",
                                                      information_control=unreal.InformationControl.SECRET)])])

for path in saved:
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Could not save {}".format(path))

unreal.log("KnowledgeExample: saved {} assets.".format(len(saved)))
