"""Creates the two Blueprints that prove traits can be used from Blueprint graphs.

Run it from the project folder with the editor closed:

    UnrealEditor-Cmd.exe <full path>/LivingWorldSim.uproject -run=pythonscript
        -script=<full path>/Scripts/CreateTraitBlueprintChecks.py -unattended -nullrhi

    BP_CheckTraitFormula   a base value formula: the authored number, and 0.25 more for factions
    BP_CheckTraitCalls     an actor whose function calls every node of the trait system

They are used by the test LivingWorldSim.Traits.Blueprint.RealGraphs and by nothing else, and no
scenario refers to them. Running it again writes the same graphs again. The graphs are given
as text, which the engine's BlueprintToolsets plugin turns into nodes.
"""

import unreal

FOLDER = "/Game/Blueprints/Checks"
SIM = "LivingWorldSimSubsystem"

language = unreal.get_default_object(unreal.load_class(None, "/Script/BlueprintToolsets.BlueprintDslToolset"))
tools = unreal.get_default_object(unreal.load_class(None, "/Script/BlueprintToolsets.BlueprintToolset"))


def blueprint(name, parent, graphs):
    full = "{}/{}".format(FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        found = unreal.EditorAssetLibrary.load_asset(full)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        found = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Blueprint, factory)
    if not found:
        raise RuntimeError("Could not create {}".format(full))
    path = "{}.{}".format(full, name)
    for graph, text in graphs:
        tools.call_method("AddFunctionGraph", (found, graph, None))
        written = language.call_method("Write", (path, text, ""))
        unreal.log("{} | {} | {}".format(name, graph, written))
    problems = tools.call_method("CompileBlueprint", (found, True))
    if problems:
        raise RuntimeError("{} does not compile: {}".format(name, list(problems)))
    if not unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False):
        raise RuntimeError("Could not save {}".format(full))


def actor(kind, name):
    return '(make `TraitActor` :`Kind` "{}" :`Id` "{}")'.format(kind, name)


ORDER = actor("Organization", "Order")
PUPIL = actor("Person", "Pupil")
NOBODY = actor("Person", "Nobody")


class Calls:
    """Statements that keep what each call answers, so that nothing is ignored."""

    def __init__(self):
        self.lines = []
        self.done = []
        self.values = []

    def change(self, function, *arguments, refused=False):
        index = len(self.done)
        self.lines.append("(bind (_why{0} _done{0}) (`{1}.{2}` Sim {3}))".format(
            index, SIM, function, " ".join(arguments)))
        self.done.append("(not _done{})".format(index) if refused else "_done{}".format(index))

    def value(self, function, *arguments):
        # Functions that only read become nodes without execution pins, which run when their
        # result is used: here all of them at the very end. With pins they run in their place.
        index = len(self.values)
        self.lines.append("(bind _value{} (`{}.{}` Sim {} :!pure false))".format(index, SIM, function, " ".join(arguments)))
        self.values.append("_value{}".format(index))

    def write(self, name):
        every = self.done[0]
        for each in self.done[1:]:
            every = "(and {} {})".format(every, each)
        return """(fn `{}`
  (params (Package :type "TraitPackageDefinition Object Reference")
          (Target :type "GameplayTag Structure"))
  (returns (Done :type "Boolean") (Values :type "Array of Float"))
  (bind Sim (subsystem `LivingWorldSimSubsystem`))
  {}
  (return {} (`|MakeArray` {})))
""".format(name, "\n  ".join(self.lines), every, " ".join(self.values))


fixed = Calls()
fixed.change("AddTraitActor", PUPIL, "(`|MakeArray` (make `TraitBaseValue` :`Target` Target :`Value` 0.3))")
fixed.change("PublishTraitPackage", ORDER, "Package")
fixed.change("AttachTraitPackage", PUPIL, ORDER, '"Teachings"')
fixed.value("GetEffectiveValue", PUPIL, "Target")
fixed.change("PublishTraitPackageContents", ORDER, '"Teachings"',
             '(`|MakeArray` (make `TraitGrant` :`TraitId` "Learned" :`Strength` 0.4))')
fixed.change("SetPersonalTrait", PUPIL, '"Inquisitive"', '"Blueprint"', "2.0")
fixed.value("GetEffectiveValue", PUPIL, "Target")
fixed.value("GetModifiedValue", PUPIL, "Target", "0.0")
fixed.lines.append("(bind _breakdown (`{}.GetTraitBreakdown` Sim {} Target :!pure false))".format(SIM, PUPIL))
fixed.lines.append("(`{}.LogTraits` Sim {})".format(SIM, PUPIL))
fixed.change("RemovePersonalTrait", PUPIL, '"Inquisitive"', '"Blueprint"')
fixed.change("DetachTraitPackage", PUPIL, ORDER, '"Teachings"')
fixed.change("RefreshBaseValues", PUPIL)
fixed.value("GetEffectiveValue", PUPIL, "Target")
fixed.change("SetPersonalTrait", NOBODY, '"Learned"', '"Blueprint"', "1.0", refused=True)
fixed.change("RemoveTraitActor", PUPIL)

# What came with traits that end: every function of it, and what a designer can ask about it.
timed = Calls()
timed.change("AddTraitActor", PUPIL, "(`|MakeArray` (make `TraitBaseValue` :`Target` Target :`Value` 0.3))")
timed.change("PublishTraitPackage", ORDER, "Package")
timed.change("AttachTraitPackageForDays", PUPIL, ORDER, '"Teachings"', "1")
timed.change("GrantTrait", PUPIL, '"Inquisitive"', '"Blueprint"', "2.0", "2")
timed.value("GetEffectiveValue", PUPIL, "Target")
timed.lines.append("(bind _coming (`{}.GetTraitForecast` Sim {} Target 3 :!pure false))".format(SIM, PUPIL))
for day in range(3):
    timed.lines.append("(bind _coming{0} (`KismetArrayLibrary.Array_Get` _coming {0}))".format(day))
    timed.values.append("_coming{}".format(day))
timed.lines.append("(bind _rules (`{}.GetTraitExposure` Sim {} :!pure false))".format(SIM, PUPIL))
timed.lines.append("(bind _count (`KismetArrayLibrary.Array_Length` _rules))")
timed.values.append("(`KismetMathLibrary.Conv_IntToDouble` _count)")
timed.lines.append("(`{}.LogTraitForecast` Sim {} Target 3)".format(SIM, PUPIL))
timed.change("GrantTrait", PUPIL, '"Inquisitive"', '"Blueprint"', "2.0", "-1", refused=True)
timed.change("RemoveTraitActor", PUPIL)

blueprint("BP_CheckTraitFormula", unreal.BaseValueFormula, [("CalculateBaseValue", """(fn `CalculateBaseValue`
  (bind (_kind _id) (break `TraitActor` Actor))
  (return (select `bool` (`KismetMathLibrary.EqualEqual_NameName` _kind "Faction")
    :`false` AuthoredValue :`true` (+ AuthoredValue 0.25))))
""")])
blueprint("BP_CheckTraitCalls", unreal.Actor, [
    ("FixedTraits", fixed.write("FixedTraits")), ("TimedTraits", timed.write("TimedTraits"))])
unreal.log("TraitBlueprintChecks: done.")
