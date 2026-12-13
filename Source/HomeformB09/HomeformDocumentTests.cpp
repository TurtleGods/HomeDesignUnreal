#include "HomeformDocument.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformDocumentContract, "Homeform.Document.CompatibilityAndLocks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformDocumentContract::RunTest(const FString& Parameters)
{
    FHomeformDocument Document;
    const FString Original = TEXT(R"json({"Version":1,"Name":"legacy","CustomRoot":{"retain":17},"Room":{"Height":3.3},"Items":[{"Id":"wall","Kind":"wall","Width":3,"Height":3.3,"Depth":0.15,"X":0,"Y":0,"Z":0,"CustomItem":"retain"},{"Id":"chair","Kind":"model","Width":0.5,"Height":0.8,"Depth":0.6,"AssetPath":"missing/original.glb","Properties":{"can_sit":true,"seat_height_ratio":0.6,"FutureProperty":true}}]})json");
    TestTrue(TEXT("Legacy project loads"), Document.LoadJson(Original));
    TestTrue(TEXT("Structures default to frozen"), Document.StructuresLocked());
    TestFalse(TEXT("Frozen wall cannot resize"), Document.SetNumber(TEXT("wall"), TEXT("Width"), 4));
    TestFalse(TEXT("Frozen wall cannot be deleted"), Document.Remove(TEXT("wall")));
    TestTrue(TEXT("Locked geometry still permits a light switch"), Document.SetBoolean(TEXT("wall"), TEXT("LightEnabled"), true));
    TestTrue(TEXT("Furniture can resize"), Document.SetNumber(TEXT("chair"), TEXT("Width"), .75));
    TestTrue(TEXT("Undo works"), Document.Undo());
    TestEqual(TEXT("Undo restores original dimensions"), FHomeformDocument::Number(Document.Find(TEXT("chair")), TEXT("Width")), .5);
    TestTrue(TEXT("Redo works"), Document.Redo());
    TestTrue(TEXT("Individual furniture locks"), Document.SetItemLocked(TEXT("chair"), true));
    TestFalse(TEXT("Locked furniture cannot move"), Document.SetPosition(TEXT("chair"), FVector(100, 100, 0)));
    TestTrue(TEXT("Individual furniture unlocks"), Document.SetItemLocked(TEXT("chair"), false));
    const FString CopyId = Document.Duplicate(TEXT("chair"));
    TestFalse(TEXT("Duplicate gets a new ID"), CopyId.IsEmpty());
    TestTrue(TEXT("Duplicate preserves seat metadata"), Document.Find(CopyId)->GetObjectField(TEXT("Properties"))->GetBoolField(TEXT("can_sit")));
    TestTrue(TEXT("Unlocking structures is reversible"), Document.SetStructuresLocked(false));
    TestTrue(TEXT("Unlocked wall can resize"), Document.SetNumber(TEXT("wall"), TEXT("Width"), 4));
    TestTrue(TEXT("Invalid size rejected"), !Document.SetNumber(TEXT("wall"), TEXT("Width"), -1));
    TestTrue(TEXT("Undo wall resize"), Document.Undo());
    TestTrue(TEXT("Undo structure unlock"), Document.Undo());
    TestTrue(TEXT("Structure lock restored"), Document.StructuresLocked());
    const FString BeforeBadLoad = Document.Serialize();
    TestFalse(TEXT("Duplicate IDs rejected"), Document.LoadJson(TEXT("{\"Room\":{},\"Items\":[{\"Id\":\"x\"},{\"Id\":\"x\"}]}")));
    TestEqual(TEXT("Rejected load cannot change current project"), Document.Serialize(), BeforeBadLoad);
    const FString Filename = FPaths::ProjectSavedDir() / TEXT("Tests/roundtrip.homeform.json");
    TestTrue(TEXT("Save succeeds"), Document.Save(Filename));
    FHomeformDocument Reloaded;
    TestTrue(TEXT("Saved project reloads"), Reloaded.Load(Filename));
    TestEqual(TEXT("Unknown root fields survive"), Reloaded.Root->GetObjectField(TEXT("CustomRoot"))->GetNumberField(TEXT("retain")), 17.0);
    TestEqual(TEXT("Unknown item fields survive"), FHomeformDocument::String(Reloaded.Find(TEXT("wall")), TEXT("CustomItem")), FString(TEXT("retain")));
    TestEqual(TEXT("Missing asset reference survives"), FHomeformDocument::String(Reloaded.Find(TEXT("chair")), TEXT("AssetPath")), FString(TEXT("missing/original.glb")));
    TestFalse(TEXT("Save resets dirty state"), Document.IsDirty());
    return true;
}
#endif
