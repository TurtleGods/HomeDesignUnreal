#include "HomeformUpdates.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformUpdateSelection, "Homeform.Document.UpdateSelection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomeformUpdateSelection::RunTest(const FString& Parameters)
{
    const FString Base = FString::Printf(TEXT("https://github.com/%s/releases/download/"), FHomeformUpdates::Repository);
    const FString Hash = FString::ChrN(64, 'a');
    auto Asset = [&](const FString& Tag, const FString& Name, int64 Size, bool bDigest)
    {
        return FString::Printf(TEXT("{\"name\":\"%s\",\"size\":%lld,\"browser_download_url\":\"%s%s/%s\"%s}"), *Name, Size, *Base, *Tag, *Name,
            bDigest ? *FString::Printf(TEXT(",\"digest\":\"sha256:%s\""), *Hash) : TEXT(""));
    };
    auto Release = [](const FString& Tag, const FString& Assets, const TCHAR* Extra = TEXT(""))
    { return FString::Printf(TEXT("{\"tag_name\":\"%s\",\"name\":\"%s\",\"body\":\"notes\"%s,\"assets\":[%s]}"), *Tag, *Tag, Extra, *Assets); };
    const FString Feed = TEXT("[") + FString::Join(TArray<FString>{
        Release(TEXT("v0.9.0"), Asset(TEXT("v0.9.0"), TEXT("Homeform-Windows.zip"), 100, true)),
        Release(TEXT("v1.2.0"), Asset(TEXT("v1.2.0"), TEXT("Homeform-Windows.zip"), 100, true) + TEXT(",") + Asset(TEXT("v1.2.0"), TEXT("Homeform-macOS.zip"), 90, true)),
        Release(TEXT("v1.10.0"), Asset(TEXT("v1.10.0"), TEXT("Homeform-Windows.zip"), 120, true)),
        Release(TEXT("v2.0.0"), Asset(TEXT("v2.0.0"), TEXT("Homeform-Windows.zip"), 130, true), TEXT(",\"draft\":true")),
        Release(TEXT("v3.0.0"), Asset(TEXT("v3.0.0"), TEXT("Homeform-Windows.zip"), 130, true), TEXT(",\"prerelease\":true")),
        Release(TEXT("v4.0.0"), Asset(TEXT("v4.0.0"), TEXT("Homeform-Windows.zip"), 130, false)),
        Release(TEXT("models-lounge-v1.8.0"), Asset(TEXT("models-lounge-v1.8.0"), TEXT("Homeform-Lounge-1.8.0.zip"), 50, true)),
        Release(TEXT("models-lounge-v1.9.0"), Asset(TEXT("models-lounge-v1.9.0"), TEXT("Homeform-Lounge-1.9.0.zip"), 55, false) + TEXT(",") + Asset(TEXT("models-lounge-v1.9.0"), TEXT("Homeform-Lounge-1.9.0.zip.sha256"), 90, false)),
        Release(TEXT("models-garden-v1.0.0"), Asset(TEXT("models-garden-v1.0.0"), TEXT("a.zip"), 5, true) + TEXT(",") + Asset(TEXT("models-garden-v1.0.0"), TEXT("b.zip"), 5, true)),
        Release(TEXT("models-office-v1.0.0"), Asset(TEXT("models-office-v1.0.0"), TEXT("Homeform-Office-1.0.0.zip"), 5, true)),
        Release(TEXT("materials-starter-v1.1.0"), Asset(TEXT("materials-starter-v1.1.0"), TEXT("Homeform-Surfaces-1.1.0.zip"), 5, true)),
        Release(TEXT("nightly"), Asset(TEXT("nightly"), TEXT("Homeform-Windows.zip"), 5, true)) }, TEXT(",")) + TEXT("]");
    TMap<FString, FString> Installed;
    Installed.Add(TEXT("models:homeform-lounge"), TEXT("1.8.0"));
    TArray<FHomeUpdate> Found;
    TestTrue(TEXT("The release list parses"), FHomeformUpdates::Select(Feed, TEXT("Windows"), Installed, TEXT("1.0.0"), Found));
    TestEqual(TEXT("Application, two model packs and a material pack"), Found.Num(), 4);
    if (Found.Num() == 4)
    {
        TestTrue(TEXT("Material releases use a separate namespace"), Found.ContainsByPredicate([](const FHomeUpdate& U) { return U.Kind == TEXT("materials") && U.Id == TEXT("homeform-starter"); }));
        TestEqual(TEXT("The application comes first, at its newest published version"), Found[0].Kind + Found[0].Version, FString(TEXT("app1.10.0")));
        TestEqual(TEXT("The Windows attachment is chosen"), Found[0].AssetName, FString(TEXT("Homeform-Windows.zip")));
        const FHomeUpdate* Lounge = Found.FindByPredicate([](const FHomeUpdate& Update) { return Update.Id == TEXT("homeform-lounge"); });
        TestTrue(TEXT("A newer pack is offered with its checksum file"), Lounge && Lounge->Version == TEXT("1.9.0") && Lounge->Digest.IsEmpty() && FHomeformUpdates::ValidUrl(Lounge->ChecksumUrl));
        TestTrue(TEXT("A pack that is not installed can be added"), Found.ContainsByPredicate([](const FHomeUpdate& Update) { return Update.Id == TEXT("homeform-office"); }));
    }
    Installed.Add(TEXT("materials:homeform-starter"), TEXT("1.1.0"));
    FHomeformUpdates::Select(Feed, TEXT("Windows"), Installed, TEXT("1.10.0"), Found);
    TestFalse(TEXT("Installed material releases are skipped"), Found.ContainsByPredicate([](const FHomeUpdate& U) { return U.Kind == TEXT("materials"); }));
    TestFalse(TEXT("An up-to-date application is not offered"), Found.ContainsByPredicate([](const FHomeUpdate& Update) { return Update.Kind == TEXT("app"); }));
    FHomeformUpdates::Select(Feed, TEXT("macOS"), Installed, TEXT("1.0.0"), Found);
    TestTrue(TEXT("Each platform gets its own attachment"), Found.Num() > 0 && Found[0].Version == TEXT("1.2.0") && Found[0].AssetName == TEXT("Homeform-macOS.zip"));
    TestFalse(TEXT("Malformed data is refused"), FHomeformUpdates::Select(TEXT("{not json"), TEXT("Windows"), Installed, TEXT("1.0.0"), Found));

    TestTrue(TEXT("A release attachment of this project is accepted"), FHomeformUpdates::ValidUrl(Base + TEXT("v1.2.0/Homeform-Windows.zip")));
    TestFalse(TEXT("Another repository is refused"), FHomeformUpdates::ValidUrl(TEXT("https://github.com/someone/else/releases/download/v1/Homeform-Windows.zip")));
    TestFalse(TEXT("Plain HTTP is refused"), FHomeformUpdates::ValidUrl(Base.Replace(TEXT("https://"), TEXT("http://")) + TEXT("v1/a.zip")));
    TestFalse(TEXT("A look-alike host is refused"), FHomeformUpdates::ValidUrl(TEXT("https://github.com.example.org/") + FString(FHomeformUpdates::Repository) + TEXT("/releases/download/v1/a.zip")));
    TestFalse(TEXT("Path tricks are refused"), FHomeformUpdates::ValidUrl(Base + TEXT("../../../other/repo/a.zip")));
    TestFalse(TEXT("Credentials in the address are refused"), FHomeformUpdates::ValidUrl(TEXT("https://user@github.com/") + FString(FHomeformUpdates::Repository) + TEXT("/releases/download/v1/a.zip")));

    FString Hex;
    TestTrue(TEXT("A bare checksum is read"), FHomeformUpdates::ParseChecksum(Hash.ToUpper() + TEXT("\n"), TEXT("a.zip"), Hex) && Hex == Hash);
    TestTrue(TEXT("A sha256sum line is read"), FHomeformUpdates::ParseChecksum(Hash + TEXT("  a.zip"), TEXT("a.zip"), Hex));
    TestTrue(TEXT("A binary-mode sha256sum line is read"), FHomeformUpdates::ParseChecksum(Hash + TEXT(" *a.zip"), TEXT("a.zip"), Hex));
    TestFalse(TEXT("A checksum for another file is refused"), FHomeformUpdates::ParseChecksum(Hash + TEXT("  b.zip"), TEXT("a.zip"), Hex));
    TestFalse(TEXT("A short checksum is refused"), FHomeformUpdates::ParseChecksum(Hash.Left(40), TEXT("a.zip"), Hex));

    const FTCHARToUTF8 Abc(TEXT("abc"));
    TestEqual(TEXT("SHA-256 of abc"), FHomeformUpdates::Sha256(reinterpret_cast<const uint8*>(Abc.Get()), 3), FString(TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")));
    TestEqual(TEXT("SHA-256 of nothing"), FHomeformUpdates::Sha256(nullptr, 0), FString(TEXT("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")));
    // Long enough to cross a block boundary and a file read.
    TArray<uint8> Million;
    Million.Init('a', 1000000);
    const FString File = FPaths::ProjectSavedDir() / TEXT("Tests/sha256.bin");
    TestTrue(TEXT("The test file is written"), FFileHelper::SaveArrayToFile(Million, *File));
    TestEqual(TEXT("SHA-256 of a file of a million a's"), FHomeformUpdates::Sha256(File), FString(TEXT("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0")));
    return true;
}
#endif
